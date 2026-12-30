#pragma once
// Usenet streams: an NZB names the posts (articles) a file was cut into, and
// NNTP servers the add-on gives (with the person's own login) hand them out.
// The file plays while it downloads: a read at any position fetches the
// article that holds it, and the next ones ahead of the player, over every
// connection the servers allow. Articles are yEnc-encoded, checked against
// their CRC32, and kept in memory only (a few dozen MB), never on disk.
//
// The NZB, the servers and their logins come from the add-on for this one
// play; nothing here is saved.

#include "ByteReader.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace cj::packed {

// --- NZB -------------------------------------------------------------------------

struct NzbSegment
{
    int number = 0;     // 1-based, as posted
    qint64 bytes = 0;   // the encoded article's size (a guide, not the file's)
    QString messageId;  // without the angle brackets
};

struct NzbFile
{
    QString subject;
    QString name;       // from the subject's "quoted name", or empty
    QStringList groups;
    QList<NzbSegment> segments;  // by number
    qint64 bytes() const;
};

// Parses an NZB document. Files with no segments are left out; a broken
// document gives an empty list and *error.
QList<NzbFile> parseNzb(const QByteArray& xml, QString* error);
// The file name in a post's subject: the part in double quotes, else the
// word before "yEnc", else empty.
QString nameFromSubject(const QString& subject);

// --- yEnc ------------------------------------------------------------------------

struct YencPart
{
    QString name;
    qint64 fileSize = -1;   // =ybegin size
    qint64 begin = 0;       // 0-based offset of this part in the file
    QByteArray data;
    bool ok = false;
    QString error;
};

// Decodes one article body (dot-stuffing already removed, lines ending in
// CRLF or LF). Checks the part's size and, when given, its CRC32.
YencPart decodeYenc(const QByteArray& body);
quint32 crc32(const char* data, qsizetype len, quint32 crc = 0);

// --- Servers -----------------------------------------------------------------------

struct NntpServer
{
    QString host;
    int port = 119;
    bool tls = false;
    QString user;
    QString password;
    int connections = 4;
};

// nntp(s)://user:pass@host:port/connections (Stremio's form).
std::optional<NntpServer> parseServer(const QString& text);

// --- Fetching ------------------------------------------------------------------------

// Fetches articles for one play over a pool of connections, one thread each.
// Shared by every file of the NZB (RAR volumes included).
class UsenetPool
{
public:
    explicit UsenetPool(QList<NntpServer> servers, qint64 cacheBytes = 96ll * 1024 * 1024);
    ~UsenetPool();
    UsenetPool(const UsenetPool&) = delete;
    UsenetPool& operator=(const UsenetPool&) = delete;

    struct Article
    {
        YencPart part;
        bool done = false;
    };
    using ArticlePtr = std::shared_ptr<const Article>;

    // The decoded article, waiting for it (first in line). nullptr when no
    // server has it or on cancel().
    ArticlePtr get(const QString& messageId);
    // Starts fetching these, behind anything get() waits for.
    void prefetch(const QStringList& messageIds);
    void cancel();
    bool cancelled() const { return m_cancelled.load(); }
    int connections() const { return int(m_workers.size()); }
    QString lastError() const;

    // How long a connection, a login or an article may take (tests shorten it).
    static int timeoutMs();
    static void setTimeoutMs(int ms);

private:
    struct Job
    {
        QString id;
        std::vector<int> tried;  // servers that did not have it
        std::shared_ptr<Article> result;
        bool urgent = false;
        bool taken = false;
    };
    using JobPtr = std::shared_ptr<Job>;

    void work(int server);
    JobPtr takeJob(int server, std::unique_lock<std::mutex>& lock);
    void finish(const JobPtr& job, YencPart part, int server, bool missing);
    void remember(const QString& id, const std::shared_ptr<Article>& a);
    void requeue(const JobPtr& job, const QString& error);
    void retire();  // a connection gave up

    QList<NntpServer> m_servers;
    qint64 m_cacheLimit;
    std::vector<std::thread> m_workers;

    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<JobPtr> m_queue;
    QHash<QString, JobPtr> m_jobs;  // queued or being fetched
    QHash<QString, std::shared_ptr<Article>> m_cache;
    std::list<QString> m_lru;       // most recent first
    qint64 m_cacheBytes = 0;
    QString m_lastError;
    int m_alive = 0;  // connections still trying
    std::atomic<bool> m_cancelled{false};
};

// One file of an NZB as a ByteReader.
class UsenetFileReader : public ByteReader
{
public:
    UsenetFileReader(std::shared_ptr<UsenetPool> pool, NzbFile file);

    // Fetches the first article (and asks for the last): the file's size
    // and its articles' size. False when that fails.
    bool open();

    qint64 size() const override { return m_size; }
    bool seek(qint64 offset) override;
    qint64 read(char* data, qint64 maxBytes) override;
    void cancel() override { m_pool->cancel(); }
    QString error() const override { return m_error; }
    QString name() const { return m_name; }
    ByteReaderPtr clone() const override;

private:
    UsenetPool::ArticlePtr locate(qint64 offset, int* index);

    std::shared_ptr<UsenetPool> m_pool;
    NzbFile m_file;
    QString m_name;
    qint64 m_size = -1;
    qint64 m_partSize = 0;
    qint64 m_position = 0;
    int m_lastIndex = -1;
    int m_prefetchedTo = -1;
    UsenetPool::ArticlePtr m_current;
    int m_currentIndex = -1;
    QString m_error;
};

} // namespace cj::packed
