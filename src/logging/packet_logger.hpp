#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace reader_emulator::logging {

enum class Direction {
    Receive,
    Transmit,
    System,
};

enum class IntegrityStatus {
    NotChecked,
    Valid,
    Invalid,
};

struct PacketLogEntry {
    std::chrono::system_clock::time_point timestamp{
        std::chrono::system_clock::now()};
    Direction direction{Direction::System};
    std::optional<std::uint8_t> address;
    std::optional<std::uint8_t> sequence;
    std::string messageName;
    std::vector<std::uint8_t> rawBytes;
    IntegrityStatus integrity{IntegrityStatus::NotChecked};
    std::string details;
};

[[nodiscard]] std::string formatPacketLogEntry(const PacketLogEntry& entry);

class IPacketLogSink {
public:
    virtual ~IPacketLogSink() = default;
    virtual void write(const PacketLogEntry& entry) = 0;
};

class StreamPacketLogSink final : public IPacketLogSink {
public:
    explicit StreamPacketLogSink(std::ostream& stream);
    void write(const PacketLogEntry& entry) override;

private:
    std::ostream& stream_;
    std::mutex mutex_;
};

class FilePacketLogSink final : public IPacketLogSink {
public:
    explicit FilePacketLogSink(const std::filesystem::path& path);
    void write(const PacketLogEntry& entry) override;
    [[nodiscard]] bool isOpen() const noexcept;

private:
    std::ofstream stream_;
    std::mutex mutex_;
};

class PacketLogger final {
public:
    void addSink(std::shared_ptr<IPacketLogSink> sink);
    void write(const PacketLogEntry& entry) const;

private:
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<IPacketLogSink>> sinks_;
};

}  // namespace reader_emulator::logging
