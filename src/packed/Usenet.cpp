#include "Usenet.h"

#include "Logging.h"

#include <QRegularExpression>
#include <QSslSocket>
#include <QTcpSocket>
#include <QElapsedTimer>
#include <QXmlStreamReader>

#include <algorithm>
#include <array>

namespace cj::packed {

namespace {

std::atomic<int> g_timeoutMs{30000};
constexpr int kMaxSegments = 1000000;
constexpr int kMaxConnections = 50;
constexpr qint64 kMaxArticleBytes = 16 * 1024 * 1024;

} // namespace

int UsenetPool::timeoutMs() { return g_timeoutMs.load(); }
void UsenetPool::setTimeoutMs(int ms) { g_timeoutMs.store(ms); }

// --- NZB -------------------------------------------------------------------------

qint64 NzbFile::bytes() const
{
    qint64 total = 0;
    for (const NzbSegment& s : segments)
        total += s.bytes;
    return total;
}

QString nameFromSubject(const QString& subject)
{
    static const QRegularExpression quoted(QStringLiteral("\"([^\"]+)\""));
    if (const auto m = quoted.match(subject); m.hasMatch())
        return m.captured(1).trimmed();
    static const QRegularExpression beforeYenc(QStringLiteral(R"((\S+\.[A-Za-z0-9]{2,4})\s+yEnc)"));
    if (const auto m = beforeYenc.match(subject); m.hasMatch())
        return m.captured(1);
    return {};
}

QList<NzbFile> parseNzb(const QByteArray& xml, QString* error)
{
    QList<NzbFile> files;
    QXmlStreamReader r(xml);
    NzbFile current;
    bool inFile = false;
    int segments = 0;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const auto name = r.name();
            if (name == QLatin1String("file")) {
                current = NzbFile();
                current.subject = r.attributes().value(QLatin1String("subject")).toString();
                current.name = nameFromSubject(current.subject);
                inFile = true;
            } else if (inFile && name == QLatin1String("group")) {
                current.groups << r.readElementText().trimmed();
            } else if (inFile && name == QLatin1String("segment")) {
                NzbSegment s;
                s.number = r.attributes().value(QLatin1String("number")).toInt();
                s.bytes = r.attributes().value(QLatin1String("bytes")).toLongLong();
                s.messageId = r.readElementText().trimmed();
                if (s.messageId.startsWith(QLatin1Char('<')) && s.messageId.endsWith(QLatin1Char('>')))
                    s.messageId = s.messageId.mid(1, s.messageId.size() - 2);
                // A message id goes on an NNTP command line: no spaces or
                // line breaks, nothing that could be a second command.
                static const QRegularExpression safe(QStringLiteral(R"(^[\x21-\x3b\x3d\x3f-\x7e]{1,250}$)"));
                if (s.number > 0 && safe.match(s.messageId).hasMatch() && ++segments <= kMaxSegments)
                    current.segments << s;
            }
        } else if (r.isEndElement() && r.name() == QLatin1String("file") && inFile) {
            inFile = false;
            std::sort(current.segments.begin(), current.segments.end(),
                      [](const NzbSegment& a, const NzbSegment& b) { return a.number < b.number; });
            // The same part posted twice: keep one.
            current.segments.erase(std::unique(current.segments.begin(), current.segments.end(),
                                               [](const NzbSegment& a, const NzbSegment& b) { return a.number == b.number; }),
                                   current.segments.end());
            if (!current.segments.isEmpty())
                files << current;
        }
    }
    if (r.hasError()) {
        *error = QStringLiteral("a broken NZB file (%1)").arg(r.errorString());
        return {};
    }
    if (files.isEmpty())
        *error = QStringLiteral("the NZB file lists no posts");
    return files;
}

// --- yEnc ------------------------------------------------------------------------

quint32 crc32(const char* data, qsizetype len, quint32 crc)
{
    static const auto table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (qsizetype i = 0; i < len; ++i)
        crc = table[(crc ^ uchar(data[i])) & 0xff] ^ (crc >> 8);
    return ~crc;
}

namespace {

// "key=value" fields of a =y line; name= runs to the end of the line.
QHash<QByteArray, QByteArray> yFields(const QByteArray& line)
{
    QHash<QByteArray, QByteArray> out;
    qsizetype i = line.indexOf(' ');
    while (i >= 0 && i < line.size()) {
        while (i < line.size() && line.at(i) == ' ')
            ++i;
        const qsizetype eq = line.indexOf('=', i);
        if (eq < 0)
            break;
        const QByteArray key = line.mid(i, eq - i);
        if (key == "name") {
            out.insert(key, line.mid(eq + 1).trimmed());
            break;
        }
        qsizetype end = line.indexOf(' ', eq);
        if (end < 0)
            end = line.size();
        out.insert(key, line.mid(eq + 1, end - eq - 1));
        i = end;
    }
    return out;
}

} // namespace

YencPart decodeYenc(const QByteArray& body)
{
    YencPart part;
    const qsizetype begin = body.indexOf("=ybegin ");
    if (begin < 0)
        return part.error = QStringLiteral("not a yEnc post"), part;
    qsizetype lineEnd = body.indexOf('\n', begin);
    if (lineEnd < 0)
        return part.error = QStringLiteral("a broken yEnc post"), part;
    const auto head = yFields(body.mid(begin, lineEnd - begin).trimmed());
    part.name = QString::fromUtf8(head.value("name"));
    part.fileSize = head.value("size").toLongLong();
    qsizetype pos = lineEnd + 1;
    qint64 partEnd = -1;
    if (body.mid(pos, 7) == "=ypart ") {
        lineEnd = body.indexOf('\n', pos);
        if (lineEnd < 0)
            return part.error = QStringLiteral("a broken yEnc post"), part;
        const auto p = yFields(body.mid(pos, lineEnd - pos).trimmed());
        part.begin = p.value("begin").toLongLong() - 1;
        partEnd = p.value("end").toLongLong();
        pos = lineEnd + 1;
    }
    if (part.fileSize <= 0 || part.begin < 0 || (partEnd >= 0 && (partEnd <= part.begin || partEnd > part.fileSize)))
        return part.error = QStringLiteral("a yEnc post with impossible sizes"), part;

    const qsizetype trailer = body.indexOf("\n=yend", pos - 1);
    const qsizetype dataEnd = trailer < 0 ? body.size() : trailer + 1;
    part.data.resize(dataEnd - pos);
    char* out = part.data.data();
    const char* in = body.constData();
    qsizetype n = 0;
    for (qsizetype i = pos; i < dataEnd; ++i) {
        const char c = in[i];
        if (c == '\r' || c == '\n')
            continue;
        if (c == '=') {
            if (++i >= dataEnd)
                break;
            out[n++] = char(uchar(in[i]) - 106);  // - 64 - 42
        } else {
            out[n++] = char(uchar(c) - 42);
        }
    }
    part.data.resize(n);
    if (trailer < 0)
        return part.error = QStringLiteral("a yEnc post without its end"), part;
    const qsizetype tailEnd = body.indexOf('\n', trailer + 1);
    const auto tail = yFields(body.mid(trailer + 1, (tailEnd < 0 ? body.size() : tailEnd) - trailer - 1).trimmed());
    const qint64 expected = partEnd >= 0 ? partEnd - part.begin : part.fileSize;
    if (n != expected || (tail.contains("size") && tail.value("size").toLongLong() != n))
        return part.error = QStringLiteral("a yEnc post of the wrong size"), part;
    const QByteArray crcText = tail.contains("pcrc32") ? tail.value("pcrc32") : (partEnd < 0 ? tail.value("crc32") : QByteArray());
    if (!crcText.isEmpty()) {
        bool ok = false;
        const quint32 want = crcText.toUInt(&ok, 16);
        if (ok && want != crc32(part.data.constData(), part.data.size()))
            return part.error = QStringLiteral("a damaged yEnc post (CRC)"), part;
    }
    part.ok = true;
    return part;
}

// --- Servers -----------------------------------------------------------------------

std::optional<NntpServer> parseServer(const QString& text)
{
    const QUrl url(text, QUrl::StrictMode);
    const QString scheme = url.scheme().toLower();
    if (!url.isValid() || url.host().isEmpty() || (scheme != QLatin1String("nntp") && scheme != QLatin1String("nntps")))
        return std::nullopt;
    NntpServer s;
    s.host = url.host();
    s.tls = scheme == QLatin1String("nntps");
    s.port = url.port(s.tls ? 563 : 119);
    s.user = url.userName(QUrl::FullyDecoded);
    s.password = url.password(QUrl::FullyDecoded);
    bool ok = false;
    const int n = url.path().mid(1).toInt(&ok);
    s.connections = ok && n > 0 ? std::min(n, kMaxConnections) : 4;
    // A user name or password with a line break would send a command of its own.
    if (s.user.contains(QLatin1Char('\n')) || s.user.contains(QLatin1Char('\r'))
        || s.password.contains(QLatin1Char('\n')) || s.password.contains(QLatin1Char('\r')))
        return std::nullopt;
    return s;
}

// --- One connection ------------------------------------------------------------------

namespace {

class NntpConnection
{
public:
    NntpConnection(const NntpServer& s, const std::atomic<bool>& cancelled) : m_server(s), m_cancelled(cancelled) {}
    ~NntpConnection()
    {
        if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState) {
            m_socket->write("QUIT\r\n");
            m_socket->waitForBytesWritten(500);
        }
    }

    bool connected() const { return m_socket && m_socket->state() == QAbstractSocket::ConnectedState && m_ready; }

    bool connect(QString* error)
    {
        m_ready = false;
        m_buffer.clear();
        if (m_server.tls) {
            auto* ssl = new QSslSocket;
            m_socket.reset(ssl);
            ssl->connectToHostEncrypted(m_server.host, quint16(m_server.port));
            if (!waitFor([ssl](int ms) { return ssl->waitForEncrypted(ms); }))
                return *error = QStringLiteral("could not reach %1 (%2)").arg(m_server.host, ssl->errorString()), false;
        } else {
            m_socket = std::make_unique<QTcpSocket>();
            m_socket->connectToHost(m_server.host, quint16(m_server.port));
            if (!waitFor([this](int ms) { return m_socket->waitForConnected(ms); }))
                return *error = QStringLiteral("could not reach %1 (%2)").arg(m_server.host, m_socket->errorString()), false;
        }
        const QByteArray greeting = line();
        if (!greeting.startsWith("200") && !greeting.startsWith("201"))
            return *error = QStringLiteral("%1 did not greet (%2)").arg(m_server.host, QString::fromLatin1(greeting.left(80))), false;
        if (!m_server.user.isEmpty()) {
            const QByteArray u = command("AUTHINFO USER " + m_server.user.toUtf8());
            if (u.startsWith("381")) {
                const QByteArray p = command("AUTHINFO PASS " + m_server.password.toUtf8());
                if (!p.startsWith("281"))
                    return *error = QStringLiteral("%1 refused the login").arg(m_server.host), false;
            } else if (!u.startsWith("281")) {
                return *error = QStringLiteral("%1 refused the login").arg(m_server.host), false;
            }
        }
        m_ready = true;
        return true;
    }

    enum class Body { Ok, Missing, Failed };

    // The article's body, dot-stuffing removed.
    Body body(const QString& messageId, QByteArray* out, QString* error)
    {
        const QByteArray status = command("BODY <" + messageId.toLatin1() + ">");
        if (status.startsWith("430") || status.startsWith("423"))
            return Body::Missing;
        if (!status.startsWith("222")) {
            m_ready = false;
            *error = QStringLiteral("%1 answered %2").arg(m_server.host, QString::fromLatin1(status.left(40)));
            return Body::Failed;
        }
        out->clear();
        out->reserve(800 * 1024);
        for (;;) {
            const qsizetype nl = m_buffer.indexOf('\n', m_scan);
            if (nl < 0) {
                m_scan = m_buffer.size();
                if (!fill()) {
                    m_ready = false;
                    *error = QStringLiteral("%1 stopped sending").arg(m_server.host);
                    return Body::Failed;
                }
                if (out->size() + m_buffer.size() > kMaxArticleBytes) {
                    m_ready = false;
                    *error = QStringLiteral("an article larger than %1 bytes").arg(kMaxArticleBytes);
                    return Body::Failed;
                }
                continue;
            }
            const char* l = m_buffer.constData();
            const qsizetype len = nl + 1;
            if (len >= 2 && l[0] == '.' && (l[1] == '\r' || l[1] == '\n')) {
                m_buffer.remove(0, len);
                m_scan = 0;
                return Body::Ok;
            }
            const qsizetype skip = l[0] == '.' ? 1 : 0;  // ".." starts a line that began with "."
            out->append(l + skip, len - skip);
            m_buffer.remove(0, len);
            m_scan = 0;
        }
    }

private:
    // Waits in short steps, so a cancel (the person moved on) is heard at
    // once, up to the timeout.
    template<typename Wait>
    bool waitFor(Wait wait)
    {
        QElapsedTimer clock;
        clock.start();
        while (!m_cancelled.load()) {
            if (wait(100))
                return true;
            if (clock.elapsed() >= UsenetPool::timeoutMs()
                || (m_socket->state() == QAbstractSocket::UnconnectedState && m_socket->error() != QAbstractSocket::SocketTimeoutError))
                return false;
        }
        return false;
    }
    bool fill()
    {
        if (m_socket->bytesAvailable() == 0 && !waitFor([this](int ms) { return m_socket->waitForReadyRead(ms); }))
            return false;
        m_buffer += m_socket->readAll();
        return true;
    }
    QByteArray line()
    {
        for (;;) {
            const qsizetype nl = m_buffer.indexOf('\n');
            if (nl >= 0) {
                const QByteArray l = m_buffer.left(nl).trimmed();
                m_buffer.remove(0, nl + 1);
                m_scan = 0;
                return l;
            }
            if (m_buffer.size() > 4096 || !fill())
                return {};
        }
    }
    QByteArray command(const QByteArray& c)
    {
        m_socket->write(c + "\r\n");
        if (m_socket->bytesToWrite() > 0 && !waitFor([this](int ms) { return m_socket->waitForBytesWritten(ms); }))
            return {};
        return line();
    }

    NntpServer m_server;
    const std::atomic<bool>& m_cancelled;
    std::unique_ptr<QTcpSocket> m_socket;
    QByteArray m_buffer;
    qsizetype m_scan = 0;
    bool m_ready = false;
};

} // namespace

// --- The pool ------------------------------------------------------------------------

UsenetPool::UsenetPool(QList<NntpServer> servers, qint64 cacheBytes)
    : m_servers(std::move(servers))
    , m_cacheLimit(cacheBytes)
{
    std::vector<int> plan;  // a server for each connection
    for (int s = 0; s < m_servers.size(); ++s)
        for (int c = 0; c < m_servers[s].connections && int(plan.size()) < kMaxConnections; ++c)
            plan.push_back(s);
    m_alive = int(plan.size());
    if (plan.empty())
        m_lastError = QStringLiteral("no Usenet server to fetch from");
    for (const int s : plan)
        m_workers.emplace_back([this, s] { work(s); });
}

UsenetPool::~UsenetPool()
{
    cancel();
    for (std::thread& t : m_workers)
        t.join();
}

void UsenetPool::cancel()
{
    std::lock_guard lock(m_mutex);
    m_cancelled = true;
    m_wake.notify_all();
}

QString UsenetPool::lastError() const
{
    std::lock_guard lock(m_mutex);
    return m_lastError;
}

void UsenetPool::remember(const QString& id, const std::shared_ptr<Article>& a)
{
    m_cache.insert(id, a);
    m_lru.remove(id);
    m_lru.push_front(id);
    m_cacheBytes += a->part.data.size();
    while (m_cacheBytes > m_cacheLimit && m_lru.size() > 1) {
        const QString old = m_lru.back();
        m_lru.pop_back();
        if (auto it = m_cache.find(old); it != m_cache.end()) {
            m_cacheBytes -= (*it)->part.data.size();
            m_cache.erase(it);
        }
    }
}

UsenetPool::ArticlePtr UsenetPool::get(const QString& messageId)
{
    std::unique_lock lock(m_mutex);
    if (auto it = m_cache.constFind(messageId); it != m_cache.cend()) {
        m_lru.remove(messageId);
        m_lru.push_front(messageId);
        return *it;
    }
    if (m_alive == 0)
        return nullptr;
    JobPtr job = m_jobs.value(messageId);
    if (!job) {
        job = std::make_shared<Job>();
        job->id = messageId;
        job->result = std::make_shared<Article>();
        m_jobs.insert(messageId, job);
        m_queue.push_front(job);
    } else if (!job->urgent && !job->taken) {
        // Waited for now: to the front of the line.
        std::erase(m_queue, job);
        m_queue.push_front(job);
    }
    job->urgent = true;
    m_wake.notify_all();
    m_wake.wait(lock, [&] { return job->result->done || m_cancelled; });
    if (m_cancelled || !job->result->part.ok)
        return nullptr;
    return job->result;
}

void UsenetPool::prefetch(const QStringList& messageIds)
{
    std::lock_guard lock(m_mutex);
    if (m_alive == 0)
        return;
    for (const QString& id : messageIds) {
        if (m_cache.contains(id) || m_jobs.contains(id))
            continue;
        auto job = std::make_shared<Job>();
        job->id = id;
        job->result = std::make_shared<Article>();
        m_jobs.insert(id, job);
        m_queue.push_back(job);
    }
    m_wake.notify_all();
}

UsenetPool::JobPtr UsenetPool::takeJob(int server, std::unique_lock<std::mutex>& lock)
{
    for (;;) {
        if (m_cancelled)
            return nullptr;
        for (auto it = m_queue.begin(); it != m_queue.end(); ++it) {
            if (std::find((*it)->tried.begin(), (*it)->tried.end(), server) != (*it)->tried.end())
                continue;
            JobPtr job = *it;
            m_queue.erase(it);
            job->taken = true;
            return job;
        }
        m_wake.wait(lock);
    }
}

void UsenetPool::finish(const JobPtr& job, YencPart part, int server, bool missing)
{
    std::lock_guard lock(m_mutex);
    job->taken = false;
    if (!part.ok) {
        job->tried.push_back(server);
        // Another server may have it (or an undamaged copy).
        if (int(job->tried.size()) < m_servers.size()) {
            if (job->urgent)
                m_queue.push_front(job);
            else
                m_queue.push_back(job);
            m_wake.notify_all();
            return;
        }
        m_lastError = missing ? QStringLiteral("an article is no longer on the server") : part.error;
    }
    job->result->part = std::move(part);
    job->result->done = true;
    m_jobs.remove(job->id);
    if (job->result->part.ok)
        remember(job->id, job->result);
    m_wake.notify_all();
}

void UsenetPool::requeue(const JobPtr& job, const QString& error)
{
    std::lock_guard lock(m_mutex);
    m_lastError = error;
    job->taken = false;
    m_queue.push_front(job);
    m_wake.notify_all();
}

void UsenetPool::retire()
{
    std::lock_guard lock(m_mutex);
    if (--m_alive > 0)
        return;
    // No connection is left: everything waiting fails.
    for (const JobPtr& job : std::as_const(m_queue)) {
        job->result->part.error = m_lastError;
        job->result->done = true;
        m_jobs.remove(job->id);
    }
    m_queue.clear();
    m_wake.notify_all();
}

void UsenetPool::work(int server)
{
    NntpConnection connection(m_servers[server], m_cancelled);
    int failures = 0;
    for (;;) {
        JobPtr job;
        {
            std::unique_lock lock(m_mutex);
            job = takeJob(server, lock);
        }
        if (!job)
            return;
        if (!connection.connected()) {
            QString error;
            if (!connection.connect(&error)) {
                qCWarning(lcTransports).noquote() << "Usenet:" << error;
                // Back in line for the other connections; this one tries
                // again a little later, and gives up after three tries (a
                // server allowing fewer connections than the add-on said).
                requeue(job, error);
                if (++failures >= 3)
                    return retire();
                std::this_thread::sleep_for(std::chrono::milliseconds(500 * failures));
                continue;
            }
        }
        QByteArray body;
        QString error;
        switch (connection.body(job->id, &body, &error)) {
        case NntpConnection::Body::Ok: {
            YencPart part = decodeYenc(body);
            failures = 0;
            finish(job, std::move(part), server, false);
            break;
        }
        case NntpConnection::Body::Missing: {
            YencPart missing;
            missing.error = QStringLiteral("missing");
            finish(job, std::move(missing), server, true);
            break;
        }
        case NntpConnection::Body::Failed:
            // The connection broke: put the article back and reconnect.
            qCInfo(lcTransports).noquote() << "Usenet:" << error;
            requeue(job, error);
            if (++failures >= 3)
                return retire();
            break;
        }
    }
}

// --- One file ------------------------------------------------------------------------

UsenetFileReader::UsenetFileReader(std::shared_ptr<UsenetPool> pool, NzbFile file)
    : m_pool(std::move(pool))
    , m_file(std::move(file))
    , m_name(m_file.name)
{
}

bool UsenetFileReader::open()
{
    if (m_file.segments.isEmpty())
        return m_error = QStringLiteral("a post with no articles"), false;
    // The last article too: players read a file's end (an index) early.
    if (m_file.segments.size() > 1)
        m_pool->prefetch({m_file.segments.last().messageId});
    const auto first = m_pool->get(m_file.segments.first().messageId);
    if (!first) {
        m_error = m_pool->lastError();
        if (m_error.isEmpty())
            m_error = QStringLiteral("could not fetch the first article");
        return false;
    }
    if (first->part.begin != 0)
        return m_error = QStringLiteral("the first article is not the file's start"), false;
    m_size = first->part.fileSize;
    m_partSize = first->part.data.size();
    if (m_name.isEmpty())
        m_name = first->part.name;
    m_current = first;
    m_currentIndex = 0;
    return m_partSize > 0;
}

ByteReaderPtr UsenetFileReader::clone() const
{
    auto r = std::make_unique<UsenetFileReader>(m_pool, m_file);
    r->m_name = m_name;
    r->m_size = m_size;
    r->m_partSize = m_partSize;
    r->m_current = m_current;
    r->m_currentIndex = m_currentIndex;
    return r;
}

bool UsenetFileReader::seek(qint64 offset)
{
    if (offset < 0 || m_size < 0 || offset > m_size)
        return false;
    m_position = offset;
    return true;
}

UsenetPool::ArticlePtr UsenetFileReader::locate(qint64 offset, int* index)
{
    const int count = int(m_file.segments.size());
    // Posters cut every article to the same size; the guess is checked, and
    // moved on when a poster did not.
    int i = int(std::min<qint64>(offset / m_partSize, count - 1));
    if (m_current && m_currentIndex >= 0) {
        const qint64 b = m_current->part.begin;
        if (offset >= b && offset < b + m_current->part.data.size())
            return *index = m_currentIndex, m_current;
    }
    for (int tries = 0; tries < 16 && i >= 0 && i < count; ++tries) {
        const auto a = m_pool->get(m_file.segments[i].messageId);
        if (!a)
            return nullptr;
        const qint64 b = a->part.begin;
        if (offset < b)
            i -= int(std::max<qint64>(1, (b - offset) / m_partSize));
        else if (offset >= b + a->part.data.size())
            i += int(std::max<qint64>(1, (offset - b - a->part.data.size()) / m_partSize));
        else
            return *index = i, a;
    }
    m_error = QStringLiteral("could not find the article for a position in the file");
    return nullptr;
}

qint64 UsenetFileReader::read(char* data, qint64 maxBytes)
{
    if (m_size < 0)
        return -1;
    if (m_position >= m_size || maxBytes <= 0)
        return 0;
    int index = -1;
    const auto a = locate(m_position, &index);
    if (!a) {
        if (m_error.isEmpty())
            m_error = m_pool->cancelled() ? QStringLiteral("cancelled") : m_pool->lastError();
        return -1;
    }
    m_current = a;
    m_currentIndex = index;
    // Keep the connections busy with what comes next.
    const int ahead = std::max(4, m_pool->connections() * 2);
    if (index + ahead > m_prefetchedTo || index < m_lastIndex) {
        QStringList ids;
        for (int k = index + 1; k <= index + ahead && k < m_file.segments.size(); ++k)
            ids << m_file.segments[k].messageId;
        m_pool->prefetch(ids);
        m_prefetchedTo = index + ahead;
    }
    m_lastIndex = index;
    const qint64 into = m_position - a->part.begin;
    const qint64 n = std::min(maxBytes, a->part.data.size() - into);
    std::memcpy(data, a->part.data.constData() + into, size_t(n));
    m_position += n;
    return n;
}

} // namespace cj::packed
