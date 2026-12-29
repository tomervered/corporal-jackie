#pragma once
// Finds Cast devices (Chromecast, Google TV, TVs with Cast built in) on the
// local network with multicast DNS: asks for _googlecast._tcp.local and reads
// the answers' names, addresses and ports. Only while the person looks for a
// device (the Cast menu is open), never in the background; the questions
// and answers stay on the local network.
//
// The question goes out from a port of its own, so devices answer it
// directly ("legacy unicast", RFC 6762 6.7): that works next to the
// system's own mDNS service, which holds port 5353 on Windows and macOS,
// and on Android, where multicast packets are filtered.

#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

#include <optional>

class QUdpSocket;

namespace cj::cast {

struct Device
{
    QString id;        // the device's own id (TXT id=), stable
    QString name;      // "Living Room TV" (TXT fn=)
    QString model;     // "Chromecast", "Google TV Streamer" (TXT md=)
    QHostAddress address;
    quint16 port = 8009;
    bool operator==(const Device&) const = default;
};

// The devices one mDNS answer describes. `from` is who sent it: a device
// answering by itself, when the answer lacks its address record.
QList<Device> parseAnswer(const QByteArray& packet, const QHostAddress& from);
// The question: PTR _googlecast._tcp.local.
QByteArray question();

class CastDiscovery : public QObject
{
    Q_OBJECT

public:
    explicit CastDiscovery(QObject* parent = nullptr);
    ~CastDiscovery() override;

    // Asks now and every few seconds for the next 30 seconds.
    void search();
    void stop();
    bool searching() const { return m_timer.isActive(); }
    QList<Device> devices() const { return m_devices; }
    std::optional<Device> device(const QString& id) const;

    // Tests: ask this address instead of the multicast group.
    void setQueryAddress(const QHostAddress& address, quint16 port);

signals:
    void devicesChanged();
    void searchingChanged();

private:
    void ask();
    void read(QUdpSocket* socket);

    QUdpSocket* m_unicast = nullptr;    // the questions, and the answers to them
    QUdpSocket* m_multicast = nullptr;  // announcements, when port 5353 is free to share
    QTimer m_timer;
    int m_asked = 0;
    QList<Device> m_devices;
    QHostAddress m_queryAddress;
    quint16 m_queryPort = 5353;
};

} // namespace cj::cast
