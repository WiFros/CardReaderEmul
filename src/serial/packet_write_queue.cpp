#include "serial/packet_write_queue.hpp"

namespace reader_emulator::serial {

PacketWriteQueue::PacketWriteQueue(std::size_t maximumBytes)
    : maximumBytes_(maximumBytes)
{
}

bool PacketWriteQueue::enqueue(std::span<const std::uint8_t> packet)
{
    if (packet.empty()) {
        return true;
    }
    if (queuedBytes_ > maximumBytes_ ||
        packet.size() > maximumBytes_ - queuedBytes_) {
        return false;
    }

    packets_.emplace_back(packet.begin(), packet.end());
    queuedBytes_ += packet.size();
    return true;
}

bool PacketWriteQueue::empty() const noexcept
{
    return packets_.empty();
}

std::size_t PacketWriteQueue::queuedBytes() const noexcept
{
    return queuedBytes_;
}

std::span<const std::uint8_t> PacketWriteQueue::front() const noexcept
{
    if (packets_.empty()) {
        return {};
    }

    const auto& packet = packets_.front();
    return std::span<const std::uint8_t>(packet).subspan(frontOffset_);
}

bool PacketWriteQueue::consume(std::size_t count) noexcept
{
    if (packets_.empty() || count > front().size()) {
        return false;
    }

    frontOffset_ += count;
    queuedBytes_ -= count;
    if (frontOffset_ == packets_.front().size()) {
        packets_.pop_front();
        frontOffset_ = 0;
    }
    return true;
}

void PacketWriteQueue::clear() noexcept
{
    packets_.clear();
    queuedBytes_ = 0;
    frontOffset_ = 0;
}

}  // namespace reader_emulator::serial
