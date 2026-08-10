#include "osdp/libosdp_peripheral.hpp"

#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

class FakeSerialTransport final
    : public reader_emulator::serial::ISerialTransport {
public:
    bool open(const reader_emulator::serial::SerialSettings&) override
    {
        open_ = true;
        return true;
    }

    void close() override
    {
        open_ = false;
    }

    [[nodiscard]] bool isOpen() const override
    {
        return open_;
    }

    bool write(std::span<const std::uint8_t> bytes) override
    {
        if (!open_) {
            return false;
        }
        writes_.emplace_back(bytes.begin(), bytes.end());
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

    void inject(std::span<const std::uint8_t> bytes)
    {
        if (receiveHandler_) {
            receiveHandler_(bytes);
        }
    }

private:
    bool open_{false};
    ReceiveHandler receiveHandler_;
    ErrorHandler errorHandler_;
    std::vector<std::vector<std::uint8_t>> writes_;
};

}  // namespace

int main()
{
    using reader_emulator::credential::Credential;
    using reader_emulator::osdp::LibOsdpPeripheral;
    using reader_emulator::osdp::PeripheralConfig;
    using reader_emulator::osdp::TrafficDirection;
    using reader_emulator::serial::SerialSettings;

    FakeSerialTransport transport;
    LibOsdpPeripheral peripheral(transport);
    std::string lastError;
    peripheral.setErrorHandler(
        [&lastError](const std::string& message) { lastError = message; });

    PeripheralConfig config;
    require(!peripheral.start(config),
            "OSDP refuses to start over a closed serial transport");
    require(!lastError.empty(), "OSDP start failures report an error");

    SerialSettings serialSettings;
    serialSettings.portName = "memory";
    require(transport.open(serialSettings), "fake serial transport opens");

    config.address = 127;
    require(!peripheral.start(config), "broadcast address cannot be a PD");
    config.address = 0;
    config.baudRate = 12345;
    require(!peripheral.start(config), "non-standard OSDP baud is rejected");
    config.baudRate = 9600;
    config.identity.vendorCode = 0x01000000;
    require(!peripheral.start(config), "vendor code is limited to 24 bits");
    config.identity.vendorCode = 0;
    config.rawCardFormat =
        static_cast<reader_emulator::osdp::RawCardFormat>(99);
    require(!peripheral.start(config), "unknown RAW card format is rejected");
    config.rawCardFormat = reader_emulator::osdp::RawCardFormat::Wiegand;

    require(peripheral.start(config), "valid LibOSDP PD configuration starts");
    require(peripheral.isRunning(), "running state follows setup success");
    require(!peripheral.start(config), "a running PD cannot be started twice");

    std::size_t receivedTrafficBytes = 0;
    peripheral.setTrafficHandler(
        [&receivedTrafficBytes](TrafficDirection direction,
                                std::span<const std::uint8_t> bytes) {
            if (direction == TrafficDirection::Receive) {
                receivedTrafficBytes += bytes.size();
            }
        });
    const std::vector<std::uint8_t> fragmentedInput{0xFF, 0x53, 0x00};
    transport.inject(fragmentedInput);
    peripheral.refresh();
    require(receivedTrafficBytes == fragmentedInput.size(),
            "raw traffic tap observes fragmented serial input");

    const Credential credential{{0x65, 0x95, 0x2D, 0x40}, 26};
    require(peripheral.submitCredential(credential),
            "valid non-byte-aligned credential is accepted by LibOSDP");
    const Credential oversized{std::vector<std::uint8_t>(65U), 520};
    require(!peripheral.submitCredential(oversized),
            "card event rejects data beyond LibOSDP's 64-byte limit");

    peripheral.stop();
    require(!peripheral.isRunning(), "stop tears down the LibOSDP context");
    require(!peripheral.submitCredential(credential),
            "stopped PD rejects credential submission");

    std::cout << "LibOSDP adapter tests passed\n";
    return EXIT_SUCCESS;
}
