#include "CastServer.h"

#include "Logging.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QUdpSocket>

#include <chrono>

namespace cj::cast {

namespace {

constexpr qint64 kChunk = 256 * 1024;
constexpr qint64 kMaxQueued = 2 * 1024 * 1024;  // written but not sent yet
constexpr int kHeaderTimeoutMs = 10000;
constexpr int kStallMs = 60000;                   // the device stopped reading
constexpr qsizetype kMaxHeaderBytes = 16 * 1024;

QString newToken()
{
    quint32 words[4];
    QRandomGenerator::system()->fillRange(words);
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(words), sizeof words).toHex());
}

bool sameHost(const QHostAddress& a, const QHostAddress& b)
{
    bool okA = false, okB = false;
    const quint32 v4a = a.toIPv4Address(&okA), v4b = b.toIPv4Address(&okB);
    return okA && okB ? v4a == v4b : a.isEqual(b, QHostAddress::TolerantConversion);
}

QByteArray cors()
{
    return "Access-Control-Allow-Origin: *\r\n"
           "Access-Control-Allow-Headers: Range, Content-Type\r\n"
           "Access-Control-Expose-Headers: Content-Range, Content-Length, Accept-Ranges\r\n";
}

// Copies the bytes into the socket's buffer: the caller reuses its own.
bool writeAll(QTcpSocket& s, const char* data, qint64 size, const std::atomic<bool>& stopping)
{
    s.write(data, size);
    QElapsedTimer stall;
    stall.start();
    while (s.bytesToWrite() > kMaxQueued) {
        if (stopping.load() || s.state() != QAbstractSocket::ConnectedState)
            return false;
        if (s.waitForBytesWritten(200))
            stall.restart();
        else if (stall.elapsed() > kStallMs)
            return false;
    }
    return s.state() == QAbstractSocket::ConnectedState;
}

// Sends everything queued, then closes. (No event loop on these threads:
// what is not written before the socket goes away is lost.)
void finish(QTcpSocket& s)
{
    QElapsedTimer clock;
    clock.start();
    while (s.bytesToWrite() > 0 && s.state() == QAbstractSocket::ConnectedState && clock.elapsed() < kStallMs)
        s.waitForBytesWritten(200);
    s.disconnectFromHost();
    if (s.state() != QAbstractSocket::UnconnectedState)
        s.waitForDisconnected(1000);
}

void respondPlain(QTcpSocket& s, int status, const char* reason, const QByteArray& extra = {})
{
    s.write("HTTP/1.1 " + QByteArray::number(status) + ' ' + reason + "\r\nContent-Length: 0\r\n" + cors() + extra
            + "Connection: close\r\n\r\n");
    finish(s);
}

} // namespace

ByteReaderPtr CastServer::Entry::take()
{
    std::lock_guard lock(mutex);
    if (!idle.empty()) {
        ByteReaderPtr r = std::move(idle.back());
        idle.pop_back();
        return r;
    }
    return nullptr;
}

void CastServer::Entry::giveBack(ByteReaderPtr r)
{
    std::lock_guard lock(mutex);
    if (idle.size() < 3)
        idle.push_back(std::move(r));
}

CastServer::CastServer(QObject* parent)
    : QTcpServer(parent)
    , m_token(newToken())
    , m_stopping(std::make_shared<std::atomic<bool>>(false))
{
    setMaxPendingConnections(kMaxConnections);
}

CastServer::~CastServer()
{
    stop();
}

QHostAddress CastServer::localAddressFor(const QHostAddress& device)
{
    // A connected UDP socket sends nothing, but the system has picked the
    // route, and so the local address, by then.
    QUdpSocket probe;
    probe.connectToHost(device, 8009);
    probe.waitForConnected(1000);
    return probe.localAddress();
}

bool CastServer::start(const QHostAddress& device)
{
    stop();
    m_device = device;
    m_local = localAddressFor(device);
    if (m_local.isNull()) {
        qCWarning(lcTargets) << "Cast: no local address reaches the device";
        return false;
    }
    *m_stopping = false;
    if (!listen(m_local, 0)) {
        qCWarning(lcTargets) << "Cast: could not listen:" << errorString();
        return false;
    }
    qCInfo(lcTargets) << "Cast media server on port" << serverPort();
    return true;
}

void CastServer::stop()
{
    close();
    std::vector<std::thread> threads;
    {
        std::lock_guard lock(m_mutex);
        *m_stopping = true;
        m_stopping = std::make_shared<std::atomic<bool>>(false);
        for (ByteReader* r : m_active)
            r->cancel();
        threads.swap(m_threads);
    }
    for (std::thread& t : threads)
        t.join();
    clear();
}

void CastServer::clear()
{
    std::lock_guard lock(m_mutex);
    m_entries.clear();
    m_trees.clear();
    m_token = newToken();
}

QUrl CastServer::urlFor(const QString& path) const
{
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(m_local.toString());
    url.setPort(serverPort());
    url.setPath(QLatin1Char('/') + m_token + QLatin1Char('/') + path, QUrl::DecodedMode);
    return url;
}

QUrl CastServer::publish(const QString& name, const QByteArray& contentType, std::function<ByteReaderPtr()> open,
                         ByteReaderPtr first)
{
    auto e = std::make_shared<Entry>();
    e->contentType = contentType;
    e->open = std::move(open);
    if (first) {
        e->prototype = first->clone();
        e->idle.push_back(std::move(first));
    }
    std::lock_guard lock(m_mutex);
    m_entries.insert(name, e);
    return urlFor(name);
}

QUrl CastServer::publishText(const QString& name, const QByteArray& contentType, const QByteArray& body)
{
    auto e = std::make_shared<Entry>();
    e->contentType = contentType;
    e->text = body;
    std::lock_guard lock(m_mutex);
    m_entries.insert(name, e);
    return urlFor(name);
}

QUrl CastServer::publishTree(const QString& prefix, const QByteArray& contentType,
                             std::function<ByteReaderPtr(const QString&)> open, const QString& first)
{
    auto e = std::make_shared<Entry>();
    e->contentType = contentType;
    e->openTree = std::move(open);
    std::lock_guard lock(m_mutex);
    m_trees.insert(prefix, e);
    QUrl url = urlFor(prefix + QLatin1Char('/'));
    // `first` is the rest of the path with its query, as the origin wrote it.
    return QUrl(url.toString(QUrl::FullyEncoded) + first);
}

CastServer::EntryPtr CastServer::find(const QString& path, QString* rest) const
{
    std::lock_guard lock(m_mutex);
    const QString lead = QLatin1Char('/') + m_token + QLatin1Char('/');
    if (!path.startsWith(lead))
        return nullptr;
    const QString inside = path.mid(lead.size());
    const QString plain = QUrl::fromPercentEncoding(inside.section(QLatin1Char('?'), 0, 0).toUtf8());
    if (const auto it = m_entries.constFind(plain); it != m_entries.cend())
        return *it;
    const qsizetype slash = inside.indexOf(QLatin1Char('/'));
    if (slash > 0)
        if (const auto it = m_trees.constFind(inside.left(slash)); it != m_trees.cend()) {
            *rest = inside.mid(slash + 1);
            return *it;
        }
    return nullptr;
}

QByteArray CastServer::contentTypeFor(const QString& fileName)
{
    const QString ext = QFileInfo(fileName.section(QLatin1Char('?'), 0, 0)).suffix().toLower();
    static const QHash<QString, QByteArray> types{
        {QStringLiteral("mp4"), "video/mp4"},          {QStringLiteral("m4v"), "video/mp4"},
        {QStringLiteral("mov"), "video/mp4"},          {QStringLiteral("mkv"), "video/x-matroska"},
        {QStringLiteral("webm"), "video/webm"},        {QStringLiteral("ts"), "video/mp2t"},
        {QStringLiteral("m2ts"), "video/mp2t"},        {QStringLiteral("avi"), "video/x-msvideo"},
        {QStringLiteral("m3u8"), "application/x-mpegURL"}, {QStringLiteral("mpd"), "application/dash+xml"},
        {QStringLiteral("mp3"), "audio/mpeg"},         {QStringLiteral("m4a"), "audio/mp4"},
        {QStringLiteral("aac"), "audio/aac"},          {QStringLiteral("flac"), "audio/flac"},
        {QStringLiteral("ogg"), "audio/ogg"},          {QStringLiteral("opus"), "audio/ogg"},
        {QStringLiteral("vtt"), "text/vtt"},           {QStringLiteral("wav"), "audio/wav"},
    };
    return types.value(ext, "video/x-matroska");  // what video without a known type most often is
}

void CastServer::incomingConnection(qintptr descriptor)
{
    std::lock_guard lock(m_mutex);
    if (m_connections.load() >= kMaxConnections) {
        QTcpSocket refuse;
        refuse.setSocketDescriptor(descriptor);
        refuse.abort();
        return;
    }
    ++m_connections;
    // Threads that are done stay joinable until the next stop(); there are
    // at most a handful per item.
    m_threads.emplace_back([this, descriptor, stopping = m_stopping] {
        serve(descriptor, stopping);
        --m_connections;
    });
}

void CastServer::serve(qintptr descriptor, std::shared_ptr<std::atomic<bool>> stopping)
{
    QTcpSocket s;
    if (!s.setSocketDescriptor(descriptor))
        return;
    if (!sameHost(s.peerAddress(), m_device)) {
        qCWarning(lcTargets) << "Cast media server: refused a connection from another address";
        s.abort();
        return;
    }
    QByteArray head;
    QElapsedTimer clock;
    clock.start();
    while (!head.contains("\r\n\r\n")) {
        if (head.size() > kMaxHeaderBytes || clock.elapsed() > kHeaderTimeoutMs || stopping->load())
            return;
        if (s.bytesAvailable() == 0 && !s.waitForReadyRead(200)) {
            if (s.state() != QAbstractSocket::ConnectedState)
                return;
            continue;
        }
        head += s.readAll();
    }
    const QList<QByteArray> lines = head.left(head.indexOf("\r\n\r\n")).split('\n');
    const QList<QByteArray> request = lines.value(0).trimmed().split(' ');
    const QByteArray method = request.value(0);
    const QString path = QString::fromLatin1(request.value(1));
    QByteArray range;
    for (const QByteArray& l : lines)
        if (l.toLower().startsWith("range:"))
            range = l.mid(6).trimmed();

    if (method == "OPTIONS")
        return respondPlain(s, 204, "No Content");
    if (method != "GET" && method != "HEAD")
        return respondPlain(s, 405, "Method Not Allowed");
    QString rest;
    const EntryPtr entry = find(path, &rest);
    if (!entry)
        return respondPlain(s, 404, "Not Found");

    if (entry->open == nullptr && entry->openTree == nullptr) {
        QByteArray out = "HTTP/1.1 200 OK\r\nContent-Type: " + entry->contentType + "\r\nContent-Length: "
                       + QByteArray::number(entry->text.size()) + "\r\n" + cors() + "Connection: close\r\n\r\n";
        if (method == "GET")
            out += entry->text;
        writeAll(s, out.constData(), out.size(), *stopping);
        finish(s);
        return;
    }

    ByteReaderPtr reader = entry->openTree ? entry->openTree(rest) : entry->take();
    if (!reader && entry->open) {
        // Another reader of a file opened before is cheap to make (an
        // archive's index, a Usenet post's first article are known by
        // then); only the first one is opened from scratch.
        {
            std::lock_guard lock(entry->mutex);
            if (entry->prototype)
                reader = entry->prototype->clone();
        }
        if (!reader) {
            reader = entry->open();
            if (reader) {
                ByteReaderPtr copy = reader->clone();
                std::lock_guard lock(entry->mutex);
                if (!entry->prototype)
                    entry->prototype = std::move(copy);
            }
        }
    }
    if (!reader)
        return respondPlain(s, 502, "Bad Gateway");
    {
        std::lock_guard lock(m_mutex);
        if (stopping->load())
            reader->cancel();
        m_active.push_back(reader.get());
    }
    const auto unregister = [&] {
        std::lock_guard lock(m_mutex);
        std::erase(m_active, reader.get());
    };

    const qint64 size = reader->size();
    qint64 from = 0, to = size - 1;
    bool partial = false;
    if (!range.isEmpty() && size >= 0) {
        static const QRegularExpression one(QStringLiteral(R"(^bytes=(\d*)-(\d*)$)"));
        const auto m = one.match(QString::fromLatin1(range));
        if (!m.hasMatch() || (m.captured(1).isEmpty() && m.captured(2).isEmpty())) {
            unregister();
            return respondPlain(s, 416, "Range Not Satisfiable", "Content-Range: bytes */" + QByteArray::number(size) + "\r\n");
        }
        if (m.captured(1).isEmpty()) {  // the last N bytes
            from = std::max<qint64>(0, size - m.captured(2).toLongLong());
        } else {
            from = m.captured(1).toLongLong();
            if (!m.captured(2).isEmpty())
                to = std::min(to, m.captured(2).toLongLong());
        }
        if (from >= size || from > to) {
            unregister();
            return respondPlain(s, 416, "Range Not Satisfiable", "Content-Range: bytes */" + QByteArray::number(size) + "\r\n");
        }
        partial = true;
    }
    if (from > 0 && !reader->seek(from)) {
        unregister();
        return respondPlain(s, 500, "Internal Server Error");
    }
    QByteArray out = partial ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n";
    QByteArray type = reader->contentType();
    if (type.isEmpty() || type.startsWith("application/octet-stream"))
        type = entry->contentType;
    out += "Content-Type: " + type + "\r\n";
    if (size >= 0) {
        out += "Content-Length: " + QByteArray::number(to - from + 1) + "\r\nAccept-Ranges: bytes\r\n";
        if (partial)
            out += "Content-Range: bytes " + QByteArray::number(from) + '-' + QByteArray::number(to) + '/'
                 + QByteArray::number(size) + "\r\n";
    }
    out += cors() + "Connection: close\r\n\r\n";
    bool ok = writeAll(s, out.constData(), out.size(), *stopping);
    if (ok && method == "GET") {
        QByteArray chunk(kChunk, Qt::Uninitialized);
        qint64 left = size >= 0 ? to - from + 1 : std::numeric_limits<qint64>::max();
        while (left > 0 && !stopping->load()) {
            const qint64 n = reader->read(chunk.data(), std::min(left, kChunk));
            if (n <= 0) {
                ok = n == 0 && size < 0;
                break;
            }
            left -= n;
            if (!writeAll(s, chunk.constData(), n, *stopping)) {
                ok = false;
                break;
            }
        }
    }
    unregister();
    if (ok)
        finish(s);
    else
        s.abort();
    // A reader that served well can serve the next request of the same file.
    if (entry->open && !stopping->load())
        entry->giveBack(std::move(reader));
}

} // namespace cj::cast
