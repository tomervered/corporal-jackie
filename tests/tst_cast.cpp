// Casting: the Cast v2 framing, finding devices over mDNS, the media server
// a device reads from, subtitles as WebVTT, and a whole cast against a fake
// device on this computer (plain TCP instead of TLS).

#include "CastChannel.h"
#include "CastDiscovery.h"
#include "CastProtocol.h"
#include "CastServer.h"
#include "CastTarget.h"
#include "WebVtt.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QUdpSocket>

#include <cstring>
#include <future>

using namespace cj;
using namespace cj::cast;

namespace {

class BufferReader : public ByteReader
{
public:
    explicit BufferReader(QByteArray data) : m_data(std::move(data)) {}
    qint64 size() const override { return m_data.size(); }
    bool seek(qint64 offset) override
    {
        if (offset < 0 || offset > m_data.size())
            return false;
        m_at = offset;
        return true;
    }
    qint64 read(char* data, qint64 maxBytes) override
    {
        const qint64 n = qMin(maxBytes, m_data.size() - m_at);
        std::memcpy(data, m_data.constData() + m_at, size_t(n));
        m_at += n;
        return n;
    }
    void cancel() override {}
    ByteReaderPtr clone() const override { return std::make_unique<BufferReader>(m_data); }

private:
    QByteArray m_data;
    qint64 m_at = 0;
};

QByteArray pattern(int size)
{
    QByteArray out(size, '\0');
    for (int i = 0; i < size; ++i)
        out[i] = char((i * 7 + i / 251) & 0xff);
    return out;
}

// DNS: a name as labels.
void putName(QByteArray& out, const QByteArray& name)
{
    for (const QByteArray& label : name.split('.')) {
        out.append(char(label.size()));
        out.append(label);
    }
    out.append('\0');
}

void putRecord(QByteArray& out, const QByteArray& name, quint16 type, const QByteArray& data)
{
    putName(out, name);
    out.append(char(type >> 8)).append(char(type & 0xff));
    out.append('\0').append(char(1));         // IN
    out.append(QByteArray("\0\0\0\x78", 4));  // TTL
    out.append(char(data.size() >> 8)).append(char(data.size() & 0xff));
    out.append(data);
}

QByteArray castAnswer(const QByteArray& instance, const QByteArray& host, quint16 port, const QByteArray& friendly,
                      const QByteArray& id, bool withPtr)
{
    QByteArray p(12, '\0');
    p[2] = char(0x84);  // an authoritative answer
    const int records = withPtr ? 4 : 3;
    p[7] = char(withPtr ? 1 : 0);
    p[11] = char(records - (withPtr ? 1 : 0));
    const QByteArray service = "_googlecast._tcp.local";
    if (withPtr) {
        QByteArray ptr;
        putName(ptr, instance + "." + service);
        putRecord(p, service, 12, ptr);
    }
    QByteArray srv("\0\0\0\0", 4);
    srv.append(char(port >> 8)).append(char(port & 0xff));
    putName(srv, host);
    putRecord(p, instance + "." + service, 33, srv);
    QByteArray txt;
    for (const QByteArray& f : {QByteArray("id=") + id, QByteArray("md=Chromecast"), QByteArray("fn=") + friendly}) {
        txt.append(char(f.size()));
        txt.append(f);
    }
    putRecord(p, instance + "." + service, 16, txt);
    putRecord(p, host, 1, QByteArray("\xc0\xa8\x01\x17", 4));  // 192.168.1.23
    return p;
}

// Plain HTTP over a socket, so a test sees exactly what the server says.
struct HttpAnswer
{
    int status = 0;
    QByteArray head;
    QByteArray body;
};

HttpAnswer httpGetHere(const QUrl& url, const QByteArray& extra, const QByteArray& method)
{
    QTcpSocket s;
    s.connectToHost(url.host(), quint16(url.port()));
    HttpAnswer a;
    if (!s.waitForConnected(3000))
        return a;
    s.write(method + " " + url.path(QUrl::FullyEncoded).toUtf8() + " HTTP/1.1\r\nHost: x\r\nConnection: close\r\n"
            + extra + "\r\n");
    QByteArray all;
    while (s.state() == QAbstractSocket::ConnectedState && s.waitForReadyRead(3000))
        all += s.readAll();
    all += s.readAll();
    const qsizetype end = all.indexOf("\r\n\r\n");
    if (end < 0)
        return a;
    a.head = all.left(end);
    a.body = all.mid(end + 4);
    a.status = a.head.mid(9, 3).toInt();
    return a;
}

// On a thread of its own: the server answers from this thread's event loop.
HttpAnswer httpGet(const QUrl& url, const QByteArray& extra = {}, const QByteArray& method = "GET")
{
    auto answer = std::async(std::launch::async, [=] { return httpGetHere(url, extra, method); });
    while (answer.wait_for(std::chrono::milliseconds(5)) != std::future_status::ready)
        QCoreApplication::processEvents();
    return answer.get();
}

// A Cast device, enough of one: it answers CONNECT and GET_STATUS, starts
// the media app on LAUNCH, and on LOAD reads the video from the link it was
// given (as a TV does) and reports it playing.
class FakeDevice : public QObject
{
    Q_OBJECT
public:
    FakeDevice()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            m_socket = m_server.nextPendingConnection();
            connect(m_socket, &QTcpSocket::readyRead, this, &FakeDevice::onBytes);
        });
        m_server.listen(QHostAddress::LocalHost);
    }
    quint16 port() const { return m_server.serverPort(); }

    bool appRunning = false;
    QJsonObject lastLoad;
    QStringList types;
    QByteArray fetched;
    int fetchStatus = 0;
    double volumeLevel = -1;
    double position = 0;
    QString playerState = "PLAYING";

    void sendStatus()
    {
        QJsonObject status{{"mediaSessionId", 7}, {"playerState", playerState}, {"currentTime", position},
                           {"playbackRate", 1}, {"media", QJsonObject{{"duration", 10.0}}}};
        send("web-1", kSender, kMediaNs, {{"type", "MEDIA_STATUS"}, {"requestId", 0},
                                          {"status", QJsonArray{status}}});
    }

signals:
    void got(const QString& type);

private:
    void send(const QString& source, const QString& destination, const QString& ns, const QJsonObject& payload)
    {
        m_socket->write(encode(source, destination, ns, payload));
    }
    void receiverStatus(int requestId)
    {
        QJsonArray apps;
        if (appRunning)
            apps << QJsonObject{{"appId", kDefaultReceiverApp}, {"transportId", "web-1"}, {"sessionId", "s-1"}};
        send(kReceiver, kSender, kReceiverNs,
             {{"type", "RECEIVER_STATUS"}, {"requestId", requestId},
              {"status", QJsonObject{{"applications", apps}, {"volume", QJsonObject{{"level", 0.4}, {"muted", false}}}}}});
    }
    void onBytes()
    {
        m_buffer += m_socket->readAll();
        bool broken = false;
        while (auto m = takeMessage(m_buffer, &broken)) {
            const QJsonObject o = m->json();
            const QString type = o.value("type").toString();
            types << type;
            const int id = o.value("requestId").toInt();
            if (type == "GET_STATUS" && m->ns == kReceiverNs)
                receiverStatus(id);
            else if (type == "LAUNCH") {
                appRunning = true;
                receiverStatus(id);
            } else if (type == "SET_VOLUME") {
                const QJsonObject v = o.value("volume").toObject();
                if (v.contains("level"))
                    volumeLevel = v.value("level").toDouble();
            } else if (type == "LOAD") {
                lastLoad = o;
                position = o.value("currentTime").toDouble();
                fetch(QUrl(o.value("media").toObject().value("contentId").toString()));
            } else if (type == "PAUSE") {
                playerState = "PAUSED";
                sendStatus();
            } else if (type == "PLAY") {
                playerState = "PLAYING";
                sendStatus();
            } else if (type == "SEEK") {
                position = o.value("currentTime").toDouble();
                sendStatus();
            }
            emit got(type);
        }
    }
    void fetch(const QUrl& url)
    {
        QNetworkRequest request(url);
        request.setRawHeader("Range", "bytes=100-");
        QNetworkReply* reply = m_net.get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            fetchStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            fetched = reply->readAll();
            sendStatus();
        });
    }

    QTcpServer m_server;
    QTcpSocket* m_socket = nullptr;
    QByteArray m_buffer;
    QNetworkAccessManager m_net;
};

} // namespace

class TestCast : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        CastChannel::setPlainForTests(true);
        qputenv("QT_NO_PROXY", "1");
    }

    // A message goes out and comes back the same; a broken length stops the read.
    void framing()
    {
        QByteArray wire = encode(kSender, kReceiver, kMediaNs, {{"type", "PLAY"}, {"mediaSessionId", 3}});
        wire += encode(kReceiver, kSender, kHeartbeatNs, {{"type", "PONG"}});
        QByteArray partial = wire.left(5);
        bool broken = false;
        QVERIFY(!takeMessage(partial, &broken));
        QVERIFY(!broken);
        auto a = takeMessage(wire, &broken);
        QVERIFY(a);
        QCOMPARE(a->source, kSender);
        QCOMPARE(a->destination, kReceiver);
        QCOMPARE(a->ns, kMediaNs);
        QCOMPARE(a->json().value("mediaSessionId").toInt(), 3);
        auto b = takeMessage(wire, &broken);
        QVERIFY(b);
        QCOMPARE(b->json().value("type").toString(), QStringLiteral("PONG"));
        QVERIFY(wire.isEmpty());

        QByteArray huge("\x7f\xff\xff\xff", 4);
        QVERIFY(!takeMessage(huge, &broken));
        QVERIFY(broken);
    }

    // A device's answer, with and without its PTR record; questions are ignored.
    void discoveryAnswers()
    {
        const QHostAddress from("192.168.1.23");
        const auto withPtr = parseAnswer(castAnswer("Chromecast-abc", "abc.local", 8009, "Living Room TV", "abc123", true), from);
        QCOMPARE(withPtr.size(), 1);
        QCOMPARE(withPtr.first().name, QStringLiteral("Living Room TV"));
        QCOMPARE(withPtr.first().id, QStringLiteral("abc123"));
        QCOMPARE(withPtr.first().model, QStringLiteral("Chromecast"));
        QCOMPARE(withPtr.first().port, quint16(8009));
        QCOMPARE(withPtr.first().address, from);
        const auto noPtr = parseAnswer(castAnswer("Group-x", "x.local", 32123, "Kitchen", "x1", false), QHostAddress("10.0.0.9"));
        QCOMPARE(noPtr.size(), 1);
        QCOMPARE(noPtr.first().port, quint16(32123));
        QVERIFY(parseAnswer(question(), from).isEmpty());
        // Cut short anywhere: no crash, nothing half-read.
        const QByteArray full = castAnswer("Chromecast-abc", "abc.local", 8009, "TV", "abc", true);
        for (int n = 0; n < full.size(); ++n)
            parseAnswer(full.left(n), from);
    }

    // The search asks, and a device's answer to that question lists it.
    void discoverySearch()
    {
        QUdpSocket responder;
        QVERIFY(responder.bind(QHostAddress::LocalHost, 0));
        CastDiscovery discovery;
        discovery.setQueryAddress(QHostAddress::LocalHost, responder.localPort());
        QSignalSpy found(&discovery, &CastDiscovery::devicesChanged);
        connect(&responder, &QUdpSocket::readyRead, &responder, [&] {
            while (responder.hasPendingDatagrams()) {
                QHostAddress sender;
                quint16 port = 0;
                QByteArray q(int(responder.pendingDatagramSize()), '\0');
                responder.readDatagram(q.data(), q.size(), &sender, &port);
                if (q.contains("_googlecast"))
                    responder.writeDatagram(castAnswer("Chromecast-1", "one.local", 8009, "Bedroom", "dev-1", true), sender, port);
            }
        });
        discovery.search();
        QVERIFY(discovery.searching());
        QTRY_VERIFY_WITH_TIMEOUT(!found.isEmpty(), 3000);
        QCOMPARE(discovery.devices().size(), 1);
        QCOMPARE(discovery.devices().first().name, QStringLiteral("Bedroom"));
        QVERIFY(discovery.device("dev-1"));
        discovery.stop();
        QVERIFY(!discovery.searching());
    }

    // Ranges, HEAD, a wrong token and a different computer.
    void serverServesOnlyTheDevice()
    {
        const QByteArray data = pattern(100000);
        CastServer server;
        QVERIFY(server.start(QHostAddress::LocalHost));
        const QUrl url = server.publish("movie.mkv", "video/x-matroska",
                                        [data] { return std::make_unique<BufferReader>(data); });
        QCOMPARE(url.host(), QStringLiteral("127.0.0.1"));

        HttpAnswer whole = httpGet(url);
        QCOMPARE(whole.status, 200);
        QCOMPARE(whole.body, data);
        QVERIFY(whole.head.contains("Content-Type: video/x-matroska"));
        QVERIFY(whole.head.contains("Accept-Ranges: bytes"));

        HttpAnswer part = httpGet(url, "Range: bytes=1000-1999\r\n");
        QCOMPARE(part.status, 206);
        QCOMPARE(part.body, data.mid(1000, 1000));
        QVERIFY(part.head.contains("Content-Range: bytes 1000-1999/100000"));

        HttpAnswer tail = httpGet(url, "Range: bytes=-500\r\n");
        QCOMPARE(tail.status, 206);
        QCOMPARE(tail.body, data.right(500));

        QCOMPARE(httpGet(url, "Range: bytes=200000-\r\n").status, 416);
        HttpAnswer head = httpGet(url, {}, "HEAD");
        QCOMPARE(head.status, 200);
        QVERIFY(head.body.isEmpty());

        QUrl wrong = url;
        wrong.setPath(QStringLiteral("/00000000000000000000000000000000/movie.mkv"));
        QCOMPARE(httpGet(wrong).status, 404);

        // A new item: the old link stops working.
        server.clear();
        QCOMPARE(httpGet(url).status, 404);

        // Only the device's own address is served.
        CastServer other;
        QVERIFY(other.start(QHostAddress("127.0.0.2")));
        const QUrl otherUrl = other.publish("a.mkv", "video/x-matroska",
                                            [data] { return std::make_unique<BufferReader>(data); });
        QVERIFY(httpGet(otherUrl).status != 200);
    }

    void contentTypes()
    {
        QCOMPARE(CastServer::contentTypeFor("a.mp4"), QByteArray("video/mp4"));
        QCOMPARE(CastServer::contentTypeFor("a.MKV"), QByteArray("video/x-matroska"));
        QCOMPARE(CastServer::contentTypeFor("a.webm"), QByteArray("video/webm"));
        QCOMPARE(CastServer::contentTypeFor("index.m3u8"), QByteArray("application/x-mpegURL"));
    }

    void subtitlesAsWebVtt()
    {
        const QByteArray srt = "1\r\n00:00:01,500 --> 00:00:03,000\r\nHello <i>there</i>\r\n\r\n"
                               "2\r\n00:01:02,000 --> 00:01:04,250\r\nSecond line\r\n";
        const QByteArray vtt = toWebVtt(srt);
        QVERIFY(vtt.startsWith("WEBVTT"));
        QVERIFY(vtt.contains("00:00:01.500 --> 00:00:03.000"));
        QVERIFY(vtt.contains("00:01:02.000 --> 00:01:04.250"));
        QVERIFY(vtt.contains("Hello <i>there</i>"));

        const QByteArray ass = "[Script Info]\nTitle: x\n\n[Events]\n"
                               "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n"
                               "Dialogue: 0,0:00:05.10,0:00:07.00,Default,,0,0,0,,{\\an8}Top\\Nline, with comma\n";
        const QByteArray fromAss = toWebVtt(ass);
        QVERIFY(fromAss.contains("00:00:05.100 --> 00:00:07.000"));
        QVERIFY(fromAss.contains("Top\nline, with comma"));
        QVERIFY(!fromAss.contains("{\\an8}"));

        // Hebrew in Windows-1255 is not UTF-8; it must still come out as UTF-8 text.
        const QByteArray latin = "1\n00:00:01,000 --> 00:00:02,000\ncaf\xe9\n";
        QVERIFY(QString::fromUtf8(toWebVtt(latin)).contains(QStringLiteral("caf\u00e9")));
    }

    // The whole way: connect, start the media app, LOAD a file served from
    // here, the TV reads it, and pause/seek/volume go to the TV.
    void castsToADevice()
    {
        const QByteArray data = pattern(300000);
        FakeDevice device;
        CastTarget target(
            [data](const PlayableSource&) {
                CastMedia m;
                m.name = "video.mkv";
                m.open = [data] { return std::make_unique<BufferReader>(data); };
                return m;
            },
            [](const QUrl&) { return ByteReaderPtr(); });
        QSignalSpy states(&target, &PlaybackTarget::stateChanged);
        QSignalSpy durations(&target, &PlaybackTarget::durationChanged);
        QSignalSpy ready(&target, &CastTarget::deviceReady);

        Device d;
        d.id = "fake";
        d.name = "Test TV";
        d.address = QHostAddress::LocalHost;
        d.port = device.port();
        target.connectTo(d);
        PlayableSource source = PlayableSource::fromUrl(QUrl("file:///nowhere/video.mkv"), "Video");
        target.load(source, 4);

        QTRY_VERIFY_WITH_TIMEOUT(!device.lastLoad.isEmpty(), 5000);
        QCOMPARE(ready.size(), 1);
        QVERIFY(device.types.contains("CONNECT"));
        QVERIFY(device.types.contains("LAUNCH"));
        const QJsonObject media = device.lastLoad.value("media").toObject();
        QCOMPARE(media.value("contentType").toString(), QStringLiteral("video/x-matroska"));
        QCOMPARE(device.lastLoad.value("currentTime").toDouble(), 4.0);
        QCOMPARE(device.lastLoad.value("sessionId").toString(), QStringLiteral("s-1"));

        QTRY_COMPARE_WITH_TIMEOUT(device.fetchStatus, 206, 5000);
        QCOMPARE(device.fetched, data.mid(100));
        QTRY_VERIFY_WITH_TIMEOUT(!states.isEmpty() && states.last().first().value<PlaybackState>() == PlaybackState::Playing, 3000);
        QTRY_VERIFY(!durations.isEmpty());
        QCOMPARE(durations.last().first().toDouble(), 10.0);

        target.pause();
        QTRY_VERIFY_WITH_TIMEOUT(states.last().first().value<PlaybackState>() == PlaybackState::Paused, 3000);
        target.seek(6);
        QTRY_COMPARE_WITH_TIMEOUT(device.position, 6.0, 3000);
        target.setVolume(250);  // the TV's own volume: never past full
        QTRY_COMPARE_WITH_TIMEOUT(device.volumeLevel, 1.0, 3000);
        target.setVolume(30);
        QTRY_COMPARE_WITH_TIMEOUT(device.volumeLevel, 0.3, 3000);

        target.disconnectDevice(true);
        QTRY_VERIFY_WITH_TIMEOUT(device.types.contains("STOP"), 3000);
    }

    // A plain web link goes to the TV as it is: nothing is served from here.
    void directLinkGoesAsIs()
    {
        FakeDevice device;
        CastTarget target(
            [](const PlayableSource&) {
                CastMedia m;
                m.direct = QUrl("http://127.0.0.1:1/x.mkv");
                return m;
            },
            [](const QUrl&) { return ByteReaderPtr(); });
        Device d;
        d.id = "fake";
        d.name = "Test TV";
        d.address = QHostAddress::LocalHost;
        d.port = device.port();
        target.connectTo(d);
        target.load(PlayableSource::fromUrl(QUrl("http://example.invalid/x.mkv"), "X"), 0);
        QTRY_VERIFY_WITH_TIMEOUT(!device.lastLoad.isEmpty(), 5000);
        QCOMPARE(device.lastLoad.value("media").toObject().value("contentId").toString(),
                 QStringLiteral("http://127.0.0.1:1/x.mkv"));
    }

    // A source that cannot be cast says why, and nothing is sent.
    void sourceThatCannotBeCast()
    {
        FakeDevice device;
        CastTarget target(
            [](const PlayableSource&) {
                CastMedia m;
                m.error = "Not this one";
                return m;
            },
            [](const QUrl&) { return ByteReaderPtr(); });
        QSignalSpy errors(&target, &PlaybackTarget::errorOccurred);
        Device d;
        d.id = "fake";
        d.address = QHostAddress::LocalHost;
        d.port = device.port();
        target.connectTo(d);
        target.load(PlayableSource::fromUrl(QUrl("file:///x.mkv"), "X"), 0);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(), 5000);
        QCOMPARE(errors.first().at(1).toString(), QStringLiteral("Not this one"));
        QVERIFY(device.lastLoad.isEmpty());
    }
};

QTEST_MAIN(TestCast)
#include "tst_cast.moc"
