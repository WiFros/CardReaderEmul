#include "logging/packet_logger.hpp"

#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace reader_emulator::logging {
namespace {

const char* directionText(Direction direction) noexcept
{
    switch (direction) {
    case Direction::Receive:
        return "RX";
    case Direction::Transmit:
        return "TX";
    case Direction::System:
        return "SYS";
    }
    return "?";
}

const char* integrityText(IntegrityStatus integrity) noexcept
{
    switch (integrity) {
    case IntegrityStatus::NotChecked:
        return "N/A";
    case IntegrityStatus::Valid:
        return "OK";
    case IntegrityStatus::Invalid:
        return "FAIL";
    }
    return "?";
}

std::tm localTime(std::time_t value)
{
    std::tm result{};
#ifdef _WIN32
    localtime_s(&result, &value);
#else
    localtime_r(&value, &result);
#endif
    return result;
}

}  // namespace

std::string formatPacketLogEntry(const PacketLogEntry& entry)
{
    const auto time = std::chrono::system_clock::to_time_t(entry.timestamp);
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
        entry.timestamp.time_since_epoch()) % 1000;
    const auto local = localTime(time);

    std::ostringstream output;
    output << std::put_time(&local, "%H:%M:%S") << '.'
           << std::setfill('0') << std::setw(3) << milliseconds.count() << ' '
           << directionText(entry.direction);

    if (entry.address.has_value()) {
        output << " ADDR=" << static_cast<unsigned>(*entry.address);
    }
    if (entry.sequence.has_value()) {
        output << " SEQ=" << static_cast<unsigned>(*entry.sequence);
    }
    if (!entry.messageName.empty()) {
        output << ' ' << entry.messageName;
    }

    output << " CHECK=" << integrityText(entry.integrity);

    if (!entry.rawBytes.empty()) {
        output << " RAW=";
        for (std::size_t index = 0; index < entry.rawBytes.size(); ++index) {
            if (index != 0U) {
                output << ' ';
            }
            output << std::uppercase << std::hex << std::setw(2)
                   << std::setfill('0')
                   << static_cast<unsigned>(entry.rawBytes[index]);
        }
        output << std::dec;
    }

    if (!entry.details.empty()) {
        output << " | " << entry.details;
    }

    return output.str();
}

StreamPacketLogSink::StreamPacketLogSink(std::ostream& stream)
    : stream_(stream)
{
}

void StreamPacketLogSink::write(const PacketLogEntry& entry)
{
    const std::scoped_lock lock(mutex_);
    stream_ << formatPacketLogEntry(entry) << '\n';
    stream_.flush();
}

FilePacketLogSink::FilePacketLogSink(const std::filesystem::path& path)
{
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }
    stream_.open(path, std::ios::out | std::ios::app);
    if (!stream_) {
        throw std::runtime_error("Unable to open packet log file: " + path.string());
    }
}

void FilePacketLogSink::write(const PacketLogEntry& entry)
{
    const std::scoped_lock lock(mutex_);
    stream_ << formatPacketLogEntry(entry) << '\n';
    stream_.flush();
}

bool FilePacketLogSink::isOpen() const noexcept
{
    return stream_.is_open();
}

void PacketLogger::addSink(std::shared_ptr<IPacketLogSink> sink)
{
    if (!sink) {
        throw std::invalid_argument("PacketLogger sink cannot be null");
    }
    const std::scoped_lock lock(mutex_);
    sinks_.push_back(std::move(sink));
}

void PacketLogger::write(const PacketLogEntry& entry) const
{
    std::vector<std::shared_ptr<IPacketLogSink>> sinks;
    {
        const std::scoped_lock lock(mutex_);
        sinks = sinks_;
    }
    for (const auto& sink : sinks) {
        sink->write(entry);
    }
}

}  // namespace reader_emulator::logging
