#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <vector>

namespace reader_emulator::serial {

// Owns complete application packets while allowing a platform serial API to
// consume them in partial chunks. enqueue() is all-or-nothing.
class PacketWriteQueue final {
public:
    explicit PacketWriteQueue(std::size_t maximumBytes);

    [[nodiscard]] bool enqueue(std::span<const std::uint8_t> packet);
    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] std::size_t queuedBytes() const noexcept;
    [[nodiscard]] std::span<const std::uint8_t> front() const noexcept;

    // Consumes bytes from the current packet only. Returns false if count is
    // greater than the current packet remainder.
    bool consume(std::size_t count) noexcept;
    void clear() noexcept;

private:
    std::size_t maximumBytes_;
    std::size_t queuedBytes_{0};
    std::size_t frontOffset_{0};
    std::deque<std::vector<std::uint8_t>> packets_;
};

}  // namespace reader_emulator::serial
