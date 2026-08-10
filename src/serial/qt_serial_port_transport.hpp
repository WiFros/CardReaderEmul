#pragma once

#include "serial/i_serial_transport.hpp"
#include "serial/packet_write_queue.hpp"

#include <QByteArray>
#include <QObject>
#include <QSerialPort>

#include <cstddef>
#include <string>
#include <vector>

namespace reader_emulator::serial {

struct SerialPortDescriptor {
    std::string portName;
    std::string description;
    std::string manufacturer;
    std::string serialNumber;
};

class QtSerialPortTransport final : public QObject, public ISerialTransport {
public:
    explicit QtSerialPortTransport(QObject* parent = nullptr);
    ~QtSerialPortTransport() override;

    [[nodiscard]] static std::vector<SerialPortDescriptor> availablePorts();

    bool open(const SerialSettings& settings) override;
    void close() override;
    [[nodiscard]] bool isOpen() const override;
    bool write(std::span<const std::uint8_t> bytes) override;
    void setReceiveHandler(ReceiveHandler handler) override;
    void setErrorHandler(ErrorHandler handler) override;

private:
    static constexpr std::size_t MaxApplicationTxQueueBytes = 1024U * 1024U;

    void readAvailableData();
    void pumpTransmitQueue();
    void handleSerialError(QSerialPort::SerialPortError error);
    void reportError(const std::string& message);

    QSerialPort serialPort_;
    PacketWriteQueue transmitQueue_{MaxApplicationTxQueueBytes};
    ReceiveHandler receiveHandler_;
    ErrorHandler errorHandler_;
    bool closing_{false};
};

}  // namespace reader_emulator::serial
