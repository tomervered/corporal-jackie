#pragma once
// One connection to a Cast device: TLS to port 8009, the virtual connection
// to the device's receiver, the heartbeat, and the Default Media Receiver
// app on the TV (launched, then talked to). The media commands themselves
// are CastTarget's.

#include "CastDiscovery.h"
#include "CastProtocol.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QSslSocket;

namespace cj::cast {

class CastChannel : public QObject
{
    Q_OBJECT

public:
    explicit CastChannel(QObject* parent = nullptr);
    ~CastChannel() override;

    // Connects and starts the media app. appReady() follows.
    void open(const Device& device);
    // Leaves; stopApp also closes the app on the TV.
    void close(bool stopApp);
    bool isOpen() const;
    bool appReady() const { return !m_transport.isEmpty(); }
    QString sessionId() const { return m_sessionId; }
    Device device() const { return m_device; }

    // A message to the media app; returns its requestId (0 when no app).
    int sendMedia(QJsonObject payload);
    // A message to the device itself (volume, status).
    int sendReceiver(QJsonObject payload);

    // Tests: no TLS (a fake device on 127.0.0.1).
    static void setPlainForTests(bool plain);

signals:
    void ready();                                 // the media app is up
    void mediaMessage(const QJsonObject& message);
    void volumeChanged(double level, bool muted); // 0..1
    void failed(const QString& why);              // the connection is gone
    void appClosed();                             // someone else took the TV

private:
    void onBytes();
    void onMessage(const Message& m);
    void write(const QString& destination, const QString& ns, const QJsonObject& payload);
    void fail(const QString& why);

    Device m_device;
    QPointer<QSslSocket> m_socket;
    QByteArray m_buffer;
    QTimer m_heartbeat;
    QTimer m_watchdog;  // nothing heard for a while: the device is gone
    QString m_transport;
    QString m_sessionId;
    int m_requestId = 0;
    bool m_launching = false;
};

} // namespace cj::cast
