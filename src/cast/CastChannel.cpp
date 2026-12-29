#include "CastChannel.h"

#include "Logging.h"

#include <QJsonArray>
#include <QSslSocket>

namespace cj::cast {

namespace {

bool g_plain = false;
constexpr int kHeartbeatMs = 5000;
constexpr int kSilenceMs = 20000;

} // namespace

void CastChannel::setPlainForTests(bool plain) { g_plain = plain; }

CastChannel::CastChannel(QObject* parent)
    : QObject(parent)
{
    m_heartbeat.setInterval(kHeartbeatMs);
    connect(&m_heartbeat, &QTimer::timeout, this, [this] { write(kReceiver, kHeartbeatNs, {{"type", "PING"}}); });
    m_watchdog.setInterval(kSilenceMs);
    m_watchdog.setSingleShot(true);
    connect(&m_watchdog, &QTimer::timeout, this, [this] { fail(tr("The device stopped answering.")); });
}

CastChannel::~CastChannel()
{
    if (m_socket)
        m_socket->abort();
}

bool CastChannel::isOpen() const
{
    return m_socket && m_socket->state() == QAbstractSocket::ConnectedState;
}

void CastChannel::open(const Device& device)
{
    close(false);
    m_device = device;
    m_buffer.clear();
    m_transport.clear();
    m_sessionId.clear();
    m_launching = false;
    auto* socket = new QSslSocket(this);
    m_socket = socket;
    // Cast devices present a certificate of their own making: the channel is
    // encrypted, not authenticated (as in every Cast sender). The device was
    // picked by the person from what this network announced.
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    connect(socket, &QSslSocket::readyRead, this, &CastChannel::onBytes);
    connect(socket, &QSslSocket::errorOccurred, this, [this, socket](QAbstractSocket::SocketError) {
        if (socket == m_socket)
            fail(socket->errorString());
    });
    connect(socket, &QSslSocket::disconnected, this, [this, socket] {
        if (socket == m_socket)
            fail(tr("The device closed the connection."));
    });
    const auto start = [this] {
        write(kReceiver, kConnectionNs, {{"type", "CONNECT"}, {"origin", QJsonObject()}});
        m_heartbeat.start();
        m_watchdog.start();
        sendReceiver({{"type", "GET_STATUS"}});
    };
    if (g_plain) {
        connect(socket, &QSslSocket::connected, this, start);
        socket->connectToHost(device.address, device.port);
    } else {
        connect(socket, &QSslSocket::encrypted, this, start);
        socket->connectToHostEncrypted(device.address.toString(), device.port);
    }
}

void CastChannel::close(bool stopApp)
{
    m_heartbeat.stop();
    m_watchdog.stop();
    if (!m_socket)
        return;
    QSslSocket* socket = m_socket;
    m_socket = nullptr;
    socket->disconnect(this);
    if (socket->state() == QAbstractSocket::ConnectedState) {
        const auto send = [socket](const QString& dest, const QString& ns, const QJsonObject& p) {
            socket->write(encode(kSender, dest, ns, p));
        };
        if (!m_transport.isEmpty())
            send(m_transport, kConnectionNs, {{"type", "CLOSE"}});
        if (stopApp && !m_sessionId.isEmpty())
            send(kReceiver, kReceiverNs, {{"type", "STOP"}, {"sessionId", m_sessionId}, {"requestId", ++m_requestId}});
        send(kReceiver, kConnectionNs, {{"type", "CLOSE"}});
        socket->flush();
        socket->disconnectFromHost();
    }
    socket->deleteLater();
    m_transport.clear();
    m_sessionId.clear();
}

void CastChannel::fail(const QString& why)
{
    if (!m_socket)
        return;
    qCWarning(lcTargets).noquote() << "Cast:" << why;
    close(false);
    emit failed(why);
}

void CastChannel::write(const QString& destination, const QString& ns, const QJsonObject& payload)
{
    if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState)
        m_socket->write(encode(kSender, destination, ns, payload));
}

int CastChannel::sendMedia(QJsonObject payload)
{
    if (m_transport.isEmpty())
        return 0;
    payload.insert("requestId", ++m_requestId);
    write(m_transport, kMediaNs, payload);
    return m_requestId;
}

int CastChannel::sendReceiver(QJsonObject payload)
{
    payload.insert("requestId", ++m_requestId);
    write(kReceiver, kReceiverNs, payload);
    return m_requestId;
}

void CastChannel::onBytes()
{
    if (!m_socket)
        return;
    m_buffer += m_socket->readAll();
    for (;;) {
        bool broken = false;
        const auto m = takeMessage(m_buffer, &broken);
        if (broken)
            return fail(tr("The device sent something that is not a Cast message."));
        if (!m)
            return;
        m_watchdog.start();
        onMessage(*m);
        if (!m_socket)
            return;
    }
}

void CastChannel::onMessage(const Message& m)
{
    const QJsonObject o = m.json();
    const QString type = o.value("type").toString();
    if (m.ns == kHeartbeatNs) {
        if (type == QLatin1String("PING"))
            write(m.source, kHeartbeatNs, {{"type", "PONG"}});
        return;
    }
    if (m.ns == kConnectionNs) {
        if (type == QLatin1String("CLOSE") && m.source == m_transport) {
            m_transport.clear();
            m_sessionId.clear();
            emit appClosed();
        }
        return;
    }
    if (m.ns == kReceiverNs && type == QLatin1String("RECEIVER_STATUS")) {
        const QJsonObject status = o.value("status").toObject();
        const QJsonObject volume = status.value("volume").toObject();
        if (volume.contains("level"))
            emit volumeChanged(volume.value("level").toDouble(), volume.value("muted").toBool());
        QString transport, session;
        for (const QJsonValue& v : status.value("applications").toArray()) {
            const QJsonObject app = v.toObject();
            if (app.value("appId").toString() == kDefaultReceiverApp) {
                transport = app.value("transportId").toString();
                session = app.value("sessionId").toString();
            }
        }
        if (transport.isEmpty()) {
            if (!m_transport.isEmpty()) {  // our app was closed (another sender, the remote)
                m_transport.clear();
                m_sessionId.clear();
                emit appClosed();
            }
            if (!m_launching) {
                m_launching = true;
                sendReceiver({{"type", "LAUNCH"}, {"appId", kDefaultReceiverApp}});
            }
            return;
        }
        m_launching = false;
        if (transport == m_transport)
            return;
        m_transport = transport;
        m_sessionId = session;
        write(m_transport, kConnectionNs, {{"type", "CONNECT"}, {"origin", QJsonObject()}});
        qCInfo(lcTargets) << "Cast: media app ready";
        emit ready();
        return;
    }
    if (m.ns == kReceiverNs && (type == QLatin1String("LAUNCH_ERROR") || type == QLatin1String("INVALID_REQUEST"))) {
        fail(tr("The device would not start its media player."));
        return;
    }
    if (m.ns == kMediaNs)
        emit mediaMessage(o);
}

} // namespace cj::cast
