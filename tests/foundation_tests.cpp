#include "credential/credential.hpp"
#include "logging/packet_logger.hpp"
#include "serial/bounded_byte_queue.hpp"
#include "serial/packet_write_queue.hpp"
#include "serial/serial_settings_validation.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

}  // namespace

int main()
{
    using reader_emulator::credential::Credential;
    using namespace reader_emulator::logging;

    reader_emulator::serial::SerialSettings serialSettings;
    serialSettings.portName = "COM5";
    require(!reader_emulator::serial::validateSerialSettings(serialSettings)
                 .has_value(),
            "default 9600 8N1 serial settings are valid");

    serialSettings.portName.clear();
    require(reader_emulator::serial::validateSerialSettings(serialSettings)
                .has_value(),
            "serial settings require a port name");

    serialSettings.portName = "COM5";
    serialSettings.baudRate = 0;
    require(reader_emulator::serial::validateSerialSettings(serialSettings)
                .has_value(),
            "serial settings reject zero baud");

    serialSettings.baudRate = 9600;
    serialSettings.dataBits = 9;
    require(reader_emulator::serial::validateSerialSettings(serialSettings)
                .has_value(),
            "serial settings reject unsupported data bits");

    serialSettings.dataBits = 8;
    serialSettings.baudRate = std::numeric_limits<std::uint32_t>::max();
    require(reader_emulator::serial::validateSerialSettings(serialSettings)
                .has_value(),
            "serial settings reject baud rates outside the platform API range");

    serialSettings.baudRate = 9600;
    serialSettings.parity =
        static_cast<reader_emulator::serial::Parity>(99);
    require(reader_emulator::serial::validateSerialSettings(serialSettings)
                .has_value(),
            "serial settings reject unknown parity values");

    serialSettings.parity = reader_emulator::serial::Parity::None;
    serialSettings.stopBits =
        static_cast<reader_emulator::serial::StopBits>(99);
    require(reader_emulator::serial::validateSerialSettings(serialSettings)
                .has_value(),
            "serial settings reject unknown stop-bit values");

    serialSettings.stopBits = reader_emulator::serial::StopBits::One;
    serialSettings.flowControl =
        static_cast<reader_emulator::serial::FlowControl>(99);
    require(reader_emulator::serial::validateSerialSettings(serialSettings)
                .has_value(),
            "serial settings reject unknown flow-control values");

    serialSettings.flowControl = reader_emulator::serial::FlowControl::None;
    require(!reader_emulator::serial::validateSerialSettings(serialSettings)
                 .has_value(),
            "serial settings remain valid after boundary checks");

    reader_emulator::serial::BoundedByteQueue receiveQueue(5U);
    const std::array<std::uint8_t, 3> firstChunk{0x53, 0x00, 0x08};
    const std::array<std::uint8_t, 2> secondChunk{0x00, 0x04};
    const std::array<std::uint8_t, 1> overflowChunk{0xA1};
    require(receiveQueue.append(firstChunk),
            "receive queue accepts a fragmented packet prefix");
    require(receiveQueue.append(secondChunk),
            "receive queue accepts the remaining capacity");
    require(!receiveQueue.append(overflowChunk) && receiveQueue.size() == 5U,
            "receive queue rejects overflow atomically");
    std::array<std::uint8_t, 4> receiveDestination{};
    require(receiveQueue.read(receiveDestination) == 4U,
            "receive queue supports bounded protocol reads");
    require(receiveDestination == std::array<std::uint8_t, 4>{0x53, 0x00,
                                                               0x08, 0x00},
            "receive queue preserves stream byte order");
    require(receiveQueue.size() == 1U,
            "receive queue retains unread packet bytes");
    require(receiveQueue.append(firstChunk),
            "receive queue accepts bytes across ring wrap-around");
    std::array<std::uint8_t, 4> wrappedDestination{};
    require(receiveQueue.read(wrappedDestination) == 4U &&
                wrappedDestination ==
                    std::array<std::uint8_t, 4>{0x04, 0x53, 0x00, 0x08},
            "receive queue preserves order across ring wrap-around");
    receiveQueue.clear();
    require(receiveQueue.empty(), "receive queue can be flushed");

    reader_emulator::serial::BoundedByteQueue zeroCapacityQueue(0U);
    require(zeroCapacityQueue.append({}) &&
                !zeroCapacityQueue.append(overflowChunk),
            "zero-capacity receive queue handles empty input safely");

    reader_emulator::serial::PacketWriteQueue writeQueue(6U);
    const std::array<std::uint8_t, 4> firstPacket{0x53, 0x00, 0x08, 0x00};
    const std::array<std::uint8_t, 2> secondPacket{0xAA, 0x55};
    const std::array<std::uint8_t, 1> overflowPacket{0xFF};
    require(writeQueue.enqueue(firstPacket),
            "write queue accepts a complete first packet");
    require(writeQueue.enqueue(secondPacket),
            "write queue accepts a complete second packet");
    require(!writeQueue.enqueue(overflowPacket),
            "write queue rejects capacity overflow atomically");
    require(writeQueue.queuedBytes() == 6U,
            "rejected packet does not alter queued byte count");
    require(writeQueue.front().size() == 4U && writeQueue.front()[0] == 0x53,
            "write queue exposes the first packet boundary");
    require(writeQueue.consume(2U),
            "write queue accepts a partial platform write");
    require(writeQueue.front().size() == 2U && writeQueue.front()[0] == 0x08,
            "partial write advances only within the first packet");
    require(writeQueue.consume(2U),
            "write queue completes the first packet");
    require(writeQueue.front().size() == 2U && writeQueue.front()[0] == 0xAA,
            "second packet follows only after first packet completion");
    require(!writeQueue.consume(3U),
            "write queue rejects consumption beyond the current packet");
    require(writeQueue.queuedBytes() == 2U,
            "failed consumption leaves the queue unchanged");
    require(writeQueue.consume(2U) && writeQueue.empty(),
            "write queue becomes empty after all bytes are consumed");

    const Credential nonByteAligned{{0x65, 0x95, 0x2D, 0x40}, 26};
    require(nonByteAligned.requiredByteCount() == 4,
            "26 bits require four storage bytes");
    require(nonByteAligned.isWellFormed(),
            "non-byte-aligned credential is well formed");

    const Credential wrongSize{{0x65, 0x95, 0x2D}, 26};
    require(!wrongSize.isWellFormed(),
            "credential rejects a storage size shorter than ceil(bits/8)");

    PacketLogEntry entry;
    entry.direction = Direction::Receive;
    entry.address = 0;
    entry.sequence = 2;
    entry.messageName = "POLL";
    entry.rawBytes = {0x53, 0x00, 0x08, 0x00};
    entry.integrity = IntegrityStatus::Valid;

    const std::string formatted = formatPacketLogEntry(entry);
    require(formatted.find("RX ADDR=0 SEQ=2 POLL CHECK=OK") != std::string::npos,
            "packet log contains decoded metadata");
    require(formatted.find("RAW=53 00 08 00") != std::string::npos,
            "packet log contains a hexadecimal dump");

    std::cout << "foundation tests passed\n";
    return EXIT_SUCCESS;
}
