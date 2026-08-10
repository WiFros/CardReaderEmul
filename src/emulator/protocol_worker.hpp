#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QtGlobal>

#include <memory>

class QTimer;

namespace reader_emulator::osdp {
class LibOsdpPeripheral;
}

namespace reader_emulator::serial {
class QtSerialPortTransport;
}

namespace reader_emulator::emulator {

// Lives entirely on the protocol thread. The serial QObject, LibOSDP context,
// and refresh timer are created and destroyed from this object's thread.
class ProtocolWorker final : public QObject {
    Q_OBJECT

public:
    explicit ProtocolWorker(QObject* parent = nullptr);
    ~ProtocolWorker() override;

public slots:
    void startConnection(const QString& portName, quint32 baudRate,
                         int dataBits, int stopBits, int parity,
                         int flowControl, int pdAddress);
    void stopConnection();
    void shutdown();

signals:
    void connectionSucceeded(const QString& portName, quint32 baudRate);
    void connectionFailed(const QString& message);
    void disconnected(const QString& portName);
    void controllerOnlineChanged(bool online);
    void trafficObserved(bool transmitted, const QByteArray& bytes);
    void statusMessage(const QString& message);

private:
    void refreshProtocol();
    void stopConnectionInternal(bool notifyUi);

    std::unique_ptr<serial::QtSerialPortTransport> serialTransport_;
    std::unique_ptr<osdp::LibOsdpPeripheral> peripheral_;
    QTimer* refreshTimer_{nullptr};
    QString activePort_;
    bool controllerOnline_{false};
};

}  // namespace reader_emulator::emulator
