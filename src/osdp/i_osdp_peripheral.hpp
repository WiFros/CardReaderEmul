#pragma once

#include "credential/credential.hpp"

#include <cstdint>
#include <functional>
#include <span>
#include <string>

namespace reader_emulator::osdp {

struct DeviceIdentity {
    std::uint32_t vendorCode{0};
    std::uint8_t model{1};
    std::uint8_t version{1};
    std::uint32_t serialNumber{1};
    std::uint32_t firmwareVersion{0x000100};
};

enum class RawCardFormat {
    Unspecified,
    Wiegand,
};

struct PeripheralConfig {
    std::string name{"OSDP Reader Emulator"};
    std::uint8_t address{0};
    std::uint32_t baudRate{9600};
    DeviceIdentity identity{};
    RawCardFormat rawCardFormat{RawCardFormat::Wiegand};
};

enum class TrafficDirection {
    Receive,
    Transmit,
};

class IOsdpPeripheral {
public:
    using TrafficHandler = std::function<void(
        TrafficDirection, std::span<const std::uint8_t>)>;
    using ErrorHandler = std::function<void(const std::string&)>;

    virtual ~IOsdpPeripheral() = default;

    virtual bool start(const PeripheralConfig& config) = 0;

    // Call from the protocol worker at least every 50 ms. All methods using
    // one LibOSDP context must be serialized on that worker.
    virtual void refresh() = 0;
    virtual void stop() = 0;
    [[nodiscard]] virtual bool isRunning() const = 0;
    [[nodiscard]] virtual bool isControllerOnline() const = 0;

    // LibOSDP accepts this as a PD application event. It must not write an
    // unsolicited packet; delivery occurs on a later CP POLL.
    virtual bool submitCredential(
        const credential::Credential& credential) = 0;

    virtual void setTrafficHandler(TrafficHandler handler) = 0;
    virtual void setErrorHandler(ErrorHandler handler) = 0;
};

}  // namespace reader_emulator::osdp
