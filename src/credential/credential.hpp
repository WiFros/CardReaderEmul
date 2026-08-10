#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace reader_emulator::credential {

// Canonical application representation. Parsing and LibOSDP conversion are
// deliberately kept outside this value object.
enum class BitOrder {
    MostSignificantBitFirst,
};

struct Credential {
    std::vector<std::uint8_t> bytes;
    std::uint16_t bitCount{0};
    BitOrder bitOrder{BitOrder::MostSignificantBitFirst};

    [[nodiscard]] std::size_t requiredByteCount() const noexcept;
    [[nodiscard]] bool isWellFormed() const noexcept;
};

}  // namespace reader_emulator::credential
