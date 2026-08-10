#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>

namespace reader_emulator::serial {

enum class Parity {
    None,
    Even,
    Odd,
};

enum class StopBits {
    One,
    OneAndHalf,
    Two,
};

enum class FlowControl {
    None,
    Hardware,
    Software,
};

struct SerialSettings {
    std::string portName;
    std::uint32_t baudRate{9600};
    std::uint8_t dataBits{8};
    Parity parity{Parity::None};
    StopBits stopBits{StopBits::One};
    FlowControl flowControl{FlowControl::None};
};

class ISerialTransport {
public:
    using ReceiveHandler = std::function<void(std::span<const std::uint8_t>)>;
    using ErrorHandler = std::function<void(const std::string&)>;

    virtual ~ISerialTransport() = default;

    virtual bool open(const SerialSettings& settings) = 0;
    virtual void close() = 0;
    [[nodiscard]] virtual bool isOpen() const = 0;

    // Implementations must either queue the complete span or report failure.
    // LibOSDP does not permit partial packet writes through its channel API.
    virtual bool write(std::span<const std::uint8_t> bytes) = 0;

    virtual void setReceiveHandler(ReceiveHandler handler) = 0;
    virtual void setErrorHandler(ErrorHandler handler) = 0;
};

}  // namespace reader_emulator::serial
