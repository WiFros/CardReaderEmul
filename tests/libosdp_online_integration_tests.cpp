#include "osdp/libosdp_peripheral.hpp"
#include "serial/bounded_byte_queue.hpp"

#include <osdp.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <span>
#include <string>
#include <thread>
#include <utility>

namespace {

using namespace std::chrono_literals;

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

class InMemoryPdTransport final
    : public reader_emulator::serial::ISerialTransport {
public:
    InMemoryPdTransport()
        : pdToCp_(64U * 1024U)
    {
    }

    bool open(const reader_emulator::serial::SerialSettings&) override
    {
        open_ = true;
        return true;
    }

    void close() override
    {
        open_ = false;
        pdToCp_.clear();
    }

    [[nodiscard]] bool isOpen() const override
    {
        return open_;
    }

    bool write(std::span<const std::uint8_t> bytes) override
    {
        if (!open_ || !pdToCp_.append(bytes)) {
            return false;
        }
        ++pdWriteCount_;
        return true;
    }

    void setReceiveHandler(ReceiveHandler handler) override
    {
        receiveHandler_ = std::move(handler);
    }

    void setErrorHandler(ErrorHandler handler) override
    {
        errorHandler_ = std::move(handler);
    }

    int sendFromCp(std::span<const std::uint8_t> bytes)
    {
        if (!open_ || !receiveHandler_) {
            return -1;
        }

        // Deliberately fragment every CP write. The PD channel must behave as
        // a byte stream rather than assuming one callback equals one packet.
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const std::size_t count =
                std::min<std::size_t>(3U, bytes.size() - offset);
            receiveHandler_(bytes.subspan(offset, count));
            offset += count;
        }
        return static_cast<int>(bytes.size());
    }

    int receiveForCp(std::span<std::uint8_t> destination)
    {
        return static_cast<int>(pdToCp_.read(destination));
    }

    void flushForCp()
    {
        pdToCp_.clear();
    }

    [[nodiscard]] std::size_t pdWriteCount() const noexcept
    {
        return pdWriteCount_;
    }

private:
    bool open_{false};
    reader_emulator::serial::BoundedByteQueue pdToCp_;
    ReceiveHandler receiveHandler_;
    ErrorHandler errorHandler_;
    std::size_t pdWriteCount_{0};
};

struct CommandNotification {
    bool seen{false};
    int command{0};
    int outcome{0};
};

class SoftwareLink final {
public:
    SoftwareLink(std::uint8_t cpAddress, std::uint8_t pdAddress)
        : peripheral_(transport_)
    {
        reader_emulator::serial::SerialSettings serialSettings;
        serialSettings.portName = "in-memory";
        require(transport_.open(serialSettings),
                "in-memory transport must open");

        reader_emulator::osdp::PeripheralConfig pdConfig;
        pdConfig.address = pdAddress;
        pdConfig.baudRate = 9600;
        pdConfig.identity.vendorCode = 0x00A1B2C3U;
        pdConfig.identity.model = 42;
        pdConfig.identity.version = 7;
        pdConfig.identity.serialNumber = 0x10203040U;
        pdConfig.identity.firmwareVersion = 0x00020304U;
        peripheral_.setErrorHandler(
            [this](const std::string& message) { pdError_ = message; });
        require(peripheral_.start(pdConfig),
                "LibOSDP PD must start on the in-memory transport");

        peripheral_.setTrafficHandler(
            [this](reader_emulator::osdp::TrafficDirection direction,
                   std::span<const std::uint8_t>) {
                if (direction ==
                    reader_emulator::osdp::TrafficDirection::Transmit) {
                    ++observedPdTransmits_;
                }
            });

        osdp_pd_info_t cpInfo{};
        cpInfo.name = "software-cp";
        cpInfo.baud_rate = 9600;
        cpInfo.address = cpAddress;
        cpInfo.flags = OSDP_FLAG_ENABLE_NOTIFICATION;
        cpInfo.channel.data = this;
        cpInfo.channel.id = 0;
        cpInfo.channel.recv = &SoftwareLink::cpReceive;
        cpInfo.channel.send = &SoftwareLink::cpSend;
        cpInfo.channel.flush = &SoftwareLink::cpFlush;
        cpInfo.scbk = nullptr;

        cp_ = osdp_cp_setup(1, &cpInfo);
        require(cp_ != nullptr, "LibOSDP software CP must start");
        osdp_cp_set_event_callback(cp_, &SoftwareLink::cpEvent, this);
    }

    ~SoftwareLink()
    {
        if (cp_ != nullptr) {
            osdp_cp_teardown(cp_);
        }
        peripheral_.stop();
        transport_.close();
    }

    SoftwareLink(const SoftwareLink&) = delete;
    SoftwareLink& operator=(const SoftwareLink&) = delete;

    bool driveUntil(const std::function<bool()>& predicate,
                    std::chrono::milliseconds timeout)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            refreshOnce();
            if (predicate()) {
                return true;
            }
            std::this_thread::sleep_for(1ms);
        }
        return predicate();
    }

    void driveFor(std::chrono::milliseconds duration)
    {
        const auto deadline = std::chrono::steady_clock::now() + duration;
        while (std::chrono::steady_clock::now() < deadline) {
            refreshOnce();
            std::this_thread::sleep_for(1ms);
        }
    }

    [[nodiscard]] bool cpSeesPdOnline() const
    {
        std::uint8_t status = 0;
        osdp_get_status_mask(cp_, &status);
        return (status & 0x01U) != 0U;
    }

    [[nodiscard]] bool cpSeesSecureChannel() const
    {
        std::uint8_t status = 0;
        osdp_get_sc_status_mask(cp_, &status);
        return (status & 0x01U) != 0U;
    }

    [[nodiscard]] bool pdSeesControllerOnline() const
    {
        return peripheral_.isControllerOnline();
    }

    [[nodiscard]] osdp_pd_id identity() const
    {
        osdp_pd_id result{};
        require(osdp_cp_get_pd_id(cp_, 0, &result) == 0,
                "CP must expose the discovered PD identity");
        return result;
    }

    [[nodiscard]] osdp_pd_cap capability(std::uint8_t functionCode) const
    {
        osdp_pd_cap result{};
        result.function_code = functionCode;
        require(osdp_cp_get_capability(cp_, 0, &result) == 0,
                "CP must expose the discovered PD capability");
        return result;
    }

    bool submitComset(std::uint8_t address, std::uint32_t baudRate)
    {
        commandNotification_ = {};
        osdp_cmd command{};
        command.id = OSDP_CMD_COMSET;
        command.comset.address = address;
        command.comset.baud_rate = baudRate;
        return osdp_cp_submit_command(cp_, 0, &command) == 0;
    }

    [[nodiscard]] const CommandNotification& commandNotification() const
    {
        return commandNotification_;
    }

    [[nodiscard]] const std::string& pdError() const noexcept
    {
        return pdError_;
    }

    [[nodiscard]] std::size_t pdWriteCount() const noexcept
    {
        return transport_.pdWriteCount();
    }

    [[nodiscard]] std::size_t observedPdTransmits() const noexcept
    {
        return observedPdTransmits_;
    }

private:
    static int cpSend(void* data, std::uint8_t* buffer, int length)
    {
        if (data == nullptr || buffer == nullptr || length <= 0) {
            return -1;
        }
        return static_cast<SoftwareLink*>(data)->transport_.sendFromCp(
            std::span<const std::uint8_t>(
                buffer, static_cast<std::size_t>(length)));
    }

    static int cpReceive(void* data, std::uint8_t* buffer, int maximum)
    {
        if (data == nullptr || buffer == nullptr || maximum <= 0) {
            return -1;
        }
        return static_cast<SoftwareLink*>(data)->transport_.receiveForCp(
            std::span<std::uint8_t>(buffer,
                                    static_cast<std::size_t>(maximum)));
    }

    static void cpFlush(void* data)
    {
        if (data != nullptr) {
            static_cast<SoftwareLink*>(data)->transport_.flushForCp();
        }
    }

    static int cpEvent(void* data, int, osdp_event* event)
    {
        if (data == nullptr || event == nullptr) {
            return -1;
        }
        auto& link = *static_cast<SoftwareLink*>(data);
        if (event->type == OSDP_EVENT_NOTIFICATION &&
            event->notif.type == OSDP_EVENT_NOTIFICATION_COMMAND) {
            link.commandNotification_.seen = true;
            link.commandNotification_.command = event->notif.arg0;
            link.commandNotification_.outcome = event->notif.arg1;
        }
        return 0;
    }

    void refreshOnce()
    {
        osdp_cp_refresh(cp_);
        peripheral_.refresh();
        osdp_cp_refresh(cp_);
    }

    InMemoryPdTransport transport_;
    reader_emulator::osdp::LibOsdpPeripheral peripheral_;
    osdp_t* cp_{nullptr};
    CommandNotification commandNotification_{};
    std::string pdError_;
    std::size_t observedPdTransmits_{0};
};

void verifyOnlineDiscoveryAndPolling()
{
    SoftwareLink link(0, 0);
    require(link.driveUntil(
                [&link] {
                    return link.cpSeesPdOnline() &&
                           link.pdSeesControllerOnline();
                },
                5s),
            "matching CP and PD addresses must reach online state");
    require(!link.cpSeesSecureChannel(),
            "V1 software link must remain Plain OSDP");

    const osdp_pd_id identity = link.identity();
    require(identity.vendor_code == 0x00A1B2C3U && identity.model == 42 &&
                identity.version == 7 &&
                identity.serial_number == 0x10203040U &&
                identity.firmware_version == 0x00020304U,
            "CP discovery must receive the configured PD identity");

    const osdp_pd_cap cardFormat =
        link.capability(OSDP_PD_CAP_CARD_DATA_FORMAT);
    require(cardFormat.compliance_level == 1 && cardFormat.num_items == 0,
            "PD advertises RAW bit-array card data");
    const osdp_pd_cap readers = link.capability(OSDP_PD_CAP_READERS);
    require(readers.compliance_level == 1 && readers.num_items == 1,
            "PD advertises exactly one credential reader");
    const osdp_pd_cap security =
        link.capability(OSDP_PD_CAP_COMMUNICATION_SECURITY);
    require(security.compliance_level == 0,
            "PD does not advertise Secure Channel in V1");

    const std::size_t writesBeforePolling = link.pdWriteCount();
    link.driveFor(650ms);
    require(link.pdWriteCount() >= writesBeforePolling + 2U,
            "online PD repeatedly responds to controller polling");
    require(link.observedPdTransmits() == link.pdWriteCount(),
            "raw TX observer sees every PD response");
}

void verifyAddressMismatchSilence()
{
    SoftwareLink link(1, 0);
    link.driveFor(900ms);
    require(!link.cpSeesPdOnline() && !link.pdSeesControllerOnline(),
            "mismatched CP and PD addresses remain offline");
    require(link.pdWriteCount() == 0U,
            "PD remains silent for commands addressed to another device");
}

void verifyComsetPolicy()
{
    {
        SoftwareLink link(0, 0);
        require(link.driveUntil([&link] { return link.cpSeesPdOnline(); }, 5s),
                "PD must be online before no-op COMSET test");
        require(link.submitComset(0, 9600),
                "software CP queues a no-op COMSET");
        require(link.driveUntil(
                    [&link] { return link.commandNotification().seen; }, 2s),
                "CP receives a no-op COMSET completion notification");
        require(link.commandNotification().command == OSDP_CMD_COMSET &&
                    link.commandNotification().outcome > 0 &&
                    link.cpSeesPdOnline(),
                "unchanged COMSET succeeds without taking the PD offline");
    }

    {
        SoftwareLink link(0, 0);
        require(link.driveUntil([&link] { return link.cpSeesPdOnline(); }, 5s),
                "PD must be online before changed COMSET test");
        require(link.submitComset(1, 19200),
                "software CP queues a changed COMSET");
        require(link.driveUntil(
                    [&link] { return link.commandNotification().seen; }, 2s),
                "CP receives the changed COMSET terminal notification");
        require(link.commandNotification().command == OSDP_CMD_COMSET &&
                    link.pdError().find("Runtime COMSET rejected") !=
                        std::string::npos,
                "runtime COMSET change is explicitly rejected by policy");
        require(link.driveUntil([&link] { return !link.cpSeesPdOnline(); }, 1s),
                "software CP observes the rejected COMSET transaction");
    }
}

}  // namespace

int main()
{
    verifyOnlineDiscoveryAndPolling();
    verifyAddressMismatchSilence();
    verifyComsetPolicy();
    std::cout << "LibOSDP online integration tests passed\n";
    return EXIT_SUCCESS;
}
