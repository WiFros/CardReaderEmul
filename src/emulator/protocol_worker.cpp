#include "emulator/protocol_worker.hpp"

#include "osdp/libosdp_peripheral.hpp"
#include "serial/qt_serial_port_transport.hpp"

#include <QMetaObject>
#include <QTimer>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace reader_emulator::emulator {

namespace {

constexpr int ProtocolRefreshIntervalMs = 10;

QByteArray copyBytes(std::span<const std::uint8_t> bytes)
{
    return QByteArray(reinterpret_cast<const char*>(bytes.data()),
                      static_cast<qsizetype>(bytes.size()));
}

}  // namespace

ProtocolWorker::ProtocolWorker(QObject* parent)
    : QObject(parent)
{
}

ProtocolWorker::~ProtocolWorker()
{
    stopConnectionInternal(false);
}

void ProtocolWorker::startConnection(const QString& portName,
                                     quint32 baudRate, int dataBits,
                                     int stopBits, int parity,
                                     int flowControl, int pdAddress)
{
    if (serialTransport_ != nullptr || peripheral_ != nullptr) {
        emit connectionFailed(tr("A connection is already active"));
        return;
    }

    serialTransport_ =
        std::make_unique<serial::QtSerialPortTransport>();
    serialTransport_->setErrorHandler([this](const std::string& message) {
        emit statusMessage(
            tr("Serial error: %1").arg(QString::fromStdString(message)));
        if (serialTransport_ != nullptr && !serialTransport_->isOpen()) {
            QMetaObject::invokeMethod(
                this,
                [this] {
                    if (serialTransport_ != nullptr &&
                        !serialTransport_->isOpen()) {
                        stopConnectionInternal(true);
                    }
                },
                Qt::QueuedConnection);
        }
    });

    serial::SerialSettings serialSettings;
    serialSettings.portName = portName.toStdString();
    serialSettings.baudRate = baudRate;
    serialSettings.dataBits = static_cast<std::uint8_t>(dataBits);
    serialSettings.stopBits = static_cast<serial::StopBits>(stopBits);
    serialSettings.parity = static_cast<serial::Parity>(parity);
    serialSettings.flowControl =
        static_cast<serial::FlowControl>(flowControl);

    if (!serialTransport_->open(serialSettings)) {
        serialTransport_.reset();
        emit connectionFailed(
            tr("Could not open serial port %1").arg(portName));
        return;
    }

    peripheral_ =
        std::make_unique<osdp::LibOsdpPeripheral>(*serialTransport_);
    peripheral_->setErrorHandler([this](const std::string& message) {
        emit statusMessage(
            tr("OSDP error: %1").arg(QString::fromStdString(message)));
    });
    peripheral_->setTrafficHandler(
        [this](osdp::TrafficDirection direction,
               std::span<const std::uint8_t> bytes) {
            emit trafficObserved(direction == osdp::TrafficDirection::Transmit,
                                 copyBytes(bytes));
        });

    osdp::PeripheralConfig peripheralConfig;
    peripheralConfig.address = static_cast<std::uint8_t>(pdAddress);
    peripheralConfig.baudRate = baudRate;
    if (!peripheral_->start(peripheralConfig)) {
        peripheral_.reset();
        serialTransport_->close();
        serialTransport_.reset();
        emit connectionFailed(
            tr("Could not start OSDP PD address %1").arg(pdAddress));
        return;
    }

    if (refreshTimer_ == nullptr) {
        refreshTimer_ = new QTimer(this);
        refreshTimer_->setTimerType(Qt::PreciseTimer);
        refreshTimer_->setInterval(ProtocolRefreshIntervalMs);
        QObject::connect(refreshTimer_, &QTimer::timeout, this,
                         [this] { refreshProtocol(); });
    }

    activePort_ = portName;
    controllerOnline_ = false;
    refreshTimer_->start();
    emit controllerOnlineChanged(false);
    emit connectionSucceeded(portName, baudRate);
}

void ProtocolWorker::stopConnection()
{
    stopConnectionInternal(true);
}

void ProtocolWorker::shutdown()
{
    stopConnectionInternal(false);
}

void ProtocolWorker::refreshProtocol()
{
    if (peripheral_ == nullptr) {
        return;
    }

    peripheral_->refresh();
    const bool online = peripheral_->isControllerOnline();
    if (online != controllerOnline_) {
        controllerOnline_ = online;
        emit controllerOnlineChanged(online);
    }
}

void ProtocolWorker::stopConnectionInternal(bool notifyUi)
{
    if (refreshTimer_ != nullptr) {
        refreshTimer_->stop();
    }

    const bool hadConnection = !activePort_.isEmpty();
    const QString portName = activePort_;
    activePort_.clear();

    if (peripheral_ != nullptr) {
        peripheral_->stop();
        peripheral_.reset();
    }
    if (serialTransport_ != nullptr) {
        serialTransport_->close();
        serialTransport_.reset();
    }

    if (controllerOnline_) {
        controllerOnline_ = false;
        emit controllerOnlineChanged(false);
    }
    if (notifyUi && hadConnection) {
        emit disconnected(portName);
    }
}

}  // namespace reader_emulator::emulator
