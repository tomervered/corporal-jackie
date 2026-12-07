#include "LinkInbox.h"

#include "Logging.h"
#include "Preferences.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>

#include <algorithm>
#include <utility>
#ifdef Q_OS_WIN
#  include <windows.h>
#endif

namespace cj {

namespace {

constexpr quint32 kMagic = 0x434A4C31;  // "CJL1"

} // namespace

LinkInbox::LinkInbox(const QString& name, Preferences& prefs, QObject* parent)
    : QObject(parent)
    , m_name(name)
    , m_prefs(prefs)
{
    connect(&m_prefs, &Preferences::privacyChanged, this, &LinkInbox::flushHeld);
}

LinkInbox::~LinkInbox() = default;

QString LinkInbox::serverName(const QString& dataDir)
{
    // The user's name keeps two people on one computer apart (on Windows the
    // pipe namespace is shared by all sessions); the folder keeps profiles apart.
    const QByteArray who = qEnvironmentVariable("USERNAME", qEnvironmentVariable("USER")).toUtf8();
    const QByteArray where = QDir(dataDir).absolutePath().toUtf8();
    const QByteArray hash = QCryptographicHash::hash(who + '\0' + where, QCryptographicHash::Sha256).toHex().left(16);
    return QStringLiteral("CorporalJackie-") + QString::fromLatin1(hash);
}

bool LinkInbox::handOff(const QString& name, const QStringList& links, int timeoutMs)
{
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(timeoutMs))
        return false;
#ifdef Q_OS_WIN
    // This copy was started by the person (a click), so Windows lets it hand
    // the right to come to the front to the copy that is running.
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    QByteArray message;
    QDataStream out(&message, QIODevice::WriteOnly);
    out << kMagic << quint32(std::min<qsizetype>(links.size(), kMaxLinks));
    for (qsizetype i = 0; i < links.size() && i < kMaxLinks; ++i)
        out << links.at(i).left(kMaxLinkBytes);
    socket.write(message);
    if (!socket.waitForBytesWritten(timeoutMs))
        return false;
    socket.disconnectFromServer();
    if (socket.state() != QLocalSocket::UnconnectedState)
        socket.waitForDisconnected(timeoutMs);
    return true;
}

bool LinkInbox::listen()
{
    m_server = new QLocalServer(this);
    // Only this user's programs may connect.
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(m_name)) {
        // A copy that crashed leaves its socket file behind on macOS and
        // Linux; nobody answered on it (handOff failed), so it is stale.
        QLocalServer::removeServer(m_name);
        if (!m_server->listen(m_name)) {
            qCWarning(lcApp).noquote() << "Links from other copies will not arrive:" << m_server->errorString();
            return false;
        }
    }
    connect(m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket* socket = m_server->nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QLocalSocket::readyRead, this, [this, socket] { readFrom(socket); });
            readFrom(socket);
        }
    });
    return true;
}

void LinkInbox::readFrom(QLocalSocket* socket)
{
    // A message is small; anything far bigger is not from our own copy.
    if (socket->bytesAvailable() > qint64(kMaxLinks) * kMaxLinkBytes * 2 + 64) {
        socket->abort();
        return;
    }
    QDataStream in(socket);
    in.startTransaction();
    quint32 magic = 0;
    quint32 count = 0;
    in >> magic >> count;
    if (in.status() == QDataStream::Ok && (magic != kMagic || count > quint32(kMaxLinks))) {
        in.abortTransaction();
        socket->abort();
        return;
    }
    QStringList links;
    for (quint32 i = 0; i < count; ++i) {
        QString link;
        in >> link;
        links << link.left(kMaxLinkBytes);
    }
    if (!in.commitTransaction())
        return;  // the rest has not arrived yet
    socket->disconnectFromServer();
    emit raiseRequested();
    for (const QString& link : std::as_const(links))
        deliver(link);
}

void LinkInbox::deliver(const QString& link)
{
    const QString text = link.trimmed();
    if (text.isEmpty())
        return;
    qCInfo(lcApp).noquote() << "Link from outside:" << logging::redactText(text.left(200));
    if (!m_prefs.privacyChosen()) {
        m_held << text;
        return;
    }
    emit linkArrived(text);
}

void LinkInbox::flushHeld()
{
    if (!m_prefs.privacyChosen())
        return;
    const QStringList held = std::exchange(m_held, {});
    for (const QString& link : held)
        emit linkArrived(link);
}

} // namespace cj
