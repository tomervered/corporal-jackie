// Archives and Usenet (src/packed): RAR 4 and 5 split over volumes, ZIP
// (stored and deflated), TAR; yEnc and NZB; a Usenet post played through a
// fake news server (one server missing an article another has); web
// volumes through ScopedHttp; add-on streams that carry plans; and a video
// in a RAR played in mpv with a seek.

#include "ArchiveWriters.h"
#include "Archives.h"
#include "FakeHttpServer.h"
#include "MpvPlayer.h"
#include "PackedTransport.h"
#include "PlaybackSession.h"
#include "ScopedHttp.h"
#include "StremioProtocol.h"
#include "Usenet.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <clocale>
#include <future>

using namespace cj;
using namespace cj::packed;
using namespace cj::test;

namespace {

class MemoryReader : public ByteReader
{
public:
    explicit MemoryReader(QByteArray d, std::atomic<int>* opens = nullptr) : m_data(std::move(d))
    {
        if (opens)
            ++*opens;
    }
    qint64 size() const override { return m_data.size(); }
    bool seek(qint64 o) override { return o >= 0 && o <= m_data.size() ? (m_pos = o, true) : false; }
    qint64 read(char* d, qint64 n) override
    {
        if (m_cancelled)
            return -1;
        n = std::min(n, m_data.size() - m_pos);
        std::memcpy(d, m_data.constData() + m_pos, size_t(n));
        m_pos += n;
        return n;
    }
    void cancel() override { m_cancelled = true; }

private:
    QByteArray m_data;
    qint64 m_pos = 0;
    std::atomic<bool> m_cancelled{false};
};

QList<Volume> volumesOf(const QList<QByteArray>& data, const QString& stem, const QString& pattern,
                        std::atomic<int>* opens = nullptr)
{
    QList<Volume> out;
    for (int i = 0; i < data.size(); ++i) {
        const QByteArray d = data[i];
        const QString name = pattern.contains(QLatin1String("%2")) ? pattern.arg(stem).arg(i + 1) : pattern.arg(stem);
        out << Volume{name, d.size(), [d, opens] { return std::make_unique<MemoryReader>(d, opens); }};
    }
    return out;
}

QByteArray noise(qint64 n, quint32 seed)
{
    QByteArray b(n, Qt::Uninitialized);
    QRandomGenerator g(seed);
    g.fillRange(reinterpret_cast<quint32*>(b.data()), n / 4);
    for (qint64 i = (n / 4) * 4; i < n; ++i)
        b[i] = char(g.generate());
    return b;
}

QByteArray readAll(ByteReader& r)
{
    QByteArray out;
    QByteArray chunk(100000, Qt::Uninitialized);  // not a divisor of the volume size
    for (;;) {
        const qint64 n = r.read(chunk.data(), chunk.size());
        if (n <= 0)
            break;
        out.append(chunk.constData(), n);
    }
    return out;
}

void checkRandomReads(ByteReader& r, const QByteArray& want)
{
    QRandomGenerator g(7);
    for (int i = 0; i < 40; ++i) {
        const qint64 at = g.bounded(qint64(want.size()));
        const qint64 len = std::min<qint64>(g.bounded(300000) + 1, want.size() - at);
        QByteArray got(len, '\0');
        QCOMPARE(r.readAt(at, got.data(), len), len);
        QVERIFY2(got == want.mid(at, len), qPrintable(QStringLiteral("at %1").arg(at)));
    }
}

// A news server: articles by message id, the login "u"/"p", dot-stuffing.
class FakeNntpServer : public QObject
{
public:
    QHash<QString, QByteArray> articles;
    std::atomic<int> bodies{0};

    FakeNntpServer()
    {
        m_thread.start();
        moveToThread(&m_thread);
        QMetaObject::invokeMethod(this, [this] {
            m_server = new QTcpServer(this);
            m_server->listen(QHostAddress::LocalHost, 0);
            m_port = m_server->serverPort();
            connect(m_server, &QTcpServer::newConnection, this, [this] {
                while (QTcpSocket* s = m_server->nextPendingConnection())
                    serve(s);
            });
        }, Qt::BlockingQueuedConnection);
    }
    ~FakeNntpServer() override
    {
        QMetaObject::invokeMethod(this, [this] { delete m_server; m_server = nullptr; }, Qt::BlockingQueuedConnection);
        m_thread.quit();
        m_thread.wait();
    }
    QString url(int connections = 3) const
    {
        return QStringLiteral("nntp://u:p@127.0.0.1:%1/%2").arg(m_port).arg(connections);
    }

private:
    void serve(QTcpSocket* s)
    {
        s->write("200 fake news ready\r\n");
        auto* buffer = new QByteArray;
        connect(s, &QTcpSocket::disconnected, s, [s, buffer] { delete buffer; s->deleteLater(); });
        connect(s, &QTcpSocket::readyRead, s, [this, s, buffer] {
            buffer->append(s->readAll());
            qsizetype nl;
            while ((nl = buffer->indexOf("\r\n")) >= 0) {
                const QByteArray line = buffer->left(nl);
                buffer->remove(0, nl + 2);
                if (line == "AUTHINFO USER u")
                    s->write("381 password\r\n");
                else if (line == "AUTHINFO PASS p")
                    s->write("281 ok\r\n");
                else if (line.startsWith("AUTHINFO"))
                    s->write("481 no\r\n");
                else if (line.startsWith("BODY <")) {
                    const QString id = QString::fromLatin1(line.mid(6, line.size() - 7));
                    if (!articles.contains(id)) {
                        s->write("430 no such article\r\n");
                        continue;
                    }
                    ++bodies;
                    QByteArray out = "222 0 <" + id.toLatin1() + ">\r\n";
                    for (const QByteArray& l : articles.value(id).split('\n')) {
                        if (l.isEmpty())
                            continue;
                        out += (l.startsWith('.') ? "." : "") + l + "\n";
                    }
                    out += ".\r\n";
                    s->write(out);
                } else if (line == "QUIT") {
                    s->write("205 bye\r\n");
                    s->disconnectFromHost();
                } else {
                    s->write("500 what\r\n");
                }
            }
        });
    }

    QThread m_thread;
    QTcpServer* m_server = nullptr;
    quint16 m_port = 0;
};

// Posts a file to the fake servers as `parts` articles; returns its NZB entry.
QByteArray postFile(const QString& name, const QByteArray& data, int parts, QList<FakeNntpServer*> servers,
                    int missingOnFirst = -1)
{
    const qint64 per = (data.size() + parts - 1) / parts;
    QByteArray xml = "<file poster=\"t\" date=\"0\" subject=\"[1/1] - &quot;" + name.toUtf8() + "&quot; yEnc (1/"
                   + QByteArray::number(parts) + ")\"><groups><group>alt.test</group></groups><segments>";
    for (int i = 0; i < parts; ++i) {
        const QString id = QStringLiteral("%1.%2@test").arg(name).arg(i);
        const QByteArray a = yencArticle(name, data, i * per, std::min(per, data.size() - i * per), i + 1, parts);
        for (int s = 0; s < servers.size(); ++s)
            if (!(s == 0 && i == missingOnFirst))
                servers[s]->articles.insert(id, a);
        xml += "<segment bytes=\"" + QByteArray::number(a.size()) + "\" number=\"" + QByteArray::number(i + 1) + "\">"
             + id.toUtf8() + "</segment>";
    }
    return xml + "</segments></file>";
}

QByteArray nzbOf(const QByteArray& files)
{
    return "<?xml version=\"1.0\"?>\n<nzb xmlns=\"http://www.newzbin.com/DTD/2003/nzb\">" + files + "</nzb>";
}

} // namespace

class TestPacked : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { std::setlocale(LC_NUMERIC, "C"); }

    void rar5AcrossVolumes()
    {
        const QByteArray video = noise(3 * 1024 * 1024 + 4321, 1);
        const auto vols = rar5({{QStringLiteral("release.nfo"), "about"}, {QStringLiteral("Movie.2026.mkv"), video}}, 5);
        if (qEnvironmentVariableIsSet("CJ_KEEP_ARCHIVES"))
            for (int i = 0; i < vols.size(); ++i) {
                QFile f(QStringLiteral("%1/r5.part%2.rar").arg(qEnvironmentVariable("CJ_KEEP_ARCHIVES")).arg(i + 1));
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write(vols[i]);
            }
        const QList<Volume> volumes = orderVolumes(volumesOf(vols, QStringLiteral("r5"), QStringLiteral("%1.part%2.rar")));
        const ArchiveIndex index = indexArchive(volumes);
        QVERIFY2(index.error.isEmpty(), qPrintable(index.error));
        QCOMPARE(index.entries.size(), 2);
        const int pick = pickEntry(index, -1, {});
        QCOMPARE(index.entries[pick].name, QStringLiteral("Movie.2026.mkv"));
        QCOMPARE(index.entries[pick].spans.size(), 5);
        QString why;
        auto r = openEntry(volumes, index.entries[pick], &why);
        QVERIFY(r);
        QCOMPARE(r->size(), video.size());
        QVERIFY(readAll(*r) == video);
        checkRandomReads(*r, video);
    }

    void rar4AcrossVolumes()
    {
        const QByteArray video = noise(2 * 1024 * 1024 + 77, 2);
        const auto vols = rar4({{QStringLiteral("sample.txt"), "x"}, {QStringLiteral("Show.S01E01.mp4"), video}}, 4);
        if (qEnvironmentVariableIsSet("CJ_KEEP_ARCHIVES")) {
            const QStringList names{QStringLiteral("r4.rar"), QStringLiteral("r4.r00"), QStringLiteral("r4.r01"), QStringLiteral("r4.r02")};
            for (int i = 0; i < vols.size(); ++i) {
                QFile f(qEnvironmentVariable("CJ_KEEP_ARCHIVES") + QLatin1Char('/') + names[i]);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write(vols[i]);
            }
        }
        // Old naming, given out of order: x.r01, x.rar, x.r00, x.r02.
        QList<Volume> volumes;
        const QStringList names{QStringLiteral("x.rar"), QStringLiteral("x.r00"), QStringLiteral("x.r01"), QStringLiteral("x.r02")};
        for (int i : {0, 2, 1, 3})
            volumes << Volume{names[i], vols[i].size(), [d = vols[i]] { return std::make_unique<MemoryReader>(d); }};
        volumes = orderVolumes(volumes);
        QCOMPARE(volumes.first().name, QStringLiteral("x.rar"));
        QCOMPARE(volumes.last().name, QStringLiteral("x.r02"));
        const ArchiveIndex index = indexArchive(volumes);
        QVERIFY2(index.error.isEmpty(), qPrintable(index.error));
        const int pick = pickEntry(index, -1, QStringLiteral("/\\.mp4$/i"));
        QCOMPARE(index.entries[pick].name, QStringLiteral("Show.S01E01.mp4"));
        QString why;
        auto r = openEntry(volumes, index.entries[pick], &why);
        QVERIFY(r);
        QVERIFY(readAll(*r) == video);
        checkRandomReads(*r, video);
    }

    void rar4LargeHeaders()
    {
        const QByteArray video = noise(300000, 3);
        const auto vols = rar4({{QStringLiteral("a.mkv"), video}}, 1, true);
        const ArchiveIndex index = indexArchive(volumesOf(vols, QStringLiteral("big"), QStringLiteral("%1.rar")));
        QVERIFY2(index.error.isEmpty(), qPrintable(index.error));
        QCOMPARE(index.entries.first().size, video.size());
    }

    void volumeOrder()
    {
        QList<Volume> v;
        for (const char* n : {"a.part10.rar", "a.part2.rar", "a.part1.rar", "other.part1.rar", "a.part03.rar"})
            v << Volume{QString::fromLatin1(n), 1, {}};
        std::rotate(v.begin(), v.begin() + 2, v.begin() + 3);  // a.part1.rar first
        QStringList names;
        for (const Volume& x : orderVolumes(v))
            names << x.name;
        QCOMPARE(names, (QStringList{"a.part1.rar", "a.part2.rar", "a.part03.rar", "a.part10.rar"}));
        QList<Volume> z;
        for (const char* n : {"b.zip", "b.z02", "b.z01"})
            z << Volume{QString::fromLatin1(n), 1, {}};
        names.clear();
        for (const Volume& x : orderVolumes(z))
            names << x.name;
        QCOMPARE(names, (QStringList{"b.z01", "b.z02", "b.zip"}));
    }

    void refusesWhatCannotStream()
    {
        const QByteArray video = noise(100000, 4);
        {
            const auto vols = rar5({{QStringLiteral("c.mkv"), video, true}}, 1);
            const auto volumes = volumesOf(vols, QStringLiteral("c"), QStringLiteral("%1.rar"));
            const ArchiveIndex index = indexArchive(volumes);
            QVERIFY(index.error.isEmpty());
            QVERIFY(!index.entries.first().stored);
            QString why;
            QVERIFY(!openEntry(volumes, index.entries.first(), &why));
            QVERIFY(why.contains(QLatin1String("compressed")));
        }
        {
            const auto vols = rar5({{QStringLiteral("p.mkv"), video}}, 1, true);
            const ArchiveIndex index = indexArchive(volumesOf(vols, QStringLiteral("p"), QStringLiteral("%1.rar")));
            QVERIFY(index.entries.isEmpty());
            QVERIFY(index.error.contains(QLatin1String("password")));
        }
    }

    void zipStoredAndDeflated()
    {
        const QByteArray video = noise(1500000, 5);
        QByteArray text;
        for (int i = 0; i < 20000; ++i)
            text += "line " + QByteArray::number(i) + "\n";
        const QByteArray z = zip({{QStringLiteral("notes.txt"), text, canInflate()}, {QStringLiteral("dir/clip.mp4"), video}});
        const QList<Volume> volumes{Volume{QStringLiteral("a.zip"), z.size(), [z] { return std::make_unique<MemoryReader>(z); }}};
        const ArchiveIndex index = indexArchive(volumes);
        QVERIFY2(index.error.isEmpty(), qPrintable(index.error));
        QCOMPARE(index.entries.size(), 2);
        const int pick = pickEntry(index, -1, {});
        QCOMPARE(index.entries[pick].name, QStringLiteral("dir/clip.mp4"));
        QString why;
        auto r = openEntry(volumes, index.entries[pick], &why);
        QVERIFY(r);
        QVERIFY(readAll(*r) == video);
        checkRandomReads(*r, video);
        if (canInflate()) {
            auto t = openEntry(volumes, index.entries[0], &why);
            QVERIFY(t);
            QVERIFY(readAll(*t) == text);
            QByteArray part(100, '\0');
            QCOMPARE(t->readAt(50000, part.data(), 100), 100);
            QVERIFY(part == text.mid(50000, 100));
            QCOMPARE(t->readAt(10, part.data(), 100), 100);  // back: starts over
            QVERIFY(part == text.mid(10, 100));
        }
    }

    void tarWithLongName()
    {
        const QByteArray video = noise(700001, 6);
        const QString longName = QStringLiteral("folder/") + QString(120, QLatin1Char('n')) + QStringLiteral(".mkv");
        const QByteArray t = tar({{QStringLiteral("a.txt"), "hello"}, {longName, video}});
        const QList<Volume> volumes{Volume{QStringLiteral("x.tar"), t.size(), [t] { return std::make_unique<MemoryReader>(t); }}};
        const ArchiveIndex index = indexArchive(volumes);
        QVERIFY2(index.error.isEmpty(), qPrintable(index.error));
        QCOMPARE(index.entries.size(), 2);
        QCOMPARE(index.entries[1].name, longName);
        QString why;
        auto r = openEntry(volumes, index.entries[1], &why);
        QVERIFY(readAll(*r) == video);
    }

    // Broken bytes from a stranger's archive: an error, never a crash or an
    // endless walk.
    void brokenArchivesFailCleanly()
    {
        const QByteArray video = noise(200000, 8);
        const QList<QByteArray> samples{rar5({{QStringLiteral("a.mkv"), video}}, 1).first(),
                                        rar4({{QStringLiteral("a.mkv"), video}}, 1).first(),
                                        zip({{QStringLiteral("a.mkv"), video}}),
                                        tar({{QStringLiteral("a.mkv"), video}})};
        const QStringList names{QStringLiteral("a.rar"), QStringLiteral("b.rar"), QStringLiteral("c.zip"), QStringLiteral("d.tar")};
        QRandomGenerator g(9);
        for (int s = 0; s < samples.size(); ++s)
            for (int round = 0; round < 300; ++round) {
                QByteArray b = samples[s];
                const bool tail = s == 2 && round % 2;
                for (int k = 0; k < 4; ++k) {
                    const qint64 at = tail ? b.size() - 1 - g.bounded(120) : g.bounded(std::min<qint64>(600, b.size()));
                    b[at] = char(g.generate());
                }
                if (round % 7 == 0)
                    b.truncate(g.bounded(b.size()));
                const QList<Volume> volumes{Volume{names[s], b.size(), [b] { return std::make_unique<MemoryReader>(b); }}};
                const ArchiveIndex index = indexArchive(volumes);
                for (const ArchiveEntry& e : index.entries) {
                    QString why;
                    if (auto r = openEntry(volumes, e, &why)) {
                        QByteArray buf(4096, '\0');
                        r->readAt(std::max<qint64>(0, e.size - 10), buf.data(), 4096);
                    }
                }
            }
    }

    void yenc()
    {
        const QByteArray file = noise(250000, 10) + QByteArray(1000, '\0') + QByteArray(500, '=');
        const QByteArray a = yencArticle(QStringLiteral("f.bin"), file, 100000, 120000, 2, 3);
        const YencPart p = decodeYenc(a);
        QVERIFY2(p.ok, qPrintable(p.error));
        QCOMPARE(p.begin, 100000);
        QCOMPARE(p.fileSize, file.size());
        QCOMPARE(p.name, QStringLiteral("f.bin"));
        QVERIFY(p.data == file.mid(100000, 120000));
        QByteArray damaged = a;
        damaged[damaged.indexOf("\r\n", 200) + 10] ^= 1;
        QVERIFY(!decodeYenc(damaged).ok);
        QVERIFY(!decodeYenc("hello").ok);
    }

    void nzb()
    {
        QString error;
        const QByteArray xml = nzbOf(
            "<file subject=\"x &quot;Movie.mkv&quot; yEnc (1/2)\"><segments><segment bytes=\"10\" number=\"2\">b@x</segment>"
            "<segment bytes=\"10\" number=\"1\">&lt;a@x&gt;</segment><segment bytes=\"1\" number=\"1\">a@x</segment>"
            "<segment bytes=\"1\" number=\"3\">bad id\r\nQUIT</segment></segments></file>");
        const QList<NzbFile> files = parseNzb(xml, &error);
        QCOMPARE(files.size(), 1);
        QCOMPARE(files[0].name, QStringLiteral("Movie.mkv"));
        QCOMPARE(files[0].segments.size(), 2);  // the duplicate and the unsafe id are gone
        QCOMPARE(files[0].segments[0].messageId, QStringLiteral("a@x"));
        QVERIFY(parseNzb("<nzb><file", &error).isEmpty());
        const auto server = parseServer(QStringLiteral("nntps://me:p%40ss@news.example.com:563/8"));
        QVERIFY(server);
        QVERIFY(server->tls);
        QCOMPARE(server->password, QStringLiteral("p@ss"));
        QCOMPARE(server->connections, 8);
        QVERIFY(!parseServer(QStringLiteral("http://x/")));
    }

    void usenetPlainPost()
    {
        UsenetPool::setTimeoutMs(5000);
        FakeNntpServer first, second;
        const QByteArray video = noise(1800000, 11);
        // Article 3 is gone from the first server: the second has it.
        const QByteArray xml = nzbOf(postFile(QStringLiteral("Film.2026.mkv"), video, 9, {&first, &second}, 3)
                                     + postFile(QStringLiteral("Film.2026.par2"), "par", 1, {&first, &second}));
        PackedTransport t([xml](const QUrl&) -> ByteReaderPtr { return std::make_unique<MemoryReader>(xml); });
        PackPlan plan;
        plan.kind = PackPlan::Kind::Usenet;
        plan.nzb = QUrl(QStringLiteral("https://indexer.example/get.nzb"));
        plan.servers = {first.url(), second.url(2)};
        const PlayableSource s = t.sourceFor(plan, QStringLiteral("Film"));
        QCOMPARE(s.kind, PlayableSource::Kind::Usenet);
        t.setCurrent(s.url);
        QString why;
        auto r = t.openReader(s.url, &why);
        QVERIFY2(r, qPrintable(why));
        QCOMPARE(r->size(), video.size());
        QVERIFY(readAll(*r) == video);
        checkRandomReads(*r, video);
    }

    void usenetRarSet()
    {
        UsenetPool::setTimeoutMs(5000);
        FakeNntpServer server;
        const QByteArray video = noise(2500000, 12);
        const auto vols = rar5({{QStringLiteral("Show.S02E03.mkv"), video}}, 4);
        QByteArray files;
        for (int i = 0; i < vols.size(); ++i)
            files += postFile(QStringLiteral("show.part%1.rar").arg(i + 1), vols[i], 3, {&server});
        const QByteArray xml = nzbOf(files);
        PackedTransport t([xml](const QUrl&) -> ByteReaderPtr { return std::make_unique<MemoryReader>(xml); });
        PackPlan plan;
        plan.kind = PackPlan::Kind::Usenet;
        plan.nzb = QUrl(QStringLiteral("https://indexer.example/get.nzb"));
        plan.servers = {server.url(4)};
        const PlayableSource s = t.sourceFor(plan, {});
        t.setCurrent(s.url);
        QString why;
        auto r = t.openReader(s.url, &why);
        QVERIFY2(r, qPrintable(why));
        QCOMPARE(r->size(), video.size());
        QVERIFY(readAll(*r) == video);
        checkRandomReads(*r, video);
    }

    // Moving to another item cancels a Usenet open that is still waiting.
    void usenetCancelledBySwitch()
    {
        UsenetPool::setTimeoutMs(20000);
        // A server that accepts and never greets.
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost, 0));
        const QByteArray xml = nzbOf(postFile(QStringLiteral("x.mkv"), "abc", 1, {}));
        PackedTransport t([xml](const QUrl&) -> ByteReaderPtr { return std::make_unique<MemoryReader>(xml); });
        PackPlan plan;
        plan.kind = PackPlan::Kind::Usenet;
        plan.nzb = QUrl(QStringLiteral("https://indexer.example/get.nzb"));
        plan.servers = {QStringLiteral("nntp://127.0.0.1:%1/1").arg(silent.serverPort())};
        const PlayableSource s = t.sourceFor(plan, {});
        t.setCurrent(s.url);
        auto pending = std::async(std::launch::async, [&] {
            QString why;
            return t.openReader(s.url, &why) != nullptr;
        });
        QTest::qWait(300);
        QElapsedTimer clock;
        clock.start();
        t.setCurrent(QUrl(QStringLiteral("file:///other.mkv")));
        while (pending.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready)
            QCoreApplication::processEvents();
        QVERIFY(!pending.get());
        QVERIFY(clock.elapsed() < 3000);
    }

    void plansFromAddonStreams()
    {
        const QJsonObject json = QJsonDocument::fromJson(
            "{\"streams\":["
            "{\"name\":\"RAR\",\"rarUrls\":[{\"url\":\"https://cdn.example/a.part1.rar\",\"bytes\":100},{\"url\":\"https://cdn.example/a.part2.rar\",\"bytes\":50}],"
            "\"fileMustInclude\":\"/.mkv$/i\"},"
            "{\"name\":\"NZB\",\"nzbUrl\":\"https://idx.example/x.nzb\",\"servers\":[\"nntps://u:p@news.example:563/6\",\"ftp://no\"],\"fileIdx\":2},"
            "{\"name\":\"Old\",\"zipUrls\":[[\"https://cdn.example/b.zip\",10]]},"
            "{\"name\":\"Bad\",\"rarUrls\":[{\"url\":\"file:///etc/passwd\"}]}"
            "]}"
            ).object();
        const QList<StreamOption> streams = stremio::parseStreams(json, QStringLiteral("org.x"), QStringLiteral("X"));
        QCOMPARE(streams.size(), 3);
        QCOMPARE(streams[0].source.kind, PlayableSource::Kind::Archive);
        QCOMPARE(streams[0].sizeBytes, 150);
        const auto rar = PackPlan::fromOrigin(streams[0].source.origin);
        QVERIFY(rar);
        QCOMPARE(rar->format, QStringLiteral("rar"));
        QCOMPARE(rar->volumes.size(), 2);
        QCOMPARE(rar->mustInclude, QStringLiteral("/.mkv$/i"));
        QCOMPARE(streams[0].source.url, rar->url());
        QVERIFY(!streams[0].source.url.toString().contains(QLatin1String("cdn")));
        const auto nzb = PackPlan::fromOrigin(streams[1].source.origin);
        QCOMPARE(streams[1].source.kind, PlayableSource::Kind::Usenet);
        QCOMPARE(nzb->servers, QStringList{QStringLiteral("nntps://u:p@news.example:563/6")});
        QCOMPARE(nzb->fileIdx, 2);
        QVERIFY(!streams[1].source.url.toString().contains(QLatin1String("u:p")));
        QCOMPARE(PackPlan::fromOrigin(streams[2].source.origin)->volumes.first().second, 10);

        // The resolver gives the same link back for the same plan.
        PackedTransport t({});
        const auto resolved = t.resolve(streams[0].source.origin);
        QVERIFY(resolved);
        QCOMPARE(resolved->url, streams[0].source.url);
        PackPlan sevenZip = *rar;
        sevenZip.format = QStringLiteral("7z");
        QString why;
        const PlayableSource s7 = t.sourceFor(sevenZip, {});
        t.setCurrent(s7.url);
        QVERIFY(!t.openReader(s7.url, &why));
        QVERIFY(why.contains(QLatin1String("7Z")));
    }

    void webVolumesAndLocalArchive()
    {
        QTemporaryDir dir;
        const QByteArray video = noise(1200000, 13);
        const auto vols = rar5({{QStringLiteral("v.mkv"), video}}, 3);
        FakeHttpServer http;
        PackPlan plan;
        plan.format = QStringLiteral("rar");
        for (int i = 0; i < vols.size(); ++i) {
            const QString path = dir.filePath(QStringLiteral("set.part%1.rar").arg(i + 1));
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(vols[i]);
            f.close();
            FakeHttpServer::Answer a;
            a.filePath = path;
            a.contentType = "application/octet-stream";
            http.set(QStringLiteral("/v%1.rar").arg(i + 1), a);
            plan.volumes.append({QUrl(http.base() + QStringLiteral("/v%1.rar").arg(i + 1)), -1});
        }
        ScopedHttp web;
        PackedTransport t([&web](const QUrl& url) { return web.openReader(url); });
        const PlayableSource s = t.sourceFor(plan, {});
        t.setCurrent(s.url);
        auto pending = std::async(std::launch::async, [&] {
            QString why;
            auto r = t.openReader(s.url, &why);
            return r ? readAll(*r) : QByteArray();
        });
        while (pending.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready)
            QCoreApplication::processEvents();
        QVERIFY(pending.get() == video);

        // The same set on disk, opened by its first volume's path.
        const auto local = t.resolve(dir.filePath(QStringLiteral("set.part1.rar")));
        QVERIFY(local);
        QCOMPARE(local->kind, PlayableSource::Kind::Archive);
        QCOMPARE(PackPlan::fromOrigin(local->origin)->volumes.size(), 3);
        QVERIFY(!t.resolve(dir.filePath(QStringLiteral("set.part2.rar"))));
        t.setCurrent(local->url);
        QString why;
        auto r = t.openReader(local->url, &why);
        QVERIFY2(r, qPrintable(why));
        QVERIFY(readAll(*r) == video);
    }

    // A video stored in a RAR set plays in mpv, and seeks.
    void playsInMpv()
    {
        QFile clip(QStringLiteral(CJ_TEST_DATA_DIR "/testsrc-10s.mkv"));
        QVERIFY(clip.open(QIODevice::ReadOnly));
        const QByteArray video = clip.readAll();
        QTemporaryDir dir;
        const auto vols = rar5({{QStringLiteral("clip.mkv"), video}}, 3);
        for (int i = 0; i < vols.size(); ++i) {
            QFile f(dir.filePath(QStringLiteral("clip.part%1.rar").arg(i + 1)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(vols[i]);
        }
        PackedTransport transport({});
        MpvPlayer target(MpvPlayer::Mode::Headless);
        QVERIFY(transport.registerWith(target.handle()));
        PlaybackSession s(&target);
        s.addSourceResolver([&](const QString& in) { return transport.resolve(in); });
        QObject::connect(&s, &PlaybackSession::sourceChanged, &transport, [&] { transport.setCurrent(s.source()); });
        s.openPath(dir.filePath(QStringLiteral("clip.part1.rar")));
        QTRY_VERIFY_WITH_TIMEOUT(s.hasMedia(), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(qRound(s.duration()), 10, 5000);
        s.pause();
        s.seek(7);
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(s.position() - 7.0) < 0.5, 5000);
        s.stop();
    }
};

QTEST_MAIN(TestPacked)
#include "tst_packed.moc"
