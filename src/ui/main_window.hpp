#pragma once

#include <QMainWindow>

#include <cstddef>
#include <cstdint>

class QByteArray;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QString;
class QThread;

namespace reader_emulator::emulator {
class ProtocolWorker;
}

namespace reader_emulator::ui {

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

private:
    void buildUi();
    void configureProtocolWorker();
    void refreshSerialPorts();
    void connectSerialPort();
    void disconnectSerialPort();
    void setConnectedState(bool connected);
    void setConnectingState(bool connecting);
    void setControllerOnlineState(bool online);
    void updateConnectionControls();
    void appendSystemLog(const QString& message);
    void appendTrafficBytes(bool transmitted, const QByteArray& bytes);

    QLabel* connectionStatus_{nullptr};
    QLabel* pendingCount_{nullptr};
    QComboBox* portCombo_{nullptr};
    QComboBox* baudCombo_{nullptr};
    QComboBox* dataBitsCombo_{nullptr};
    QComboBox* stopBitsCombo_{nullptr};
    QComboBox* parityCombo_{nullptr};
    QComboBox* flowControlCombo_{nullptr};
    QSpinBox* addressSpin_{nullptr};
    QPushButton* refreshPortsButton_{nullptr};
    QPushButton* connectButton_{nullptr};
    QPushButton* disconnectButton_{nullptr};
    QPushButton* tagCardButton_{nullptr};
    QPushButton* clearPendingButton_{nullptr};
    QPlainTextEdit* packetMonitor_{nullptr};
    QThread* protocolThread_{nullptr};
    emulator::ProtocolWorker* protocolWorker_{nullptr};
    bool connecting_{false};
    bool serialConnected_{false};
    bool controllerOnline_{false};
};

}  // namespace reader_emulator::ui
