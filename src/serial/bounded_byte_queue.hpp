#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace reader_emulator::serial {

// Fixed-capacity FIFO used between an asynchronous serial receive callback and
// a non-blocking protocol pull callback. Storage is allocated at construction;
// append() is all-or-nothing and performs no allocation.
class BoundedByteQueue final {
public:
    explicit BoundedByteQueue(std::size_t maximumBytes);

    [[nodiscard]] bool append(std::span<const std::uint8_t> bytes) noexcept;
    std::size_t read(std::span<std::uint8_t> destination) noexcept;
    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept;
    void clear() noexcept;

private:
    std::vector<std::uint8_t> storage_;
    std::size_t readIndex_{0};
    std::size_t writeIndex_{0};
    std::size_t size_{0};
};

}  // namespace reader_emulator::serial
