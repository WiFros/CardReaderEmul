#include "ui/main_window.hpp"

#include "emulator/protocol_worker.hpp"
#include "logging/packet_logger.hpp"
#include "serial/i_serial_transport.hpp"
#include "serial/qt_serial_port_transport.hpp"

#include <QByteArray>
#include <QComboBox>
#include <QLabel>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QString>
#include <QThread>
#include <QVariant>

#include <cstdint>

namespace reader_emulator::ui {

MainWindow::~MainWindow()
{
    if (protocolThread_ != nullptr && protocolThread_->isRunning()) {
        if (protocolWorker_ != nullptr) {
            QMetaObject::invokeMethod(protocolWorker_, "shutdown",
                                      Qt::BlockingQueuedConnection);
        }
        protocolThread_->quit();
        protocolThread_->wait();
    }
}

void MainWindow::configureProtocolWorker()
{
    protocolThread_ = new QThread(this);
    protocolWorker_ = new emulator::ProtocolWorker;
    protocolWorker_->moveToThread(protocolThread_);

    QObject::connect(protocolThread_, &QThread::finished, protocolWorker_,
                     &QObject::deleteLater);
    QObject::connect(
        protocolWorker_, &emulator::ProtocolWorker::connectionSucceeded, this,
        [this](const QString& portName, quint32 baudRate) {
            setConnectedState(true);
            appendSystemLog(tr("OSDP PD started on %1 at %2 baud")
                                .arg(portName)
                                .arg(static_cast<qulonglong>(baudRate)));
            statusBar()->showMessage(
                tr("Connected to %1; waiting for controller")
                    .arg(portName));
        });
    QObject::connect(
        protocolWorker_, &emulator::ProtocolWorker::connectionFailed, this,
        [this](const QString& message) {
            setConnectedState(false);
            appendSystemLog(message);
            statusBar()->showMessage(message, 10000);
        });
    QObject::connect(
        protocolWorker_, &emulator::ProtocolWorker::disconnected, this,
        [this](const QString& portName) {
            setConnectedState(false);
            appendSystemLog(tr("Disconnected from %1").arg(portName));
            statusBar()->showMessage(tr("Not connected"));
        });
    QObject::connect(
        protocolWorker_, &emulator::ProtocolWorker::controllerOnlineChanged,
        this, [this](bool online) { setControllerOnlineState(online); });
    QObject::connect(
        protocolWorker_, &emulator::ProtocolWorker::trafficObserved, this,
        [this](bool transmitted, const QByteArray& bytes) {
            appendTrafficBytes(transmitted, bytes);
        });
    QObject::connect(
        protocolWorker_, &emulator::ProtocolWorker::statusMessage, this,
        [this](const QString& message) {
            appendSystemLog(message);
            statusBar()->showMessage(message, 10000);
        });

    protocolThread_->start();
}

void MainWindow::refreshSerialPorts()
{
    if (serialConnected_ || connecting_) {
        return;
    }

    const QString previousPort = portCombo_->currentData().toString();
    portCombo_->clear();

    const auto ports = serial::QtSerialPortTransport::availablePorts();
    for (const auto& port : ports) {
        const QString portName = QString::fromStdString(port.portName);
        const QString description = QString::fromStdString(port.description);
        const QString displayName = description.isEmpty()
                                        ? portName
                                        : tr("%1 — %2")
                                              .arg(portName, description);

        portCombo_->addItem(displayName, portName);
        const QString tooltip =
            tr("Manufacturer: %1\nSerial: %2")
                .arg(QString::fromStdString(port.manufacturer),
                     QString::fromStdString(port.serialNumber));
        portCombo_->setItemData(portCombo_->count() - 1, tooltip,
                                Qt::ToolTipRole);
    }

    if (ports.empty()) {
        portCombo_->addItem(tr("No serial ports found"), QString{});
    } else if (!previousPort.isEmpty()) {
        const int previousIndex = portCombo_->findData(previousPort);
        if (previousIndex >= 0) {
            portCombo_->setCurrentIndex(previousIndex);
        }
    }

    setConnectedState(false);
    statusBar()->showMessage(
        tr("Found %1 serial port(s)")
            .arg(static_cast<qulonglong>(ports.size())),
        5000);
}

void MainWindow::connectSerialPort()
{
    if (protocolWorker_ == nullptr || connecting_ || serialConnected_) {
        return;
    }

    const QString portName = portCombo_->currentData().toString();
    const quint32 baudRate = baudCombo_->currentData().toUInt();
    const int dataBits = dataBitsCombo_->currentData().toInt();
    const int stopBits = stopBitsCombo_->currentData().toInt();
    const int parity = parityCombo_->currentData().toInt();
    const int flowControl = flowControlCombo_->currentData().toInt();
    const int pdAddress = addressSpin_->value();

    setConnectingState(true);
    statusBar()->showMessage(tr("Connecting to %1...").arg(portName));
    QMetaObject::invokeMethod(
        protocolWorker_,
        [worker = protocolWorker_, portName, baudRate, dataBits, stopBits,
         parity, flowControl, pdAddress] {
            worker->startConnection(portName, baudRate, dataBits, stopBits,
                                    parity, flowControl, pdAddress);
        },
        Qt::QueuedConnection);
}

void MainWindow::disconnectSerialPort()
{
    if (protocolWorker_ == nullptr || (!serialConnected_ && !connecting_)) {
        setConnectedState(false);
        return;
    }

    statusBar()->showMessage(tr("Disconnecting..."));
    QMetaObject::invokeMethod(protocolWorker_, "stopConnection",
                              Qt::QueuedConnection);
}

void MainWindow::setConnectedState(bool connected)
{
    serialConnected_ = connected;
    connecting_ = false;
    if (!connected) {
        controllerOnline_ = false;
    }
    updateConnectionControls();
}

void MainWindow::setConnectingState(bool connecting)
{
    connecting_ = connecting;
    if (connecting) {
        serialConnected_ = false;
        controllerOnline_ = false;
    }
    updateConnectionControls();
}

void MainWindow::setControllerOnlineState(bool online)
{
    if (!serialConnected_) {
        controllerOnline_ = false;
        updateConnectionControls();
        return;
    }

    const bool changed = controllerOnline_ != online;
    controllerOnline_ = online;
    updateConnectionControls();
    if (changed) {
        appendSystemLog(online ? tr("Controller is online; OSDP polling active")
                               : tr("Controller is offline"));
    }
}

void MainWindow::updateConnectionControls()
{
    const bool locked = connecting_ || serialConnected_;
    const bool hasSelectedPort =
        !portCombo_->currentData().toString().isEmpty();

    portCombo_->setEnabled(!locked);
    refreshPortsButton_->setEnabled(!locked);
    baudCombo_->setEnabled(!locked);
    dataBitsCombo_->setEnabled(!locked);
    stopBitsCombo_->setEnabled(!locked);
    parityCombo_->setEnabled(!locked);
    flowControlCombo_->setEnabled(!locked);
    addressSpin_->setEnabled(!locked);
    connectButton_->setEnabled(!locked && hasSelectedPort);
    disconnectButton_->setEnabled(locked);

    if (connecting_) {
        connectionStatus_->setText(tr("● Connecting"));
        connectionStatus_->setStyleSheet("color: #a06a00;");
    } else if (serialConnected_ && controllerOnline_) {
        connectionStatus_->setText(tr("● Connected — CP online"));
        connectionStatus_->setStyleSheet("color: #287a3b;");
    } else if (serialConnected_) {
        connectionStatus_->setText(tr("● Connected — waiting for CP"));
        connectionStatus_->setStyleSheet("color: #a06a00;");
    } else {
        connectionStatus_->setText(tr("● Not connected"));
        connectionStatus_->setStyleSheet("color: #a33;");
    }
}

void MainWindow::appendSystemLog(const QString& message)
{
    logging::PacketLogEntry entry;
    entry.direction = logging::Direction::System;
    entry.messageName = "PROTOCOL";
    entry.details = message.toStdString();
    packetMonitor_->appendPlainText(
        QString::fromStdString(logging::formatPacketLogEntry(entry)));
}

void MainWindow::appendTrafficBytes(bool transmitted, const QByteArray& bytes)
{
    if (bytes.isEmpty()) {
        return;
    }

    logging::PacketLogEntry entry;
    entry.direction = transmitted ? logging::Direction::Transmit
                                  : logging::Direction::Receive;
    entry.messageName = "OSDP CHANNEL BYTES";
    const auto* begin =
        reinterpret_cast<const std::uint8_t*>(bytes.constData());
    entry.rawBytes.assign(begin,
                          begin + static_cast<std::size_t>(bytes.size()));
    entry.integrity = logging::IntegrityStatus::NotChecked;
    packetMonitor_->appendPlainText(
        QString::fromStdString(logging::formatPacketLogEntry(entry)));
}

}  // namespace reader_emulator::ui
