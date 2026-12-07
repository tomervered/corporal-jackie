// Torrent benchmark: local seeders here, the player (bench/bench_player.cpp)
// in its own process, on disk and in RAM. Two swarms: one fast seeder, and
// a "swarm" of four slow seeders where one leaves while the film plays.
// Prints the numbers; it checks only that every run finished, since the
// spread between runs sets any threshold.
//
// CJ_BENCH_RUNS=n repeats each mode n times (default 1). CJ_BENCH_OUT=file
// saves every run's JSON, one per line, failed runs included (summarize
// them with tests/bench/summarize.py). CJ_BENCH_PLAYER_PATH runs another
// build of bench_player; CJ_BENCH_EXTERNAL runs another client (see
// tests/bench/competitor.cjs).

#include "TorrentHarness.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <thread>

using harness::Seeder;
using harness::TestTorrent;

namespace {

constexpr qint64 MiB = 1024 * 1024;
constexpr qint64 kFileSize = 96 * MiB;
constexpr int kPiece = 1024 * 1024;       // as real torrents of this size use
constexpr int kSeederRate = 16 * 1024 * 1024;  // bytes/s, twice the play rate
constexpr qint64 kRamCap = 32 * MiB;      // small, so played pieces get dropped
constexpr int kSwarmSeeders = 4;
constexpr int kSwarmRate = 3 * 1024 * 1024;   // bytes/s each: 12 MB/s together, 9 after one leaves
constexpr int kSwarmLeaveMs = 4000;           // when one of them leaves
// A weak swarm: two seeders at 2 MB/s each, 4 MB/s together against the 8 MB/s
// the player reads, and one leaves, so 2 MB/s. Playback has to stall; the run
// records how often and for how long, and that it recovers (docs/PERFORMANCE.md).
constexpr int kWeakSeeders = 2;
constexpr int kWeakRate = 2 * 1024 * 1024;

QString msLine(std::vector<qint64> v)
{
    if (v.empty())
        return QStringLiteral("-");
    std::sort(v.begin(), v.end());
    return QStringLiteral("median %1 ms, worst %2 ms (%3)").arg(v[v.size() / 2]).arg(v.back()).arg(v.size());
}

} // namespace

class TestBench : public QObject
{
    Q_OBJECT

private:
    // Runs the player. On failure, shows the end of its log.
    QJsonObject runPlayer(const QString& magnet, const QString& cacheDir, qint64 ramCap)
    {
        QProcess p;
        QStringList args{magnet, cacheDir};
        if (ramCap > 0)
            args << QString::number(ramCap);
        // Its log goes to stderr even when that is not a terminal (Qt may
        // pick the system log otherwise), to be shown if the run fails.
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
        // Slow reads say where they waited (StreamHandle::read).
        env.insert(QStringLiteral("QT_LOGGING_RULES"), QStringLiteral("cj.broker.debug=true"));
        p.setProcessEnvironment(env);
        const QString external = qEnvironmentVariable("CJ_BENCH_EXTERNAL");
        if (external.isEmpty())
            // CJ_BENCH_PLAYER_PATH: another build of bench_player, to compare two versions.
            p.start(qEnvironmentVariable("CJ_BENCH_PLAYER_PATH", QStringLiteral(CJ_BENCH_PLAYER)), args);
        else {
            args.prepend(external);
            p.start(QStringLiteral("node"), args);
        }
        const bool finished = p.waitForFinished(240000);
        if (!finished) {
            p.kill();
            p.waitForFinished();
        }
        const QByteArray out = p.readAllStandardOutput().trimmed();
        m_lastLog = p.readAllStandardError();
        if (!finished || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
            const QList<QByteArray> log = m_lastLog.split('\n');
            QByteArray tail;
            // With libtorrent's peer log on, the whole story of the run.
            const qsizetype keep = qEnvironmentVariableIsSet("CJ_TORRENT_LOG") ? 1500 : 60;
            for (qsizetype i = qMax<qsizetype>(0, log.size() - keep); i < log.size(); ++i)
                tail += log[i] + '\n';
            print(QStringLiteral("bench_player %1 (exit code %2). Its last log lines:\n%3")
                      .arg(finished ? QStringLiteral("failed") : QStringLiteral("timed out"))
                      .arg(p.exitCode())
                      .arg(QString::fromLocal8Bit(tail)));
            return {};
        }
        const QByteArray last = out.mid(out.lastIndexOf('\n') + 1);
        return QJsonDocument::fromJson(last).object();
    }

    // To stderr, flushed: on Windows CI, stdout of a test does not reach the log.
    static void print(const QString& line)
    {
        std::fprintf(stderr, "%s\n", line.toLocal8Bit().constData());
        std::fflush(stderr);
    }

    void report(const char* mode, const QJsonObject& r)
    {
        std::map<QString, std::vector<qint64>> byKind;
        for (const QJsonValue v : r[QStringLiteral("seeks")].toArray()) {
            const QJsonObject s = v.toObject();
            byKind[s[QStringLiteral("kind")].toString()].push_back(s[QStringLiteral("ms")].toInteger());
        }
        print(QStringLiteral("BENCH %1: open %2 ms, first byte %3 ms, stalled %4 ms while playing (%5 stalls, longest %6 ms)")
                                 .arg(QLatin1String(mode))
                                 .arg(r[QStringLiteral("openMs")].toInteger())
                                 .arg(r[QStringLiteral("firstByteMs")].toInteger())
                                 .arg(r[QStringLiteral("playStallMs")].toInteger())
                                 .arg(r[QStringLiteral("playStalls")].toInteger())
                                 .arg(r[QStringLiteral("longestStallMs")].toInteger()));
        for (const char* kind : {"cached", "missing", "evicted"})
            print(QStringLiteral("BENCH %1:   seek to %2: %3")
                                     .arg(QLatin1String(mode), QLatin1String(kind), msLine(byKind[QLatin1String(kind)])));
        print(QStringLiteral("BENCH %1:   CPU %2 ms; fetched %3 MiB (%4 reloads); schedule %5 passes, %6 sent, %7 ms")
                  .arg(QLatin1String(mode))
                  .arg(r[QStringLiteral("cpuMs")].toInteger())
                  .arg(r[QStringLiteral("fetchedBytes")].toInteger() / MiB)
                  .arg(r[QStringLiteral("reloads")].toInteger())
                  .arg(r[QStringLiteral("schedulePasses")].toInteger())
                  .arg(r[QStringLiteral("scheduleSent")].toInteger())
                  .arg(r[QStringLiteral("scheduleMs")].toDouble(), 0, 'f', 1));
        if (r.contains(QStringLiteral("wireBytes")))
            print(QStringLiteral("BENCH %1:   received %2 MiB from peers (%3 MiB redundant or failed)")
                      .arg(QLatin1String(mode))
                      .arg(r[QStringLiteral("wireBytes")].toInteger() / MiB)
                      .arg(r[QStringLiteral("wastedBytes")].toInteger() / MiB));
        print(QStringLiteral("BENCH %1:   peak memory: process %2 MiB, piece store %3 MiB, read cache %4 MiB")
                                 .arg(QLatin1String(mode))
                                 .arg(r[QStringLiteral("peakProcessBytes")].toInteger() / MiB)
                                 .arg(r[QStringLiteral("peakStoreBytes")].toInteger() / MiB)
                                 .arg(r[QStringLiteral("peakReadCacheBytes")].toInteger() / MiB));
    }

private slots:
    // One seeder for every run.
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        m_torrent = harness::makeTorrent(m_dir.filePath(QStringLiteral("seed")), QStringLiteral("movie.mkv"),
                                         {kFileSize}, kPiece, 77);
        // Hashed up front (checkFiles), not in seed mode.
        m_seeder = std::make_unique<Seeder>(m_torrent, m_torrent.root, kSeederRate, true);
        QVERIFY(m_seeder->waitUntilSeeding());
        m_magnet = harness::magnet(m_torrent, {m_seeder->port()});
        // One unrecorded run first. A fresh seeder's rate limiter has no
        // quota saved, so each message waits for its next 100 ms tick and
        // libtorrent's request pipeline starts small: the first run against
        // it reached its first byte about 1 s later than the rest (1085 ms
        // against 62-77 ms on Linux). Without this, whichever client ran
        // first paid for it.
        runPlayer(m_magnet, m_dir.filePath(QStringLiteral("cache-warmup")), 0);
    }

    void cleanupTestCase() { m_seeder.reset(); }

    // A row per run, so each gets Qt's per-function time limit.
    void run_data()
    {
        QTest::addColumn<bool>("ram");
        QTest::addColumn<bool>("swarm");
        QTest::addColumn<bool>("weak");
        const int runs = qMax(1, qEnvironmentVariableIntValue("CJ_BENCH_RUNS"));
        for (int i = 1; i <= runs; ++i) {
            QTest::addRow("disk %d", i) << false << false << false;
            QTest::addRow("ram %d", i) << true << false << false;
            QTest::addRow("swarm disk %d", i) << false << true << false;
            QTest::addRow("swarm ram %d", i) << true << true << false;
            QTest::addRow("weak disk %d", i) << false << true << true;
            QTest::addRow("weak ram %d", i) << true << true << true;
        }
    }

    void run()
    {
        QFETCH(bool, ram);
        QFETCH(bool, swarm);
        QFETCH(bool, weak);
        const char* mode = weak ? (ram ? "weak ram  " : "weak disk")
                                : swarm ? (ram ? "swarm ram " : "swarm disk") : (ram ? "ram " : "disk");
        QString magnet = m_magnet;
        std::vector<std::unique_ptr<Seeder>> seeders;
        std::thread leaver;
        if (swarm) {
            // New seeders each run, cold as above: the swarm's first byte
            // includes their start-up, for every client alike.
            std::vector<int> ports;
            const int count = weak ? kWeakSeeders : kSwarmSeeders;
            for (int i = 0; i < count; ++i) {
                seeders.push_back(std::make_unique<Seeder>(m_torrent, m_torrent.root, weak ? kWeakRate : kSwarmRate, true));
                QVERIFY(seeders.back()->waitUntilSeeding());
                ports.push_back(seeders.back()->port());
            }
            magnet = harness::magnet(m_torrent, ports);
            leaver = std::thread([&seeders] {
                std::this_thread::sleep_for(std::chrono::milliseconds(kSwarmLeaveMs));
                seeders.front().reset();
            });
        }
        // A fresh cache each time: every run starts from nothing.
        const QString cache = m_dir.filePath(QStringLiteral("cache-%1").arg(++m_runs));
        const QJsonObject r = runPlayer(magnet, cache, ram ? kRamCap : 0);
        if (leaver.joinable())
            leaver.join();
        // Every run is saved, failed and timed-out ones too, so a summary
        // cannot leave out the bad runs.
        QFile save(qEnvironmentVariable("CJ_BENCH_OUT"));
        if (!save.fileName().isEmpty() && save.open(QIODevice::WriteOnly | QIODevice::Append)) {
            QJsonObject tagged = r.isEmpty() ? QJsonObject{{"failed", true}} : r;
            tagged.insert("scenario", weak ? "weak-swarm" : swarm ? "peer-departure" : "single-seeder");
            tagged.insert("ramOnly", ram);
            const bool external = qEnvironmentVariableIsSet("CJ_BENCH_EXTERNAL");
            tagged.insert("engine", external ? qEnvironmentVariable("CJ_COMPETITOR", "webtorrent")
                                             : qEnvironmentVariable("CJ_BENCH_LABEL", "jackie"));
            // CJ_BENCH_LINK names the network conditions (CI sets netem on lo).
            tagged.insert("link", qEnvironmentVariable("CJ_BENCH_LINK", "loopback"));
            save.write(QJsonDocument(tagged).toJson(QJsonDocument::Compact));
            save.write("\n");
        }
        QVERIFY2(!r.isEmpty(), ram ? "RAM run failed" : "disk run failed");
        QCOMPARE(r[QStringLiteral("seeks")].toArray().size(), 20);
        report(mode, r);
        // The app itself, not a competitor or an older build, must recover
        // from a seeder leaving: without the patched libtorrent a stall of
        // about 3 s shows up in one run of four. The limit is far above a
        // healthy run's, so a slow runner does not trip it.
        if (swarm && !weak && !qEnvironmentVariableIsSet("CJ_BENCH_EXTERNAL") && !qEnvironmentVariableIsSet("CJ_BENCH_PLAYER_PATH")) {
            const qint64 limit = qEnvironmentVariable("CJ_BENCH_MAX_DEPARTURE_STALL_MS", QStringLiteral("2500")).toLongLong();
            const qint64 longest = r[QStringLiteral("longestStallMs")].toInteger();
            if (longest > limit)
                print(QStringLiteral("A stall of %1 ms after a seeder left. The player's log:\n%2")
                          .arg(longest).arg(QString::fromLocal8Bit(m_lastLog)));
            QVERIFY2(longest <= limit, "playback stalled for seconds after a seeder left");
        }
        // A stall of seconds is worth a look: show what the broker logged.
        if (r[QStringLiteral("longestStallMs")].toInteger() > 3000) {
            print(QStringLiteral("A stall over 3 s. The player's log:\n%1").arg(QString::fromLocal8Bit(m_lastLog)));
        } else if (r[QStringLiteral("playStalls")].toInteger() > 0) {
            // Where the stalls waited: for the download, or for the bytes.
            for (const QByteArray& line : m_lastLog.split('\n'))
                if (line.contains("Read of piece"))
                    print(QStringLiteral("BENCH %1:   %2").arg(QLatin1String(mode), QString::fromLocal8Bit(line.trimmed())));
        }
    }

private:
    QTemporaryDir m_dir;
    TestTorrent m_torrent;
    std::unique_ptr<Seeder> m_seeder;
    QString m_magnet;
    int m_runs = 0;
    QByteArray m_lastLog;  // the last run's stderr
};

QTEST_GUILESS_MAIN(TestBench)
#include "tst_bench.moc"
