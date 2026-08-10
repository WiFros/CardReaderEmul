#pragma once

#include "serial/i_serial_transport.hpp"

#include <optional>
#include <string>

namespace reader_emulator::serial {

// Returns an error message when a settings object cannot describe a usable
// serial connection. An empty optional means the settings are valid.
[[nodiscard]] std::optional<std::string> validateSerialSettings(
    const SerialSettings& settings);

}  // namespace reader_emulator::serial
