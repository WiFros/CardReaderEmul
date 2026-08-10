#include "ui/main_window.hpp"

#include "serial/i_serial_transport.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidget>

namespace reader_emulator::ui {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    buildUi();
    configureProtocolWorker();
    refreshSerialPorts();
    setConnectedState(false);
}

void MainWindow::buildUi()
{
    setWindowTitle(tr("OSDP Reader Emulator"));
    resize(960, 760);

    auto* central = new QWidget(this);
    auto* page = new QVBoxLayout(central);

    auto* connectionGroup = new QGroupBox(tr("Connection"), central);
    auto* connectionLayout = new QGridLayout(connectionGroup);

    portCombo_ = new QComboBox(connectionGroup);
    refreshPortsButton_ = new QPushButton(tr("Refresh"), connectionGroup);

    baudCombo_ = new QComboBox(connectionGroup);
    baudCombo_->addItem("9600", 9600);
    baudCombo_->addItem("19200", 19200);
    baudCombo_->addItem("38400", 38400);
    baudCombo_->addItem("57600", 57600);
    baudCombo_->addItem("115200", 115200);
    baudCombo_->addItem("230400", 230400);

    dataBitsCombo_ = new QComboBox(connectionGroup);
    dataBitsCombo_->addItem("8", 8);
    dataBitsCombo_->addItem("7", 7);
    dataBitsCombo_->addItem("6", 6);
    dataBitsCombo_->addItem("5", 5);

    stopBitsCombo_ = new QComboBox(connectionGroup);
    stopBitsCombo_->addItem(tr("1"), static_cast<int>(serial::StopBits::One));
    stopBitsCombo_->addItem(tr("1.5"), static_cast<int>(serial::StopBits::OneAndHalf));
    stopBitsCombo_->addItem(tr("2"), static_cast<int>(serial::StopBits::Two));

    parityCombo_ = new QComboBox(connectionGroup);
    parityCombo_->addItem(tr("None"), static_cast<int>(serial::Parity::None));
    parityCombo_->addItem(tr("Even"), static_cast<int>(serial::Parity::Even));
    parityCombo_->addItem(tr("Odd"), static_cast<int>(serial::Parity::Odd));

    flowControlCombo_ = new QComboBox(connectionGroup);
    flowControlCombo_->addItem(tr("None"), static_cast<int>(serial::FlowControl::None));
    flowControlCombo_->addItem(tr("Hardware"), static_cast<int>(serial::FlowControl::Hardware));
    flowControlCombo_->addItem(tr("Software"), static_cast<int>(serial::FlowControl::Software));

    addressSpin_ = new QSpinBox(connectionGroup);
    addressSpin_->setRange(0, 126);

    connectButton_ = new QPushButton(tr("Connect"), connectionGroup);
    disconnectButton_ = new QPushButton(tr("Disconnect"), connectionGroup);
    connectionStatus_ = new QLabel(tr("● Not connected"), connectionGroup);
    connectionStatus_->setStyleSheet("color: #a33;");

    QObject::connect(refreshPortsButton_, &QPushButton::clicked, this, &MainWindow::refreshSerialPorts);
    QObject::connect(connectButton_, &QPushButton::clicked, this, &MainWindow::connectSerialPort);
    QObject::connect(disconnectButton_, &QPushButton::clicked, this, &MainWindow::disconnectSerialPort);

    connectionLayout->addWidget(new QLabel(tr("COM Port:"), connectionGroup), 0, 0);
    connectionLayout->addWidget(portCombo_, 0, 1);
    connectionLayout->addWidget(refreshPortsButton_, 0, 2);
    connectionLayout->addWidget(new QLabel(tr("Baud Rate:"), connectionGroup), 0, 3);
    connectionLayout->addWidget(baudCombo_, 0, 4);
    connectionLayout->addWidget(new QLabel(tr("PD Address:"), connectionGroup), 0, 5);
    connectionLayout->addWidget(addressSpin_, 0, 6);
    connectionLayout->addWidget(new QLabel(tr("Data Bits:"), connectionGroup), 1, 0);
    connectionLayout->addWidget(dataBitsCombo_, 1, 1);
    connectionLayout->addWidget(new QLabel(tr("Stop Bits:"), connectionGroup), 1, 2);
    connectionLayout->addWidget(stopBitsCombo_, 1, 3);
    connectionLayout->addWidget(connectButton_, 1, 4);
    connectionLayout->addWidget(disconnectButton_, 1, 5, 1, 2);
    connectionLayout->addWidget(new QLabel(tr("Parity:"), connectionGroup), 2, 0);
    connectionLayout->addWidget(parityCombo_, 2, 1);
    connectionLayout->addWidget(new QLabel(tr("Flow Control:"), connectionGroup), 2, 2);
    connectionLayout->addWidget(flowControlCombo_, 2, 3);
    connectionLayout->addWidget(connectionStatus_, 2, 4, 1, 3);

    auto* credentialGroup = new QGroupBox(tr("Credential"), central);
    auto* credentialLayout = new QGridLayout(credentialGroup);
    auto* inputType = new QComboBox(credentialGroup);
    inputType->addItems({tr("Binary RAW"), tr("HEX")});

    auto* bitLength = new QSpinBox(credentialGroup);
    bitLength->setRange(1, 512);
    bitLength->setValue(26);

    auto* bitLengthOverride = new QCheckBox(tr("Override inferred length"), credentialGroup);
    bitLengthOverride->setChecked(false);

    auto* rawData = new QPlainTextEdit(credentialGroup);
    rawData->setPlaceholderText(tr("01100101100101010010110101"));
    rawData->setMaximumBlockCount(8);
    rawData->setMinimumHeight(90);

    tagCardButton_ = new QPushButton(tr("Tag Card"), credentialGroup);
    tagCardButton_->setEnabled(false);
    tagCardButton_->setToolTip(tr("Credential parsing and event queue arrive in Phases 6–7"));

    credentialLayout->addWidget(new QLabel(tr("Input Type:"), credentialGroup), 0, 0);
    credentialLayout->addWidget(inputType, 0, 1);
    credentialLayout->addWidget(new QLabel(tr("Bit Length:"), credentialGroup), 0, 2);
    credentialLayout->addWidget(bitLength, 0, 3);
    credentialLayout->addWidget(bitLengthOverride, 0, 4);
    credentialLayout->addWidget(new QLabel(tr("RAW Data:"), credentialGroup), 1, 0);
    credentialLayout->addWidget(rawData, 1, 1, 1, 4);
    credentialLayout->addWidget(tagCardButton_, 1, 5);

    auto* pendingGroup = new QGroupBox(tr("Pending Events"), central);
    auto* pendingLayout = new QHBoxLayout(pendingGroup);
    pendingCount_ = new QLabel(tr("0 × Card Event"), pendingGroup);
    clearPendingButton_ = new QPushButton(tr("Clear"), pendingGroup);
    clearPendingButton_->setEnabled(false);
    pendingLayout->addWidget(pendingCount_);
    pendingLayout->addStretch();
    pendingLayout->addWidget(clearPendingButton_);

    auto* monitorGroup = new QGroupBox(tr("Packet Monitor"), central);
    auto* monitorLayout = new QVBoxLayout(monitorGroup);
    packetMonitor_ = new QPlainTextEdit(monitorGroup);
    packetMonitor_->setReadOnly(true);
    packetMonitor_->setPlaceholderText(tr("Serial RX bytes and later decoded OSDP packets will appear here."));
    packetMonitor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    monitorLayout->addWidget(packetMonitor_);

    page->addWidget(connectionGroup);
    page->addWidget(credentialGroup);
    page->addWidget(pendingGroup);
    page->addWidget(monitorGroup, 1);

    setCentralWidget(central);
    statusBar()->showMessage(tr("Phase 4 protocol worker ready — waiting for serial connection"));
}

}  // namespace reader_emulator::ui
