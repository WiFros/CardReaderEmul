#include "osdp/libosdp_peripheral.hpp"

#include "serial/bounded_byte_queue.hpp"

#include <osdp.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <mutex>
#include <span>
#include <string>
#include <utility>

namespace reader_emulator::osdp {
namespace {

constexpr std::size_t ReceiveQueueCapacity = 64U * 1024U;
constexpr std::size_t MaximumCardBytes = OSDP_EVENT_CARDREAD_MAX_DATALEN;

constexpr std::array SupportedBaudRates{
    9600U, 19200U, 38400U, 57600U, 115200U, 230400U};

constexpr std::array<osdp_pd_cap, 4> V1Capabilities{{
    {OSDP_PD_CAP_CARD_DATA_FORMAT, 1, 0},
    {OSDP_PD_CAP_READERS, 1, 1},
    {OSDP_PD_CAP_COMMUNICATION_SECURITY, 0, 0},
    {OSDP_PD_CAP_SENTINEL, 0, 0},
}};

bool isSupportedBaudRate(std::uint32_t baudRate)
{
    return std::ranges::find(SupportedBaudRates, baudRate) !=
           SupportedBaudRates.end();
}

std::string validateConfig(const PeripheralConfig& config)
{
    if (config.name.empty()) {
        return "The OSDP peripheral name must not be empty";
    }
    if (config.address > 126U) {
        return "The OSDP peripheral address must be between 0 and 126";
    }
    if (!isSupportedBaudRate(config.baudRate)) {
        return "LibOSDP requires a standard OSDP baud rate";
    }
    if (config.identity.vendorCode > 0x00FFFFFFU) {
        return "The OSDP vendor code must fit in 24 bits";
    }
    if (config.identity.firmwareVersion > 0x00FFFFFFU) {
        return "The OSDP firmware version must fit in 24 bits";
    }
    switch (config.rawCardFormat) {
    case RawCardFormat::Unspecified:
    case RawCardFormat::Wiegand:
        break;
    default:
        return "Unsupported OSDP RAW card format";
    }
    return {};
}

}  // namespace

class LibOsdpPeripheral::Impl final {
public:
    explicit Impl(serial::ISerialTransport& transport)
        : transport_(transport), receiveQueue_(ReceiveQueueCapacity)
    {
    }

    ~Impl()
    {
        stop();
    }

    bool start(const PeripheralConfig& config)
    {
        if (context_ != nullptr) {
            reportError("The OSDP peripheral is already running");
            return false;
        }

        const std::string configError = validateConfig(config);
        if (!configError.empty()) {
            reportError(configError);
            return false;
        }
        if (!transport_.isOpen()) {
            reportError("The serial transport must be open before OSDP starts");
            return false;
        }

        config_ = config;
        {
            std::scoped_lock lock(receiveMutex_);
            receiveQueue_.clear();
        }
        transport_.setReceiveHandler(
            [this](std::span<const std::uint8_t> bytes) { receive(bytes); });

        osdp_pd_info_t info{};
        info.name = config_.name.c_str();
        info.baud_rate = static_cast<int>(config_.baudRate);
        info.address = static_cast<int>(config_.address);
        info.flags = 0;
        info.id.version = config_.identity.version;
        info.id.model = config_.identity.model;
        info.id.vendor_code = config_.identity.vendorCode;
        info.id.serial_number = config_.identity.serialNumber;
        info.id.firmware_version = config_.identity.firmwareVersion;
        info.cap = V1Capabilities.data();
        info.channel.data = this;
        info.channel.id = 0;
        info.channel.recv = &Impl::channelReceive;
        info.channel.send = &Impl::channelSend;
        info.scbk = nullptr;

        context_ = osdp_pd_setup(&info);
        if (context_ == nullptr) {
            transport_.setReceiveHandler({});
            reportError("LibOSDP failed to create the peripheral context");
            return false;
        }

        // LibOSDP advertises AES capability implicitly. V1 is deliberately
        // plain OSDP, so override it after setup as recommended upstream.
        osdp_pd_set_capabilities(context_, V1Capabilities.data());
        osdp_pd_set_command_callback(context_, &Impl::commandCallback, this);
        return true;
    }

    void refresh()
    {
        if (context_ != nullptr) {
            osdp_pd_refresh(context_);
        }
    }

    void stop()
    {
        transport_.setReceiveHandler({});
        if (context_ != nullptr) {
            osdp_pd_teardown(context_);
            context_ = nullptr;
        }
        std::scoped_lock lock(receiveMutex_);
        receiveQueue_.clear();
        hasRespondedToController_ = false;
    }

    [[nodiscard]] bool isRunning() const
    {
        return context_ != nullptr;
    }

    [[nodiscard]] bool isControllerOnline() const
    {
        if (context_ == nullptr) {
            return false;
        }
        std::uint8_t status = 0;
        osdp_get_status_mask(context_, &status);
        return hasRespondedToController_ && (status & 0x01U) != 0U;
    }

    bool submitCredential(const credential::Credential& credential)
    {
        if (context_ == nullptr || !credential.isWellFormed() ||
            credential.bytes.size() > MaximumCardBytes) {
            return false;
        }

        osdp_event event{};
        event.type = OSDP_EVENT_CARDREAD;
        event.flags = 0;
        event.cardread.reader_no = 0;
        event.cardread.format = config_.rawCardFormat == RawCardFormat::Wiegand
                                    ? OSDP_CARD_FMT_RAW_WIEGAND
                                    : OSDP_CARD_FMT_RAW_UNSPECIFIED;
        event.cardread.direction = 0;
        event.cardread.length = credential.bitCount;
        std::memcpy(event.cardread.data, credential.bytes.data(),
                    credential.bytes.size());
        return osdp_pd_submit_event(context_, &event) == 0;
    }

    void setTrafficHandler(TrafficHandler handler)
    {
        trafficHandler_ = std::move(handler);
    }

    void setErrorHandler(ErrorHandler handler)
    {
        errorHandler_ = std::move(handler);
    }

private:
    static int commandCallback(void* data, osdp_cmd* command)
    {
        if (data == nullptr || command == nullptr) {
            return -1;
        }
        auto& self = *static_cast<Impl*>(data);
        if (command->id != OSDP_CMD_COMSET &&
            command->id != OSDP_CMD_COMSET_DONE) {
            return -1;
        }

        const bool unchanged =
            command->comset.address == self.config_.address &&
            command->comset.baud_rate == self.config_.baudRate;
        if (!unchanged && command->id == OSDP_CMD_COMSET) {
            self.reportError(
                "Runtime COMSET rejected; reconnect with the requested "
                "address and baud rate");
        }
        return unchanged ? 0 : -1;
    }

    static int channelReceive(void* data, std::uint8_t* buffer, int maximum)
    {
        if (data == nullptr || buffer == nullptr || maximum <= 0) {
            return -1;
        }
        try {
            return static_cast<Impl*>(data)->read(
                std::span<std::uint8_t>(buffer,
                                        static_cast<std::size_t>(maximum)));
        } catch (...) {
            return -1;
        }
    }

    static int channelSend(void* data, std::uint8_t* buffer, int length)
    {
        if (data == nullptr || buffer == nullptr || length <= 0) {
            return -1;
        }
        try {
            return static_cast<Impl*>(data)->send(
                std::span<const std::uint8_t>(
                    buffer, static_cast<std::size_t>(length)));
        } catch (...) {
            return -1;
        }
    }

    int read(std::span<std::uint8_t> destination)
    {
        std::scoped_lock lock(receiveMutex_);
        const std::size_t count = receiveQueue_.read(destination);
        if (count > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            return -1;
        }
        return static_cast<int>(count);
    }

    int send(std::span<const std::uint8_t> bytes)
    {
        if (!transport_.write(bytes)) {
            reportError("The serial transport rejected an OSDP packet");
            return -1;
        }
        hasRespondedToController_ = true;
        reportTraffic(TrafficDirection::Transmit, bytes);
        return static_cast<int>(bytes.size());
    }

    void receive(std::span<const std::uint8_t> bytes)
    {
        bool accepted = false;
        {
            std::scoped_lock lock(receiveMutex_);
            accepted = receiveQueue_.append(bytes);
            if (!accepted) {
                receiveQueue_.clear();
                accepted = receiveQueue_.append(bytes);
            }
        }

        if (!accepted) {
            reportError("OSDP receive data exceeded the 64 KiB channel buffer");
            return;
        }
        reportTraffic(TrafficDirection::Receive, bytes);
    }

    void reportTraffic(TrafficDirection direction,
                       std::span<const std::uint8_t> bytes) noexcept
    {
        try {
            if (trafficHandler_) {
                trafficHandler_(direction, bytes);
            }
        } catch (...) {
            // Diagnostic observers must never break the protocol channel.
        }
    }

    void reportError(const std::string& message) noexcept
    {
        try {
            if (errorHandler_) {
                errorHandler_(message);
            }
        } catch (...) {
            // Error reporting must not escape into LibOSDP or Qt callbacks.
        }
    }

    serial::ISerialTransport& transport_;
    serial::BoundedByteQueue receiveQueue_;
    std::mutex receiveMutex_;
    osdp_t* context_{nullptr};
    PeripheralConfig config_{};
    bool hasRespondedToController_{false};
    TrafficHandler trafficHandler_;
    ErrorHandler errorHandler_;
};

LibOsdpPeripheral::LibOsdpPeripheral(serial::ISerialTransport& transport)
    : impl_(std::make_unique<Impl>(transport))
{
}

LibOsdpPeripheral::~LibOsdpPeripheral() = default;

bool LibOsdpPeripheral::start(const PeripheralConfig& config)
{
    return impl_->start(config);
}

void LibOsdpPeripheral::refresh()
{
    impl_->refresh();
}

void LibOsdpPeripheral::stop()
{
    impl_->stop();
}

bool LibOsdpPeripheral::isRunning() const
{
    return impl_->isRunning();
}

bool LibOsdpPeripheral::isControllerOnline() const
{
    return impl_->isControllerOnline();
}

bool LibOsdpPeripheral::submitCredential(
    const credential::Credential& credential)
{
    return impl_->submitCredential(credential);
}

void LibOsdpPeripheral::setTrafficHandler(TrafficHandler handler)
{
    impl_->setTrafficHandler(std::move(handler));
}

void LibOsdpPeripheral::setErrorHandler(ErrorHandler handler)
{
    impl_->setErrorHandler(std::move(handler));
}

}  // namespace reader_emulator::osdp
