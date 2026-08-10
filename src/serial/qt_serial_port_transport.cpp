#include "serial/qt_serial_port_transport.hpp"

#include "serial/serial_settings_validation.hpp"

#include <QIODevice>
#include <QSerialPortInfo>

#include <utility>

namespace reader_emulator::serial {
namespace {

QSerialPort::DataBits toQtDataBits(std::uint8_t dataBits)
{
    switch (dataBits) {
    case 5:
        return QSerialPort::Data5;
    case 6:
        return QSerialPort::Data6;
    case 7:
        return QSerialPort::Data7;
    case 8:
        return QSerialPort::Data8;
    default:
        return QSerialPort::Data8;
    }
}

QSerialPort::Parity toQtParity(Parity parity)
{
    switch (parity) {
    case Parity::None:
        return QSerialPort::NoParity;
    case Parity::Even:
        return QSerialPort::EvenParity;
    case Parity::Odd:
        return QSerialPort::OddParity;
    }
    return QSerialPort::NoParity;
}

QSerialPort::StopBits toQtStopBits(StopBits stopBits)
{
    switch (stopBits) {
    case StopBits::One:
        return QSerialPort::OneStop;
    case StopBits::OneAndHalf:
        return QSerialPort::OneAndHalfStop;
    case StopBits::Two:
        return QSerialPort::TwoStop;
    }
    return QSerialPort::OneStop;
}

QSerialPort::FlowControl toQtFlowControl(FlowControl flowControl)
{
    switch (flowControl) {
    case FlowControl::None:
        return QSerialPort::NoFlowControl;
    case FlowControl::Hardware:
        return QSerialPort::HardwareControl;
    case FlowControl::Software:
        return QSerialPort::SoftwareControl;
    }
    return QSerialPort::NoFlowControl;
}

}  // namespace

QtSerialPortTransport::QtSerialPortTransport(QObject* parent)
    : QObject(parent)
{
    QObject::connect(&serialPort_, &QSerialPort::readyRead, this,
                     [this] { readAvailableData(); });
    QObject::connect(&serialPort_, &QSerialPort::bytesWritten, this,
                     [this](qint64) { pumpTransmitQueue(); });
    QObject::connect(&serialPort_, &QSerialPort::errorOccurred, this,
                     [this](QSerialPort::SerialPortError error) {
                         handleSerialError(error);
                     });
}

QtSerialPortTransport::~QtSerialPortTransport()
{
    close();
}

std::vector<SerialPortDescriptor> QtSerialPortTransport::availablePorts()
{
    std::vector<SerialPortDescriptor> result;
    const auto ports = QSerialPortInfo::availablePorts();
    result.reserve(static_cast<std::size_t>(ports.size()));

    for (const auto& port : ports) {
        result.push_back({
            port.portName().toStdString(),
            port.description().toStdString(),
            port.manufacturer().toStdString(),
            port.serialNumber().toStdString(),
        });
    }
    return result;
}

bool QtSerialPortTransport::open(const SerialSettings& settings)
{
    if (const auto error = validateSerialSettings(settings); error.has_value()) {
        reportError(*error);
        return false;
    }

    close();
    serialPort_.setPortName(QString::fromStdString(settings.portName));

    const bool configured =
        serialPort_.setBaudRate(static_cast<qint32>(settings.baudRate)) &&
        serialPort_.setDataBits(toQtDataBits(settings.dataBits)) &&
        serialPort_.setParity(toQtParity(settings.parity)) &&
        serialPort_.setStopBits(toQtStopBits(settings.stopBits)) &&
        serialPort_.setFlowControl(toQtFlowControl(settings.flowControl));

    if (!configured) {
        reportError("The selected serial settings are not supported");
        return false;
    }

    if (!serialPort_.open(QIODevice::ReadWrite)) {
        reportError(serialPort_.errorString().toStdString());
        return false;
    }

    return true;
}

void QtSerialPortTransport::close()
{
    closing_ = true;
    if (serialPort_.isOpen()) {
        serialPort_.close();
    }
    transmitQueue_.clear();
    closing_ = false;
}

bool QtSerialPortTransport::isOpen() const
{
    return serialPort_.isOpen();
}

bool QtSerialPortTransport::write(std::span<const std::uint8_t> bytes)
{
    if (!serialPort_.isOpen()) {
        reportError("Cannot write because the serial port is not open");
        return false;
    }
    if (bytes.empty()) {
        return true;
    }
    if (!transmitQueue_.enqueue(bytes)) {
        reportError("Serial transmit queue is full");
        return false;
    }
    pumpTransmitQueue();
    return true;
}

void QtSerialPortTransport::setReceiveHandler(ReceiveHandler handler)
{
    receiveHandler_ = std::move(handler);
}

void QtSerialPortTransport::setErrorHandler(ErrorHandler handler)
{
    errorHandler_ = std::move(handler);
}

void QtSerialPortTransport::readAvailableData()
{
    const QByteArray data = serialPort_.readAll();
    if (data.isEmpty() || !receiveHandler_) {
        return;
    }

    const auto* begin = reinterpret_cast<const std::uint8_t*>(data.constData());
    receiveHandler_(std::span<const std::uint8_t>(
        begin, static_cast<std::size_t>(data.size())));
}

void QtSerialPortTransport::pumpTransmitQueue()
{
    if (!serialPort_.isOpen()) {
        return;
    }

    while (!transmitQueue_.empty()) {
        const std::span<const std::uint8_t> front = transmitQueue_.front();
        const std::size_t frontSize = front.size();
        const qint64 accepted = serialPort_.write(
            reinterpret_cast<const char*>(front.data()),
            static_cast<qint64>(frontSize));

        if (accepted < 0) {
            reportError(serialPort_.errorString().toStdString());
            return;
        }
        if (accepted == 0) {
            return;
        }

        if (!transmitQueue_.consume(static_cast<std::size_t>(accepted)) ||
            static_cast<std::size_t>(accepted) < frontSize) {
            return;
        }
    }
}

void QtSerialPortTransport::handleSerialError(
    QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError || closing_) {
        return;
    }

    const bool fatal = error == QSerialPort::ResourceError ||
                       error == QSerialPort::DeviceNotFoundError ||
                       error == QSerialPort::PermissionError;
    const std::string message = serialPort_.errorString().toStdString();

    if (fatal) {
        close();
    }
    reportError(message);
}

void QtSerialPortTransport::reportError(const std::string& message)
{
    if (errorHandler_) {
        errorHandler_(message);
    }
}

}  // namespace reader_emulator::serial
