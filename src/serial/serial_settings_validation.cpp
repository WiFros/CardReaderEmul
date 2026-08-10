#include "serial/serial_settings_validation.hpp"

#include <cstdint>
#include <limits>

namespace reader_emulator::serial {

std::optional<std::string> validateSerialSettings(
    const SerialSettings& settings)
{
    if (settings.portName.empty()) {
        return "A serial port must be selected";
    }
    if (settings.baudRate == 0U) {
        return "Baud rate must be greater than zero";
    }
    if (settings.baudRate >
        static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) {
        return "Baud rate exceeds the platform serial API limit";
    }
    if (settings.dataBits < 5U || settings.dataBits > 8U) {
        return "Data bits must be between 5 and 8";
    }

    switch (settings.parity) {
    case Parity::None:
    case Parity::Even:
    case Parity::Odd:
        break;
    default:
        return "Unsupported parity setting";
    }

    switch (settings.stopBits) {
    case StopBits::One:
    case StopBits::OneAndHalf:
    case StopBits::Two:
        break;
    default:
        return "Unsupported stop-bit setting";
    }

    switch (settings.flowControl) {
    case FlowControl::None:
    case FlowControl::Hardware:
    case FlowControl::Software:
        break;
    default:
        return "Unsupported flow-control setting";
    }

    return std::nullopt;
}

}  // namespace reader_emulator::serial
