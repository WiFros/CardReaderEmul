#include "serial/bounded_byte_queue.hpp"

#include <algorithm>

namespace reader_emulator::serial {

BoundedByteQueue::BoundedByteQueue(std::size_t maximumBytes)
    : storage_(maximumBytes)
{
}

bool BoundedByteQueue::append(
    std::span<const std::uint8_t> bytes) noexcept
{
    if (bytes.size() > storage_.size() - size_) {
        return false;
    }

    for (const std::uint8_t byte : bytes) {
        storage_[writeIndex_] = byte;
        writeIndex_ = (writeIndex_ + 1U) % storage_.size();
    }
    size_ += bytes.size();
    return true;
}

std::size_t BoundedByteQueue::read(
    std::span<std::uint8_t> destination) noexcept
{
    const std::size_t count = std::min(destination.size(), size_);
    for (std::size_t index = 0; index < count; ++index) {
        destination[index] = storage_[readIndex_];
        readIndex_ = (readIndex_ + 1U) % storage_.size();
    }
    size_ -= count;
    return count;
}

bool BoundedByteQueue::empty() const noexcept
{
    return size_ == 0U;
}

std::size_t BoundedByteQueue::size() const noexcept
{
    return size_;
}

std::size_t BoundedByteQueue::capacity() const noexcept
{
    return storage_.size();
}

void BoundedByteQueue::clear() noexcept
{
    readIndex_ = 0;
    writeIndex_ = 0;
    size_ = 0;
}

}  // namespace reader_emulator::serial
