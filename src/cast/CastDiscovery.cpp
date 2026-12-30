#include "CastDiscovery.h"

#include "Logging.h"

#include <QHash>
#include <QNetworkInterface>
#include <QUdpSocket>
#include <QVariant>

namespace cj::cast {

namespace {

const QHostAddress kGroup(QStringLiteral("224.0.0.251"));
const QByteArray kService = "_googlecast._tcp.local";
constexpr int kAskEveryMs = 3000;
constexpr int kAskTimes = 10;

void putName(QByteArray& out, const QByteArray& name)
{
    for (const QByteArray& label : name.split('.')) {
        out.append(char(label.size()));
        out += label;
    }
    out.append('\0');
}

quint16 be16(const uchar* p) { return quint16(p[0] << 8 | p[1]); }

// A name at `at`, following compression pointers (at most 32, so a loop of
// pointers ends). Moves `at` past the name as written there.
bool readName(const QByteArray& packet, int& at, QByteArray* name)
{
    name->clear();
    const auto* p = reinterpret_cast<const uchar*>(packet.constData());
    const int size = int(packet.size());
    int pos = at;
    bool jumped = false;
    for (int hops = 0; hops < 32; ++hops) {
        if (pos >= size)
            return false;
        const uchar len = p[pos];
        if (len == 0) {
            if (!jumped)
                at = pos + 1;
            return true;
        }
        if ((len & 0xc0) == 0xc0) {
            if (pos + 1 >= size)
                return false;
            if (!jumped)
                at = pos + 2;
            jumped = true;
            pos = ((len & 0x3f) << 8) | p[pos + 1];
            continue;
        }
        if (pos + 1 + len > size || name->size() > 255)
            return false;
        if (!name->isEmpty())
            name->append('.');
        name->append(packet.constData() + pos + 1, len);
        pos += 1 + len;
    }
    return false;
}

} // namespace

QByteArray question()
{
    QByteArray q(12, '\0');
    q[5] = 1;  // one question
    putName(q, kService);
    q.append('\0').append(char(12));  // PTR
    q.append('\0').append(char(1));   // IN
    return q;
}

QList<Device> parseAnswer(const QByteArray& packet, const QHostAddress& from)
{
    QList<Device> out;
    if (packet.size() < 12)
        return out;
    const auto* p = reinterpret_cast<const uchar*>(packet.constData());
    if (!(p[2] & 0x80))
        return out;  // a question, not an answer
    const int questions = be16(p + 4);
    const int records = be16(p + 6) + be16(p + 8) + be16(p + 10);
    int at = 12;
    QByteArray name;
    for (int i = 0; i < questions; ++i) {
        if (!readName(packet, at, &name) || at + 4 > packet.size())
            return out;
        at += 4;
    }
    QList<QByteArray> instances;
    QHash<QByteArray, QPair<QByteArray, quint16>> srv;  // instance -> host, port
    QHash<QByteArray, QHash<QByteArray, QByteArray>> txt;
    QHash<QByteArray, QHostAddress> addresses;
    for (int i = 0; i < records && i < 200; ++i) {
        if (!readName(packet, at, &name) || at + 10 > packet.size())
            break;
        const quint16 type = be16(p + at);
        const int len = be16(p + at + 8);
        at += 10;
        if (at + len > packet.size())
            break;
        const int data = at;
        at += len;
        const QByteArray key = name.toLower();
        if (type == 12 && key == kService) {
            int d = data;
            QByteArray instance;
            if (readName(packet, d, &instance))
                instances << instance.toLower();
        } else if (type == 33 && len >= 7) {
            int d = data + 6;
            QByteArray host;
            if (readName(packet, d, &host))
                srv.insert(key, {host.toLower(), be16(p + data + 4)});
        } else if (type == 16) {
            QHash<QByteArray, QByteArray> fields;
            for (int d = data; d < data + len;) {
                const int n = p[d];
                if (d + 1 + n > data + len)
                    break;
                const QByteArray s(packet.constData() + d + 1, n);
                const qsizetype eq = s.indexOf('=');
                if (eq > 0)
                    fields.insert(s.left(eq).toLower(), s.mid(eq + 1));
                d += 1 + n;
            }
            txt.insert(key, fields);
        } else if (type == 1 && len == 4) {
            addresses.insert(key, QHostAddress(quint32(p[data]) << 24 | quint32(p[data + 1]) << 16
                                               | quint32(p[data + 2]) << 8 | p[data + 3]));
        }
    }
    // An answer may hold only the SRV and TXT records, without the PTR.
    for (auto it = srv.cbegin(); it != srv.cend(); ++it)
        if (it.key().endsWith("." + kService) && !instances.contains(it.key()))
            instances << it.key();
    for (const QByteArray& instance : std::as_const(instances)) {
        const auto fields = txt.value(instance);
        Device d;
        d.id = QString::fromUtf8(fields.value("id"));
        d.name = QString::fromUtf8(fields.value("fn"));
        d.model = QString::fromUtf8(fields.value("md"));
        if (d.name.isEmpty())
            d.name = QString::fromUtf8(instance.left(instance.indexOf('.')));
        if (d.id.isEmpty())
            d.id = QString::fromUtf8(instance);
        const auto s = srv.value(instance);
        if (s.second)
            d.port = s.second;
        d.address = addresses.value(s.first, from);
        if (d.address.isNull() || d.address.protocol() != QAbstractSocket::IPv4Protocol)
            continue;
        out << d;
    }
    return out;
}

CastDiscovery::CastDiscovery(QObject* parent)
    : QObject(parent)
    , m_queryAddress(kGroup)
{
    m_timer.setInterval(kAskEveryMs);
    connect(&m_timer, &QTimer::timeout, this, &CastDiscovery::ask);
}

CastDiscovery::~CastDiscovery() = default;

void CastDiscovery::setQueryAddress(const QHostAddress& address, quint16 port)
{
    m_queryAddress = address;
    m_queryPort = port;
}

std::optional<Device> CastDiscovery::device(const QString& id) const
{
    for (const Device& d : m_devices)
        if (d.id == id)
            return d;
    return std::nullopt;
}

void CastDiscovery::search()
{
    if (!m_unicast) {
        m_unicast = new QUdpSocket(this);
        m_unicast->bind(QHostAddress::AnyIPv4, 0);
        m_unicast->setSocketOption(QAbstractSocket::MulticastTtlOption, QVariant(255));
        connect(m_unicast, &QUdpSocket::readyRead, this, [this] { read(m_unicast); });
    }
    if (!m_multicast && m_queryAddress == kGroup) {
        m_multicast = new QUdpSocket(this);
        if (m_multicast->bind(QHostAddress::AnyIPv4, 5353, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)
            && m_multicast->joinMulticastGroup(kGroup)) {
            connect(m_multicast, &QUdpSocket::readyRead, this, [this] { read(m_multicast); });
        } else {
            delete m_multicast;  // the system's service has it: the direct answers do
            m_multicast = nullptr;
        }
    }
    m_asked = 0;
    const bool was = m_timer.isActive();
    m_timer.start();
    ask();
    if (!was)
        emit searchingChanged();
}

void CastDiscovery::stop()
{
    m_timer.stop();
    delete m_unicast;
    m_unicast = nullptr;
    delete m_multicast;
    m_multicast = nullptr;
    emit searchingChanged();
}

void CastDiscovery::ask()
{
    if (++m_asked > kAskTimes) {
        m_timer.stop();
        emit searchingChanged();
        return;
    }
    const QByteArray q = question();
    if (m_queryAddress != kGroup) {
        m_unicast->writeDatagram(q, m_queryAddress, m_queryPort);
        return;
    }
    // On every network the computer is on (Wi-Fi and Ethernet both, say).
    bool sent = false;
    for (const QNetworkInterface& i : QNetworkInterface::allInterfaces()) {
        const auto flags = i.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::CanMulticast)
            || (flags & QNetworkInterface::IsLoopBack))
            continue;
        m_unicast->setMulticastInterface(i);
        sent |= m_unicast->writeDatagram(q, kGroup, 5353) > 0;
    }
    if (!sent)
        m_unicast->writeDatagram(q, kGroup, 5353);
}

void CastDiscovery::read(QUdpSocket* socket)
{
    bool changed = false;
    while (socket->hasPendingDatagrams()) {
        QHostAddress from;
        QByteArray packet(int(std::min<qint64>(socket->pendingDatagramSize(), 9000)), '\0');
        if (socket->readDatagram(packet.data(), packet.size(), &from) < 0)
            continue;
        for (const Device& d : parseAnswer(packet, QHostAddress(from.toIPv4Address()))) {
            const auto it = std::find_if(m_devices.begin(), m_devices.end(), [&](const Device& x) { return x.id == d.id; });
            if (it == m_devices.end()) {
                qCInfo(lcTargets).noquote() << "Cast device found:" << d.model;
                m_devices << d;
                changed = true;
            } else if (!(*it == d)) {
                *it = d;
                changed = true;
            }
        }
    }
    if (changed) {
        std::sort(m_devices.begin(), m_devices.end(),
                  [](const Device& a, const Device& b) { return a.name.localeAwareCompare(b.name) < 0; });
        emit devicesChanged();
    }
}

} // namespace cj::cast
