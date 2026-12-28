#include "PackedTransport.h"

#include "Archives.h"
#include "Logging.h"
#include "Usenet.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <mpv/client.h>
#include <mpv/stream_cb.h>

#include <unordered_map>

namespace cj {

using namespace packed;

namespace {

const QString kScheme = QStringLiteral("cjpack");
constexpr qint64 kMaxNzbBytes = 32 * 1024 * 1024;

class LocalFileReader : public ByteReader
{
public:
    explicit LocalFileReader(const QString& path) : m_file(path) {}
    bool open() { return m_file.open(QIODevice::ReadOnly); }
    qint64 size() const override { return m_file.size(); }
    bool seek(qint64 offset) override { return m_file.seek(offset); }
    qint64 read(char* data, qint64 maxBytes) override
    {
        if (m_cancelled)
            return -1;
        return m_file.read(data, maxBytes);
    }
    void cancel() override { m_cancelled = true; }
    QString error() const override { return m_file.errorString(); }

private:
    QFile m_file;
    std::atomic<bool> m_cancelled{false};
};

QString nameOf(const QUrl& url)
{
    QString name = url.isLocalFile() ? QFileInfo(url.toLocalFile()).fileName() : url.fileName(QUrl::FullyDecoded);
    return name.isEmpty() ? url.host() : name;
}

} // namespace

// The readers of one play. A cancel reaches every one, also those a parallel
// index walk has open at that moment.
struct PackedTransport::OpenState
{
    std::mutex mutex;
    bool cancelled = false;
    std::vector<ByteReader*> readers;
    std::vector<std::weak_ptr<UsenetPool>> pools;

    void cancel()
    {
        std::lock_guard lock(mutex);
        cancelled = true;
        for (ByteReader* r : readers)
            r->cancel();
        for (auto& w : pools)
            if (auto p = w.lock())
                p->cancel();
    }
};

namespace {

// A reader that a cancel of its play reaches.
class GuardedReader : public ByteReader
{
public:
    GuardedReader(ByteReaderPtr inner, std::shared_ptr<PackedTransport::OpenState> state)
        : m_inner(std::move(inner)), m_state(std::move(state))
    {
        std::lock_guard lock(m_state->mutex);
        if (m_state->cancelled)
            m_inner->cancel();
        m_state->readers.push_back(m_inner.get());
    }
    ~GuardedReader() override
    {
        std::lock_guard lock(m_state->mutex);
        std::erase(m_state->readers, m_inner.get());
    }
    qint64 size() const override { return m_inner->size(); }
    bool seek(qint64 offset) override { return m_inner->seek(offset); }
    qint64 read(char* data, qint64 maxBytes) override { return m_inner->read(data, maxBytes); }
    void cancel() override { m_inner->cancel(); }
    QString error() const override { return m_inner->error(); }
    QByteArray contentType() const override { return m_inner->contentType(); }

private:
    ByteReaderPtr m_inner;
    std::shared_ptr<PackedTransport::OpenState> m_state;
};

// --- mpv's side -------------------------------------------------------------------

struct MpvStream
{
    ByteReaderPtr reader;
    std::mutex mutex;  // read and seek against close
};

// By cookie number: mpv may call cancel after close (see TorrentTransport).
struct StreamTable
{
    std::mutex mutex;
    std::uintptr_t next = 1;
    std::unordered_map<std::uintptr_t, std::shared_ptr<MpvStream>> streams;
};

StreamTable& table()
{
    static auto* t = new StreamTable;
    return *t;
}

std::shared_ptr<MpvStream> streamOf(void* cookie)
{
    StreamTable& t = table();
    std::lock_guard lock(t.mutex);
    const auto it = t.streams.find(reinterpret_cast<std::uintptr_t>(cookie));
    return it == t.streams.end() ? nullptr : it->second;
}

int64_t readFn(void* cookie, char* buf, uint64_t n)
{
    const auto s = streamOf(cookie);
    return s ? s->reader->read(buf, qint64(std::min<uint64_t>(n, 1u << 30))) : -1;
}

int64_t seekFn(void* cookie, int64_t offset)
{
    const auto s = streamOf(cookie);
    return s && s->reader->seek(offset) ? offset : int64_t(MPV_ERROR_GENERIC);
}

int64_t sizeFn(void* cookie)
{
    const auto s = streamOf(cookie);
    const qint64 size = s ? s->reader->size() : -1;
    return size >= 0 ? size : int64_t(MPV_ERROR_UNSUPPORTED);
}

void cancelFn(void* cookie)
{
    if (const auto s = streamOf(cookie))
        s->reader->cancel();
}

void closeFn(void* cookie)
{
    std::shared_ptr<MpvStream> s;
    {
        StreamTable& t = table();
        std::lock_guard lock(t.mutex);
        const auto it = t.streams.find(reinterpret_cast<std::uintptr_t>(cookie));
        if (it == t.streams.end())
            return;
        s = std::move(it->second);
        t.streams.erase(it);
    }
}

} // namespace

// --- The transport ---------------------------------------------------------------

PackedTransport::PackedTransport(WebOpener openWeb, QObject* parent)
    : QObject(parent)
    , m_openWeb(std::move(openWeb))
{
}

PackedTransport::~PackedTransport()
{
    abort();
}

bool PackedTransport::registerWith(mpv_handle* mpv)
{
    const int err = mpv_stream_cb_add_ro(mpv, kScheme.toLatin1().constData(), this, &PackedTransport::openCallback);
    if (err < 0)
        qCWarning(lcTransports) << "Could not add the cjpack:// protocol:" << mpv_error_string(err);
    return err >= 0;
}

QString PackedTransport::idOf(const QUrl& url)
{
    return url.scheme() == kScheme ? url.host() : QString();
}

PlayableSource PackedTransport::sourceFor(const PackPlan& plan, const QString& title)
{
    const QString origin = plan.toOrigin();
    PlayableSource s;
    s.url = plan.url();
    {
        std::lock_guard lock(m_mutex);
        m_plans.insert(idOf(s.url), plan);
    }
    s.kind = plan.kind == PackPlan::Kind::Usenet ? PlayableSource::Kind::Usenet : PlayableSource::Kind::Archive;
    s.title = title;
    s.origin = origin;
    return s;
}

std::optional<PlayableSource> PackedTransport::resolve(const QString& input)
{
    if (auto plan = PackPlan::fromOrigin(input))
        return sourceFor(*plan, {});
    // A local archive: its first volume, with the rest of its set beside it.
    QString path;
    if (input.startsWith(QLatin1String("file:")))
        path = QUrl(input).toLocalFile();
    else if (!input.contains(QLatin1String("://")))
        path = input;
    if (path.isEmpty())
        return std::nullopt;
    const QFileInfo info(path);
    static const QRegularExpression first(QStringLiteral(R"((\.part0*1\.rar|(?<!\.part\d)(?<!\.part\d\d)(?<!\.part\d\d\d)\.rar|\.zip|\.tar)$)"),
                                          QRegularExpression::CaseInsensitiveOption);
    if (!first.match(info.fileName()).hasMatch() || !info.isFile())
        return std::nullopt;
    PackPlan plan;
    plan.format = info.suffix().toLower();
    QList<Volume> candidates;
    const QDir dir = info.dir();
    const QString stem = info.completeBaseName().section(QLatin1Char('.'), 0, 0);
    for (const QFileInfo& f : dir.entryInfoList({stem + QStringLiteral(".*")}, QDir::Files, QDir::Name))
        if (archiveFormatOfName(f.fileName()) != ArchiveFormat::Unknown || f == info)
            candidates << Volume{f.fileName(), f.size(), {}};
    // The opened file first, so its set is the one kept.
    std::stable_partition(candidates.begin(), candidates.end(), [&](const Volume& v) { return v.name == info.fileName(); });
    for (const Volume& v : orderVolumes(candidates))
        plan.volumes.append({QUrl::fromLocalFile(dir.filePath(v.name)), v.size});
    if (plan.format == QLatin1String("tar") && plan.volumes.size() > 1)
        plan.volumes = {plan.volumes.first()};
    return sourceFor(plan, info.completeBaseName());
}

std::optional<PackPlan> PackedTransport::planFor(const QUrl& url) const
{
    std::lock_guard lock(m_mutex);
    const auto it = m_plans.constFind(idOf(url));
    return it == m_plans.cend() ? std::nullopt : std::optional<PackPlan>(*it);
}

std::shared_ptr<PackedTransport::OpenState> PackedTransport::stateFor(const QUrl& url)
{
    std::lock_guard lock(m_mutex);
    const QString id = idOf(url);
    auto state = m_states.value(id).lock();
    if (!state || state->cancelled) {
        state = std::make_shared<OpenState>();
        m_states.insert(id, state);
    }
    if (m_aborted || (idOf(m_current) != id && !m_current.isEmpty()))
        state->cancelled = true;
    return state;
}

void PackedTransport::setCurrent(const QUrl& url)
{
    std::vector<std::shared_ptr<OpenState>> stale;
    {
        std::lock_guard lock(m_mutex);
        m_current = url;
        const QString id = idOf(url);
        for (auto it = m_states.begin(); it != m_states.end();) {
            auto s = it->lock();
            if (!s) {
                it = m_states.erase(it);
                continue;
            }
            if (it.key() != id)
                stale.push_back(s);
            ++it;
        }
    }
    for (const auto& s : stale)
        s->cancel();
}

void PackedTransport::abort()
{
    std::vector<std::shared_ptr<OpenState>> all;
    {
        std::lock_guard lock(m_mutex);
        m_aborted = true;
        for (const auto& w : std::as_const(m_states))
            if (auto s = w.lock())
                all.push_back(s);
    }
    for (const auto& s : all)
        s->cancel();
}

ByteReaderPtr PackedTransport::openReader(const QUrl& url, QString* why)
{
    const auto plan = planFor(url);
    if (!plan)
        return *why = QStringLiteral("unknown packed file"), nullptr;
    PlaybackError kind = PlaybackError::LoadFailed;
    return openPlan(*plan, stateFor(url), why, &kind);
}

int PackedTransport::openCallback(void* self, char* uri, mpv_stream_cb_info* info)
{
    return static_cast<PackedTransport*>(self)->open(uri, info);
}

int PackedTransport::open(const char* uri, mpv_stream_cb_info* info)
{
    const QUrl url(QString::fromUtf8(uri));
    const auto plan = planFor(url);
    if (!plan)
        return MPV_ERROR_LOADING_FAILED;
    {
        StreamStatus status;
        status.phase = StreamPhase::FetchingMetadata;
        status.source = url;
        emit statusChanged(status);
    }
    QString why;
    PlaybackError kind = PlaybackError::LoadFailed;
    const auto state = stateFor(url);
    ByteReaderPtr reader = openPlan(*plan, state, &why, &kind);
    bool current = false;
    {
        std::lock_guard lock(m_mutex);
        current = idOf(m_current) == idOf(url) && !state->cancelled;
    }
    if (!reader) {
        qCWarning(lcTransports).noquote() << "Could not open the packed file:" << why;
        if (current)
            emit openFailed(kind, why, url);
        return kind == PlaybackError::UnsupportedFile ? MPV_ERROR_UNKNOWN_FORMAT : MPV_ERROR_LOADING_FAILED;
    }
    StreamStatus status;
    status.phase = StreamPhase::Ready;
    status.source = url;
    emit statusChanged(status);

    auto stream = std::make_shared<MpvStream>();
    stream->reader = std::move(reader);
    StreamTable& t = table();
    std::uintptr_t id = 0;
    {
        std::lock_guard lock(t.mutex);
        id = t.next++;
        t.streams.emplace(id, stream);
    }
    info->cookie = reinterpret_cast<void*>(id);
    info->read_fn = readFn;
    info->seek_fn = seekFn;
    info->size_fn = sizeFn;
    info->cancel_fn = cancelFn;
    info->close_fn = closeFn;
    return 0;
}

ByteReaderPtr PackedTransport::openPlan(const PackPlan& plan, const std::shared_ptr<OpenState>& state, QString* why,
                                        PlaybackError* kind)
{
    // A reader for a link (a web link through the opener, or a file here),
    // which a cancel of this play reaches.
    const WebOpener openWeb = m_openWeb;
    auto openLink = [openWeb, state](const QUrl& url) -> ByteReaderPtr {
        ByteReaderPtr r;
        if (url.isLocalFile()) {
            auto f = std::make_unique<LocalFileReader>(url.toLocalFile());
            if (f->open())
                r = std::move(f);
        } else if (openWeb) {
            r = openWeb(url);
        }
        return r ? std::make_unique<GuardedReader>(std::move(r), state) : nullptr;
    };

    if (plan.kind == PackPlan::Kind::Archive) {
        if (!isPlayableArchiveFormat(plan.format)) {
            *kind = PlaybackError::UnsupportedFile;
            *why = tr("%1 archives can't stream: their contents are compressed.").arg(plan.format.toUpper());
            return nullptr;
        }
        QList<Volume> volumes;
        for (const auto& [url, bytes] : plan.volumes)
            volumes << Volume{nameOf(url), bytes, [openLink, url = url] { return openLink(url); }};
        // Stremio lists the volumes in order. Names that make one set (a
        // local folder's, or links named like files) put them in order too;
        // links named otherwise (a service's ids) keep the add-on's order.
        if (volumes.size() > 1) {
            const QList<Volume> ordered = orderVolumes(volumes);
            if (ordered.size() == volumes.size())
                volumes = ordered;
        }
        const ArchiveIndex index = indexArchive(volumes);
        if (state->cancelled)
            return *why = tr("Cancelled."), nullptr;
        if (!index.error.isEmpty() && index.entries.isEmpty())
            return *why = tr("Could not read the archive: %1.").arg(index.error), nullptr;
        const int pick = pickEntry(index, plan.fileIdx, plan.mustInclude);
        if (pick < 0) {
            *kind = PlaybackError::UnsupportedFile;
            return *why = tr("The archive has no video in it."), nullptr;
        }
        QString reason;
        ByteReaderPtr r = openEntry(volumes, index.entries[pick], &reason);
        if (!r) {
            *kind = PlaybackError::UnsupportedFile;
            *why = reason;
        } else {
            qCInfo(lcTransports).noquote() << "Playing" << index.entries[pick].name << "from a"
                                           << formatName(index.format) << "archive of" << volumes.size() << "volumes";
        }
        return r;
    }

    // Usenet: the NZB first, from the add-on's link.
    ByteReaderPtr nzbReader = openLink(plan.nzb);
    if (!nzbReader)
        return *why = tr("Could not download the NZB file."), nullptr;
    QByteArray xml;
    {
        QByteArray chunk(256 * 1024, Qt::Uninitialized);
        for (;;) {
            const qint64 n = nzbReader->read(chunk.data(), chunk.size());
            if (n < 0)
                return *why = tr("Could not download the NZB file."), nullptr;
            if (n == 0)
                break;
            xml.append(chunk.constData(), n);
            if (xml.size() > kMaxNzbBytes)
                return *why = tr("The NZB file is too large."), nullptr;
        }
    }
    QString error;
    QList<NzbFile> files = parseNzb(xml, &error);
    if (files.isEmpty())
        return *why = tr("The NZB file is broken: %1.").arg(error), nullptr;
    QList<NntpServer> servers;
    for (const QString& s : plan.servers)
        if (auto server = parseServer(s))
            servers << *server;
    if (servers.isEmpty())
        return *why = tr("The add-on gave no Usenet server to download from."), nullptr;
    auto pool = std::make_shared<UsenetPool>(servers, m_usenetCache);
    {
        std::lock_guard lock(state->mutex);
        state->pools.push_back(pool);
        if (state->cancelled)
            pool->cancel();
    }
    // Names from the subjects; a post without one names itself in its
    // first article (fetched side by side).
    QStringList unnamed;
    for (const NzbFile& f : std::as_const(files))
        if (f.name.isEmpty())
            unnamed << f.segments.first().messageId;
    pool->prefetch(unnamed);
    for (NzbFile& f : files)
        if (f.name.isEmpty())
            if (const auto a = pool->get(f.segments.first().messageId))
                f.name = a->part.name;
    static const QRegularExpression extra(QStringLiteral(R"(\.(par2|sfv|nfo|nzb|txt|jpg|png|srr)$)"),
                                          QRegularExpression::CaseInsensitiveOption);
    files.removeIf([](const NzbFile& f) { return f.name.isEmpty() || extra.match(f.name).hasMatch(); });

    auto openPost = [pool, state](const NzbFile& f) -> ByteReaderPtr {
        auto r = std::make_unique<UsenetFileReader>(pool, f);
        if (!r->open())
            return nullptr;
        return std::make_unique<GuardedReader>(std::move(r), state);
    };

    // The largest archive set, against the largest video posted as is.
    QHash<QString, QList<int>> sets;
    for (int i = 0; i < files.size(); ++i)
        if (archiveFormatOfName(files[i].name) != ArchiveFormat::Unknown) {
            QString set = files[i].name.toLower();
            static const QRegularExpression suffix(QStringLiteral(R"((\.part\d+\.rar|\.r\d{2,3}|\.s\d{2}|\.rar|\.z\d{2,3}|\.zip|\.\d{3})$)"));
            set.remove(suffix);
            sets[set] << i;
        }
    QString bestSet;
    qint64 bestSetBytes = -1;
    for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
        qint64 bytes = 0;
        for (int i : it.value())
            bytes += files[i].bytes();
        if (bytes > bestSetBytes) {
            bestSetBytes = bytes;
            bestSet = it.key();
        }
    }
    int bestVideo = -1;
    for (int i = 0; i < files.size(); ++i)
        if (isVideoName(files[i].name) && (bestVideo < 0 || files[i].bytes() > files[bestVideo].bytes()))
            bestVideo = i;
    if (!plan.mustInclude.isEmpty()) {
        bool icase = false;
        const QRegularExpression re(jsRegexPattern(plan.mustInclude, &icase),
                                    icase ? QRegularExpression::CaseInsensitiveOption : QRegularExpression::NoPatternOption);
        for (int i = 0; i < files.size() && re.isValid(); ++i)
            if (isVideoName(files[i].name) && re.match(files[i].name).hasMatch()) {
                bestVideo = i;
                bestSetBytes = -1;  // the add-on named the file: take it as posted
                break;
            }
    }

    if (bestVideo >= 0 && files[bestVideo].bytes() >= bestSetBytes) {
        ByteReaderPtr r = openPost(files[bestVideo]);
        if (!r)
            return *why = tr("Could not download from Usenet: %1.").arg(pool->lastError()), nullptr;
        qCInfo(lcTransports).noquote() << "Playing" << files[bestVideo].name << "from Usenet over"
                                       << pool->connections() << "connections";
        return r;
    }
    if (bestSet.isEmpty()) {
        *kind = PlaybackError::UnsupportedFile;
        return *why = tr("The post has no video in it."), nullptr;
    }
    QList<Volume> volumes;
    for (int i : sets.value(bestSet)) {
        const NzbFile f = files[i];
        volumes << Volume{f.name, -1, [openPost, f] { return openPost(f); }};
    }
    // Volume 0 must come first for orderVolumes to keep the whole set.
    std::sort(volumes.begin(), volumes.end(), [](const Volume& a, const Volume& b) { return a.name < b.name; });
    volumes = orderVolumes(volumes);
    if (!isPlayableArchiveFormat(formatName(archiveFormatOfName(volumes.first().name)).toLower())) {
        *kind = PlaybackError::UnsupportedFile;
        return *why = tr("This post's archive can't stream."), nullptr;
    }
    const ArchiveIndex index = indexArchive(volumes, std::max(4, pool->connections()));
    if (state->cancelled)
        return *why = tr("Cancelled."), nullptr;
    if (index.entries.isEmpty())
        return *why = tr("Could not read the archive in the post: %1.").arg(index.error), nullptr;
    const int pick = pickEntry(index, plan.fileIdx, plan.mustInclude);
    if (pick < 0) {
        *kind = PlaybackError::UnsupportedFile;
        return *why = tr("The post has no video in it."), nullptr;
    }
    QString reason;
    ByteReaderPtr r = openEntry(volumes, index.entries[pick], &reason);
    if (!r) {
        *kind = PlaybackError::UnsupportedFile;
        *why = reason;
        return nullptr;
    }
    qCInfo(lcTransports).noquote() << "Playing" << index.entries[pick].name << "from a" << volumes.size()
                                   << "volume archive on Usenet over" << pool->connections() << "connections";
    return r;
}

} // namespace cj
