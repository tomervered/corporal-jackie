#include "Archives.h"

#include "Logging.h"

#include <QRegularExpression>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>
#include <thread>

#ifdef CJ_HAVE_ZLIB
#include <zlib.h>
#endif

namespace cj::packed {

namespace {

constexpr int kMaxEntries = 100000;
constexpr int kMaxVolumes = 10000;
constexpr qint64 kHeaderBlock = 64 * 1024;  // read at once while walking headers
constexpr int kOpenReaders = 3;
constexpr qint64 kOpenAheadBytes = 4 * 1024 * 1024;

quint16 le16(const uchar* p) { return quint16(p[0] | (p[1] << 8)); }
quint32 le32(const uchar* p) { return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24); }
quint64 le64(const uchar* p) { return quint64(le32(p)) | (quint64(le32(p + 4)) << 32); }

// Reads a volume at scattered places, a block at a time, so walking headers
// that sit close together costs one read.
class HeaderWalker
{
public:
    explicit HeaderWalker(ByteReader& r) : m_reader(r) {}

    // `len` bytes at `offset`, or an empty array when the file is shorter.
    QByteArray at(qint64 offset, qint64 len)
    {
        if (len <= 0 || offset < 0)
            return {};
        if (offset >= m_blockStart && offset + len <= m_blockStart + m_block.size())
            return m_block.mid(offset - m_blockStart, len);
        const qint64 want = std::max(len, kHeaderBlock);
        QByteArray block(want, Qt::Uninitialized);
        const qint64 n = m_reader.readAt(offset, block.data(), want);
        if (n < 0) {
            m_failed = true;
            return {};
        }
        block.resize(n);
        m_block = block;
        m_blockStart = offset;
        return n >= len ? m_block.left(len) : QByteArray();
    }
    bool failed() const { return m_failed; }

private:
    ByteReader& m_reader;
    QByteArray m_block;
    qint64 m_blockStart = -1;
    bool m_failed = false;
};

// --- RAR ---------------------------------------------------------------------

const QByteArray kRar4Mark("Rar!\x1a\x07\x00", 7);
const QByteArray kRar5Mark("Rar!\x1a\x07\x01\x00", 8);

// One file header as found in one volume.
struct RarPart
{
    QString name;
    qint64 size = 0;
    bool stored = true;
    bool encrypted = false;
    bool directory = false;
    bool splitBefore = false;
    qint64 dataOffset = 0;
    qint64 packSize = 0;
};

struct RarVolume
{
    QList<RarPart> parts;
    QString error;
};

// RAR 5 numbers: 7 bits a byte, low first, at most 10 bytes.
bool vint(const uchar*& p, const uchar* end, quint64* out)
{
    quint64 v = 0;
    for (int shift = 0; shift < 70 && p < end; shift += 7) {
        const uchar b = *p++;
        v |= quint64(b & 0x7f) << shift;
        if (!(b & 0x80)) {
            *out = v;
            return true;
        }
    }
    return false;
}

bool fitsVolume(quint64 v, qint64 limit) { return v <= quint64(std::numeric_limits<qint64>::max() / 2) && (limit < 0 || qint64(v) <= limit); }

RarVolume parseRar4(ByteReader& r, qint64 volumeSize)
{
    RarVolume out;
    HeaderWalker w(r);
    qint64 pos = 7;
    for (int guard = 0; guard < kMaxEntries; ++guard) {
        if (volumeSize >= 0 && pos + 7 > volumeSize)
            break;
        const QByteArray base = w.at(pos, 7);
        if (base.size() < 7)
            break;  // the volume ends without an end block: allowed
        const auto* b = reinterpret_cast<const uchar*>(base.constData());
        const uchar type = b[2];
        const quint16 flags = le16(b + 3);
        const quint16 headSize = le16(b + 5);
        if (headSize < 7)
            return out.error = QStringLiteral("a broken RAR header"), out;
        if (type == 0x7b)
            break;  // end of archive
        const QByteArray head = w.at(pos, headSize);
        if (head.size() < headSize)
            return out.error = QStringLiteral("a RAR header past the end of the volume"), out;
        const auto* h = reinterpret_cast<const uchar*>(head.constData());
        quint64 addSize = (flags & 0x8000) && headSize >= 11 ? le32(h + 7) : 0;
        if (type == 0x73 && (flags & 0x0080))
            return out.error = QStringLiteral("the RAR archive has a password"), out;
        if (type == 0x74) {
            if (headSize < 32)
                return out.error = QStringLiteral("a broken RAR file header"), out;
            quint64 pack = le32(h + 7), unpacked = le32(h + 11);
            const uchar method = h[25];
            const quint16 nameSize = le16(h + 26);
            qint64 nameAt = 32;
            if (flags & 0x0100) {  // large file: 64-bit sizes
                if (headSize < 40)
                    return out.error = QStringLiteral("a broken RAR file header"), out;
                pack |= quint64(le32(h + 32)) << 32;
                unpacked |= quint64(le32(h + 36)) << 32;
                nameAt = 40;
            }
            if (nameAt + nameSize > headSize)
                return out.error = QStringLiteral("a broken RAR file name"), out;
            QByteArray rawName(head.constData() + nameAt, nameSize);
            // A Unicode name is "ascii\0encoded"; the part before the zero
            // is the name in plain characters.
            if (const qsizetype zero = rawName.indexOf('\0'); zero >= 0)
                rawName.truncate(zero);
            RarPart part;
            part.name = ((flags & 0x0200) ? QString::fromUtf8(rawName) : QString::fromLatin1(rawName))
                            .replace(QLatin1Char('\\'), QLatin1Char('/'));
            part.size = qint64(std::min<quint64>(unpacked, quint64(std::numeric_limits<qint64>::max())));
            part.stored = method == 0x30;
            part.encrypted = flags & 0x0004;
            part.directory = (flags & 0x00e0) == 0x00e0;
            part.splitBefore = flags & 0x0001;
            part.dataOffset = pos + headSize;
            if (!fitsVolume(pack, volumeSize < 0 ? -1 : volumeSize - part.dataOffset))
                return out.error = QStringLiteral("a RAR member larger than its volume"), out;
            part.packSize = qint64(pack);
            out.parts << part;
            addSize = pack;
        }
        if (!fitsVolume(addSize, -1))
            return out.error = QStringLiteral("a broken RAR header"), out;
        pos += headSize + qint64(addSize);
    }
    if (w.failed())
        out.error = r.error().isEmpty() ? QStringLiteral("could not read the volume") : r.error();
    return out;
}

RarVolume parseRar5(ByteReader& r, qint64 volumeSize)
{
    RarVolume out;
    HeaderWalker w(r);
    qint64 pos = 8;
    for (int guard = 0; guard < kMaxEntries; ++guard) {
        if (volumeSize >= 0 && pos + 6 > volumeSize)
            break;
        // CRC32, then the header's size as a number of up to 3 bytes (RAR 5
        // headers are at most 2 MB).
        const QByteArray lead = w.at(pos, 7);
        if (lead.size() < 6)
            break;
        const auto* p = reinterpret_cast<const uchar*>(lead.constData()) + 4;
        const uchar* sizeStart = p;
        quint64 headSize = 0;
        if (!vint(p, reinterpret_cast<const uchar*>(lead.constData()) + lead.size(), &headSize) || headSize == 0
            || headSize > 2 * 1024 * 1024)
            return out.error = QStringLiteral("a broken RAR 5 header"), out;
        const qint64 headStart = pos + 4 + (p - sizeStart);
        const QByteArray head = w.at(headStart, qint64(headSize));
        if (head.size() < qint64(headSize))
            return out.error = QStringLiteral("a RAR 5 header past the end of the volume"), out;
        const auto* h = reinterpret_cast<const uchar*>(head.constData());
        const uchar* end = h + head.size();
        quint64 type = 0, flags = 0, extraSize = 0, dataSize = 0;
        if (!vint(h, end, &type) || !vint(h, end, &flags))
            return out.error = QStringLiteral("a broken RAR 5 header"), out;
        if ((flags & 0x01) && !vint(h, end, &extraSize))
            return out.error = QStringLiteral("a broken RAR 5 header"), out;
        if ((flags & 0x02) && !vint(h, end, &dataSize))
            return out.error = QStringLiteral("a broken RAR 5 header"), out;
        if (extraSize > headSize || !fitsVolume(dataSize, -1))
            return out.error = QStringLiteral("a broken RAR 5 header"), out;
        const qint64 dataOffset = headStart + qint64(headSize);
        if (type == 4)
            return out.error = QStringLiteral("the RAR archive has a password"), out;
        if (type == 5)
            break;
        if (type == 2) {
            quint64 fileFlags = 0, unpacked = 0, attributes = 0, compression = 0, host = 0, nameSize = 0;
            if (!vint(h, end, &fileFlags) || !vint(h, end, &unpacked) || !vint(h, end, &attributes))
                return out.error = QStringLiteral("a broken RAR 5 file header"), out;
            if (fileFlags & 0x02) h += 4;  // modification time
            if (fileFlags & 0x04) h += 4;  // CRC32
            if (h > end || !vint(h, end, &compression) || !vint(h, end, &host) || !vint(h, end, &nameSize)
                || nameSize > quint64(end - h))
                return out.error = QStringLiteral("a broken RAR 5 file header"), out;
            RarPart part;
            part.name = QString::fromUtf8(reinterpret_cast<const char*>(h), qsizetype(nameSize));
            h += nameSize;
            part.size = (fileFlags & 0x08) ? -1 : qint64(std::min<quint64>(unpacked, quint64(std::numeric_limits<qint64>::max())));
            part.stored = ((compression >> 7) & 0x07) == 0;
            part.directory = fileFlags & 0x01;
            part.splitBefore = flags & 0x08;
            // The extra area: an encryption record (type 1) means a password.
            const uchar* extra = reinterpret_cast<const uchar*>(head.constData()) + head.size() - qsizetype(extraSize);
            while (extra < end) {
                quint64 recordSize = 0, recordType = 0;
                const uchar* recordStart = extra;
                if (!vint(extra, end, &recordSize) || recordSize > quint64(end - extra))
                    break;
                const uchar* next = extra + recordSize;
                if (vint(extra, next, &recordType) && recordType == 1)
                    part.encrypted = true;
                extra = next;
                if (extra <= recordStart)
                    break;
            }
            part.dataOffset = dataOffset;
            if (!fitsVolume(dataSize, volumeSize < 0 ? -1 : volumeSize - dataOffset))
                return out.error = QStringLiteral("a RAR member larger than its volume"), out;
            part.packSize = qint64(dataSize);
            out.parts << part;
        }
        pos = dataOffset + qint64(dataSize);
    }
    if (w.failed())
        out.error = r.error().isEmpty() ? QStringLiteral("could not read the volume") : r.error();
    return out;
}

RarVolume parseRarVolume(const Volume& v)
{
    ByteReaderPtr r = v.open ? v.open() : nullptr;
    if (!r)
        return {{}, QStringLiteral("could not open %1").arg(v.name)};
    const qint64 size = v.size >= 0 ? v.size : r->size();
    QByteArray mark(8, '\0');
    if (r->readAt(0, mark.data(), 8) < 7)
        return {{}, QStringLiteral("%1 is too short").arg(v.name)};
    if (mark == kRar5Mark)
        return parseRar5(*r, size);
    if (mark.startsWith(kRar4Mark))
        return parseRar4(*r, size);
    return {{}, QStringLiteral("%1 is not a RAR volume").arg(v.name)};
}

// --- ZIP ---------------------------------------------------------------------

// Reads across volumes: `len` bytes from `offset` in volume `volume`, going
// on at the start of the next volume.
class VolumeChain
{
public:
    explicit VolumeChain(const QList<Volume>& v) : m_volumes(v), m_readers(size_t(v.size())), m_sizes(size_t(v.size()), -2) {}

    qint64 sizeOf(int i)
    {
        if (i < 0 || i >= m_volumes.size())
            return -1;
        if (m_sizes[size_t(i)] == -2) {
            m_sizes[size_t(i)] = m_volumes[i].size;
            if (m_sizes[size_t(i)] < 0)
                if (ByteReader* r = reader(i))
                    m_sizes[size_t(i)] = r->size();
        }
        return m_sizes[size_t(i)];
    }
    ByteReader* reader(int i)
    {
        if (i < 0 || i >= m_volumes.size())
            return nullptr;
        if (!m_readers[size_t(i)] && m_volumes[i].open)
            m_readers[size_t(i)] = m_volumes[i].open();
        return m_readers[size_t(i)].get();
    }
    QByteArray read(int volume, qint64 offset, qint64 len)
    {
        QByteArray out;
        while (len > 0) {
            const qint64 size = sizeOf(volume);
            ByteReader* r = reader(volume);
            if (!r || size < 0)
                return {};
            if (offset >= size) {
                offset -= size;
                ++volume;
                continue;
            }
            const qint64 n = std::min(len, size - offset);
            QByteArray part(n, Qt::Uninitialized);
            if (r->readAt(offset, part.data(), n) != n)
                return {};
            out += part;
            len -= n;
            offset = 0;
            ++volume;
        }
        return out;
    }
    // Where a run of `len` bytes from (volume, offset) lies.
    QList<Span> spans(int volume, qint64 offset, qint64 len)
    {
        QList<Span> out;
        while (len > 0) {
            const qint64 size = sizeOf(volume);
            if (size < 0)
                return {};
            if (offset >= size) {
                offset -= size;
                ++volume;
                continue;
            }
            const qint64 n = std::min(len, size - offset);
            out << Span{volume, offset, n};
            len -= n;
            offset = 0;
            ++volume;
        }
        return out;
    }

private:
    const QList<Volume>& m_volumes;
    std::vector<ByteReaderPtr> m_readers;
    std::vector<qint64> m_sizes;
};

} // namespace

qint64 ArchiveEntry::packedSize() const
{
    qint64 total = 0;
    for (const Span& s : spans)
        total += s.length;
    return total;
}

ArchiveFormat sniffArchive(const QByteArray& head)
{
    if (head.startsWith(kRar4Mark) || head.startsWith(kRar5Mark))
        return ArchiveFormat::Rar;
    if (head.startsWith("PK\x03\x04") || head.startsWith("PK\x07\x08") || head.startsWith("PK\x05\x06"))
        return ArchiveFormat::Zip;
    if (head.size() >= 263 && head.mid(257, 5) == "ustar")
        return ArchiveFormat::Tar;
    return ArchiveFormat::Unknown;
}

ArchiveFormat archiveFormatOfName(const QString& name)
{
    static const QRegularExpression rar(QStringLiteral(R"(\.(rar|r\d{2,3}|s\d{2})$)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression zip(QStringLiteral(R"(\.(zip|z\d{2,3})$)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tar(QStringLiteral(R"(\.tar$)"), QRegularExpression::CaseInsensitiveOption);
    if (rar.match(name).hasMatch())
        return ArchiveFormat::Rar;
    if (zip.match(name).hasMatch())
        return ArchiveFormat::Zip;
    if (tar.match(name).hasMatch())
        return ArchiveFormat::Tar;
    return ArchiveFormat::Unknown;
}

QString formatName(ArchiveFormat f)
{
    switch (f) {
    case ArchiveFormat::Rar: return QStringLiteral("RAR");
    case ArchiveFormat::Zip: return QStringLiteral("ZIP");
    case ArchiveFormat::Tar: return QStringLiteral("TAR");
    case ArchiveFormat::Unknown: break;
    }
    return QStringLiteral("archive");
}

namespace {

struct VolumeKey
{
    QString set;  // the name without its volume number, lower case
    int order = 0;
};

VolumeKey volumeKey(const QString& fullName)
{
    const QString name = fullName.section(QLatin1Char('/'), -1).toLower();
    static const QRegularExpression part(QStringLiteral(R"(^(.*)\.part0*(\d+)\.rar$)"));
    static const QRegularExpression rarOld(QStringLiteral(R"(^(.*)\.([rs])(\d{2,3})$)"));
    static const QRegularExpression zipPart(QStringLiteral(R"(^(.*)\.z(\d{2,3})$)"));
    static const QRegularExpression numbered(QStringLiteral(R"(^(.*)\.(\d{3})$)"));
    if (auto m = part.match(name); m.hasMatch())
        return {m.captured(1) + QStringLiteral(".rar"), m.captured(2).toInt()};
    if (auto m = rarOld.match(name); m.hasMatch())
        return {m.captured(1) + QStringLiteral(".rar"), 1 + m.captured(3).toInt() + (m.captured(2) == QLatin1String("s") ? 100 : 0)};
    if (name.endsWith(QLatin1String(".rar")))
        return {name, 0};
    if (auto m = zipPart.match(name); m.hasMatch())
        return {m.captured(1) + QStringLiteral(".zip"), m.captured(2).toInt()};
    if (name.endsWith(QLatin1String(".zip")))
        return {name, 1 << 20};  // the last disk
    if (auto m = numbered.match(name); m.hasMatch())
        return {m.captured(1), m.captured(2).toInt()};
    return {name, 0};
}

} // namespace

QList<Volume> orderVolumes(QList<Volume> volumes)
{
    if (volumes.size() <= 1)
        return volumes;
    // The set is the first volume's: Stremio lists the first volume first.
    const QString set = volumeKey(volumes.first().name).set;
    QList<Volume> out;
    for (const Volume& v : volumes)
        if (volumeKey(v.name).set == set)
            out << v;
    std::stable_sort(out.begin(), out.end(), [](const Volume& a, const Volume& b) {
        return volumeKey(a.name).order < volumeKey(b.name).order;
    });
    return out;
}

ArchiveIndex indexRar(const QList<Volume>& volumes, int parallel)
{
    ArchiveIndex index;
    index.format = ArchiveFormat::Rar;
    if (volumes.isEmpty() || volumes.size() > kMaxVolumes)
        return index.error = QStringLiteral("no volumes"), index;
    // Every volume's headers, read side by side: over the network each is a
    // request (or a Usenet article) of its own.
    std::vector<RarVolume> parsed(size_t(volumes.size()));
    std::atomic<int> next{0};
    const int threads = std::clamp(parallel, 1, int(volumes.size()));
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            for (int i = next++; i < volumes.size(); i = next++)
                parsed[size_t(i)] = parseRarVolume(volumes[i]);
        });
    for (std::thread& t : pool)
        t.join();

    QHash<QString, int> open;  // name -> its entry, while it continues
    for (int v = 0; v < volumes.size(); ++v) {
        const RarVolume& vol = parsed[size_t(v)];
        if (!vol.error.isEmpty()) {
            // A missing later volume leaves the start playable: keep what
            // came before it.
            if (v == 0)
                return index.error = vol.error, index;
            qCWarning(lcTransports).noquote() << "RAR volume" << v << ":" << vol.error;
            break;
        }
        for (const RarPart& part : vol.parts) {
            if (part.directory)
                continue;
            if (part.splitBefore) {
                const auto it = open.constFind(part.name);
                if (it == open.cend())
                    continue;  // its start is in a volume we were not given
                index.entries[*it].spans << Span{v, part.dataOffset, part.packSize};
                continue;
            }
            if (index.entries.size() >= kMaxEntries)
                break;
            ArchiveEntry e;
            e.name = part.name;
            e.size = part.size >= 0 ? part.size : 0;
            e.stored = part.stored;
            e.encrypted = part.encrypted;
            e.spans << Span{v, part.dataOffset, part.packSize};
            open.insert(part.name, int(index.entries.size()));
            index.entries << e;
        }
    }
    if (index.entries.isEmpty())
        index.error = QStringLiteral("the RAR archive lists no files");
    return index;
}

ArchiveIndex indexZip(const QList<Volume>& volumes)
{
    ArchiveIndex index;
    index.format = ArchiveFormat::Zip;
    if (volumes.isEmpty() || volumes.size() > kMaxVolumes)
        return index.error = QStringLiteral("no volumes"), index;
    VolumeChain chain(volumes);
    const int last = int(volumes.size()) - 1;
    const qint64 lastSize = chain.sizeOf(last);
    if (lastSize < 22)
        return index.error = QStringLiteral("the ZIP file is too short"), index;
    // The end record is in the last 64 KB + 22 bytes (its comment is at most
    // 64 KB).
    const qint64 tailLen = std::min<qint64>(lastSize, 65557 + 20);
    const QByteArray tail = chain.read(last, lastSize - tailLen, tailLen);
    if (tail.size() != tailLen)
        return index.error = QStringLiteral("could not read the end of the ZIP file"), index;
    qsizetype eocd = -1;
    for (qsizetype i = tail.size() - 22; i >= 0; --i)
        if (tail.at(i) == 'P' && tail.mid(i, 4) == QByteArray("PK\x05\x06", 4)) {
            eocd = i;
            break;
        }
    if (eocd < 0)
        return index.error = QStringLiteral("no ZIP directory"), index;
    const auto* e = reinterpret_cast<const uchar*>(tail.constData()) + eocd;
    quint64 cdDisk = le16(e + 6), entries = le16(e + 10), cdSize = le32(e + 12), cdOffset = le32(e + 16);
    // ZIP64: the real numbers are in another record, found by the locator
    // just before this one.
    if ((entries == 0xffff || cdSize == 0xffffffff || cdOffset == 0xffffffff || cdDisk == 0xffff) && eocd >= 20
        && tail.mid(eocd - 20, 4) == QByteArray("PK\x06\x07", 4)) {
        const auto* loc = e - 20;
        const quint32 recDisk = le32(loc + 4);
        const quint64 recOffset = le64(loc + 8);
        if (recDisk >= quint32(volumes.size()) || !fitsVolume(recOffset, -1))
            return index.error = QStringLiteral("a broken ZIP64 record"), index;
        const QByteArray rec = chain.read(int(recDisk), qint64(recOffset), 56);
        if (rec.size() != 56 || !rec.startsWith(QByteArray("PK\x06\x06", 4)))
            return index.error = QStringLiteral("a broken ZIP64 record"), index;
        const auto* r = reinterpret_cast<const uchar*>(rec.constData());
        cdDisk = le32(r + 20);
        entries = le64(r + 32);
        cdSize = le64(r + 40);
        cdOffset = le64(r + 48);
    }
    if (cdDisk >= quint64(volumes.size()) || cdSize > 256u * 1024 * 1024 || !fitsVolume(cdOffset, -1))
        return index.error = QStringLiteral("a broken ZIP directory"), index;
    const QByteArray cd = chain.read(int(cdDisk), qint64(cdOffset), qint64(cdSize));
    if (cd.size() != qint64(cdSize))
        return index.error = QStringLiteral("could not read the ZIP directory"), index;
    const auto* p = reinterpret_cast<const uchar*>(cd.constData());
    const uchar* end = p + cd.size();
    for (quint64 n = 0; n < entries && n < quint64(kMaxEntries); ++n) {
        if (end - p < 46 || le32(p) != 0x02014b50)
            return index.error = QStringLiteral("a broken ZIP directory entry"), index;
        const quint16 flags = le16(p + 8), method = le16(p + 10);
        quint64 comp = le32(p + 20), unpacked = le32(p + 24);
        const quint16 nameLen = le16(p + 28), extraLen = le16(p + 30), commentLen = le16(p + 32);
        quint64 disk = le16(p + 34);
        quint64 local = le32(p + 42);
        if (end - p < 46 + nameLen + extraLen + commentLen)
            return index.error = QStringLiteral("a broken ZIP directory entry"), index;
        const QString name = QString::fromUtf8(reinterpret_cast<const char*>(p + 46), nameLen);
        // The ZIP64 extra field holds the values that were too big, in order.
        for (const uchar* x = p + 46 + nameLen; x + 4 <= p + 46 + nameLen + extraLen;) {
            const quint16 id = le16(x), len = le16(x + 2);
            const uchar* data = x + 4;
            if (data + len > p + 46 + nameLen + extraLen)
                break;
            if (id == 0x0001) {
                const uchar* f = data;
                const uchar* fEnd = data + len;
                if (unpacked == 0xffffffff && f + 8 <= fEnd) { unpacked = le64(f); f += 8; }
                if (comp == 0xffffffff && f + 8 <= fEnd) { comp = le64(f); f += 8; }
                if (local == 0xffffffff && f + 8 <= fEnd) { local = le64(f); f += 8; }
                if (disk == 0xffff && f + 4 <= fEnd) { disk = le32(f); f += 4; }
            }
            x = data + len;
        }
        p += 46 + nameLen + extraLen + commentLen;
        if (name.endsWith(QLatin1Char('/')))
            continue;
        if (disk >= quint64(volumes.size()) || !fitsVolume(local, -1) || !fitsVolume(comp, -1) || !fitsVolume(unpacked, -1))
            return index.error = QStringLiteral("a broken ZIP directory entry"), index;
        ArchiveEntry entry;
        entry.name = name;
        entry.size = qint64(unpacked);
        entry.stored = method == 0;
        entry.deflated = method == 8;
        entry.encrypted = flags & 0x0001;
        // The data starts after the member's own local header, whose name
        // and extra field may differ in length from the directory's.
        const QByteArray localHead = chain.read(int(disk), qint64(local), 30);
        if (localHead.size() != 30 || le32(reinterpret_cast<const uchar*>(localHead.constData())) != 0x04034b50)
            return index.error = QStringLiteral("a broken ZIP member header"), index;
        const auto* lh = reinterpret_cast<const uchar*>(localHead.constData());
        const qint64 dataAt = qint64(local) + 30 + le16(lh + 26) + le16(lh + 28);
        entry.spans = chain.spans(int(disk), dataAt, qint64(comp));
        if (entry.spans.isEmpty() && comp > 0)
            return index.error = QStringLiteral("a ZIP member past the end of the archive"), index;
        index.entries << entry;
    }
    if (index.entries.isEmpty())
        index.error = QStringLiteral("the ZIP file lists no files");
    return index;
}

namespace {

qint64 tarNumber(const char* field, int len)
{
    const auto* u = reinterpret_cast<const uchar*>(field);
    if (u[0] & 0x80) {  // base-256, for sizes past 8 GB
        quint64 v = u[0] & 0x7f;
        for (int i = 1; i < len; ++i) {
            if (v > (std::numeric_limits<quint64>::max() >> 9))
                return -1;
            v = (v << 8) | u[i];
        }
        return fitsVolume(v, -1) ? qint64(v) : -1;
    }
    qint64 v = 0;
    for (int i = 0; i < len && field[i]; ++i) {
        if (field[i] == ' ')
            continue;
        if (field[i] < '0' || field[i] > '7' || v > (std::numeric_limits<qint64>::max() >> 4))
            return -1;
        v = v * 8 + (field[i] - '0');
    }
    return v;
}

} // namespace

ArchiveIndex indexTar(const QList<Volume>& volumes)
{
    ArchiveIndex index;
    index.format = ArchiveFormat::Tar;
    if (volumes.isEmpty())
        return index.error = QStringLiteral("no volumes"), index;
    ByteReaderPtr r = volumes.first().open ? volumes.first().open() : nullptr;
    if (!r)
        return index.error = QStringLiteral("could not open the TAR file"), index;
    const qint64 size = volumes.first().size >= 0 ? volumes.first().size : r->size();
    HeaderWalker w(*r);
    qint64 pos = 0;
    QString longName;
    qint64 paxSize = -1;
    for (int guard = 0; guard < kMaxEntries * 2; ++guard) {
        const QByteArray h = w.at(pos, 512);
        if (h.size() < 512 || h.count('\0') == 512)
            break;
        const char type = h.at(156);
        qint64 len = tarNumber(h.constData() + 124, 12);
        if (len < 0 || (size >= 0 && pos + 512 + len > size))
            return index.error = QStringLiteral("a broken TAR header"), index;
        const qint64 data = pos + 512;
        const qint64 next = data + ((len + 511) / 512) * 512;
        if (type == 'L' || type == 'x') {
            const QByteArray body = len <= 1024 * 1024 ? w.at(data, len) : QByteArray();
            if (type == 'L') {
                longName = QString::fromUtf8(body).section(QLatin1Char('\0'), 0, 0);
            } else {
                // "len key=value\n" records
                for (const QByteArray& line : body.split('\n')) {
                    const qsizetype sp = line.indexOf(' '), eq = line.indexOf('=');
                    if (sp < 0 || eq < sp)
                        continue;
                    const QByteArray key = line.mid(sp + 1, eq - sp - 1);
                    if (key == "path")
                        longName = QString::fromUtf8(line.mid(eq + 1));
                    else if (key == "size")
                        paxSize = line.mid(eq + 1).toLongLong();
                }
            }
            pos = next;
            continue;
        }
        if (type == '0' || type == '\0' || type == '7') {
            if (paxSize >= 0) {
                len = paxSize;
                if (size >= 0 && data + len > size)
                    return index.error = QStringLiteral("a broken TAR header"), index;
            }
            QString name = longName;
            if (name.isEmpty()) {
                name = QString::fromUtf8(h.constData(), qsizetype(strnlen(h.constData(), 100)));
                if (h.mid(257, 5) == "ustar") {
                    const QString prefix = QString::fromUtf8(h.constData() + 345, qsizetype(strnlen(h.constData() + 345, 155)));
                    if (!prefix.isEmpty())
                        name = prefix + QLatin1Char('/') + name;
                }
            }
            ArchiveEntry e;
            e.name = name;
            e.size = len;
            e.spans << Span{0, data, len};
            index.entries << e;
            pos = data + ((len + 511) / 512) * 512;
        } else {
            pos = next;
        }
        longName.clear();
        paxSize = -1;
        if (index.entries.size() >= kMaxEntries)
            break;
    }
    if (w.failed())
        return index.error = QStringLiteral("could not read the TAR file"), index;
    if (index.entries.isEmpty())
        index.error = QStringLiteral("the TAR file lists no files");
    return index;
}

ArchiveIndex indexArchive(const QList<Volume>& volumes, int parallel)
{
    if (volumes.isEmpty())
        return {ArchiveFormat::Unknown, {}, QStringLiteral("no volumes")};
    // The name says which; when it does not, the first bytes do.
    ArchiveFormat f = archiveFormatOfName(volumes.first().name);
    if (f == ArchiveFormat::Unknown) {
        if (ByteReaderPtr r = volumes.first().open ? volumes.first().open() : nullptr) {
            QByteArray head(512, '\0');
            const qint64 n = r->readFully(head.data(), head.size());
            head.resize(std::max<qint64>(0, n));
            f = sniffArchive(head);
        }
    }
    switch (f) {
    case ArchiveFormat::Rar: return indexRar(volumes, parallel);
    case ArchiveFormat::Zip: return indexZip(volumes);
    case ArchiveFormat::Tar: return indexTar(volumes);
    case ArchiveFormat::Unknown: break;
    }
    return {ArchiveFormat::Unknown, {}, QStringLiteral("not a RAR, ZIP or TAR archive")};
}

bool isVideoName(const QString& name)
{
    static const QRegularExpression video(
        QStringLiteral(R"(\.(mkv|mp4|m4v|avi|mov|wmv|ts|m2ts|mts|webm|mpg|mpeg|flv|vob|ogv|3gp|divx|hevc)$)"),
        QRegularExpression::CaseInsensitiveOption);
    return video.match(name).hasMatch();
}

QString jsRegexPattern(const QString& text, bool* caseInsensitive)
{
    *caseInsensitive = false;
    const qsizetype close = text.lastIndexOf(QLatin1Char('/'));
    if (text.startsWith(QLatin1Char('/')) && close > 0) {
        *caseInsensitive = text.mid(close + 1).contains(QLatin1Char('i'));
        return text.mid(1, close - 1);
    }
    return text;
}

int pickEntry(const ArchiveIndex& index, int fileIdx, const QString& mustInclude)
{
    if (fileIdx >= 0 && fileIdx < index.entries.size())
        return fileIdx;
    if (!mustInclude.isEmpty()) {
        bool icase = false;
        const QRegularExpression re(jsRegexPattern(mustInclude, &icase),
                                    icase ? QRegularExpression::CaseInsensitiveOption : QRegularExpression::NoPatternOption);
        if (re.isValid()) {
            int best = -1;
            for (int i = 0; i < index.entries.size(); ++i)
                if (re.match(index.entries[i].name).hasMatch()
                    && (best < 0 || index.entries[i].size > index.entries[best].size))
                    best = i;
            if (best >= 0)
                return best;
        }
    }
    int best = -1;
    for (int i = 0; i < index.entries.size(); ++i) {
        const ArchiveEntry& e = index.entries[i];
        if (isVideoName(e.name) && (best < 0 || e.size > index.entries[best].size))
            best = i;
    }
    return best;
}

// --- Reading a member ----------------------------------------------------------

ArchiveFileReader::ArchiveFileReader(QList<Volume> volumes, ArchiveEntry entry)
    : m_volumes(std::move(volumes))
    , m_entry(std::move(entry))
{
    qint64 at = 0;
    for (const Span& s : m_entry.spans) {
        m_starts.push_back(at);
        at += s.length;
    }
}

ArchiveFileReader::~ArchiveFileReader() = default;

bool ArchiveFileReader::seek(qint64 offset)
{
    if (offset < 0 || offset > m_entry.size)
        return false;
    m_position = offset;
    return true;
}

void ArchiveFileReader::cancel()
{
    std::lock_guard lock(m_mutex);
    m_cancelled = true;
    for (Open& o : m_open)
        if (o.reader)
            o.reader->cancel();
}

QString ArchiveFileReader::error() const
{
    std::lock_guard lock(m_mutex);
    return m_error;
}

ByteReader* ArchiveFileReader::volumeAt(int volume, qint64 offset)
{
    for (size_t i = 0; i < m_open.size(); ++i) {
        if (m_open[i].volume != volume)
            continue;
        if (i > 0) {
            std::lock_guard lock(m_mutex);
            std::rotate(m_open.begin(), m_open.begin() + qsizetype(i), m_open.begin() + qsizetype(i) + 1);
        }
        Open& o = m_open.front();
        if (o.position != offset) {
            if (!o.reader->seek(offset))
                return nullptr;
            o.position = offset;
        }
        return o.reader.get();
    }
    if (volume < 0 || volume >= m_volumes.size() || !m_volumes[volume].open)
        return nullptr;
    ByteReaderPtr r = m_volumes[volume].open();
    if (!r || !r->seek(offset))
        return nullptr;
    ByteReaderPtr dropped;
    {
        std::lock_guard lock(m_mutex);
        if (m_cancelled)
            r->cancel();
        m_open.insert(m_open.begin(), Open{volume, offset, std::move(r)});
        if (int(m_open.size()) > kOpenReaders) {
            dropped = std::move(m_open.back().reader);
            m_open.pop_back();
        }
    }
    return m_open.front().reader.get();
}

void ArchiveFileReader::prepare(int volume, qint64 offset)
{
    for (const Open& o : m_open)
        if (o.volume == volume)
            return;
    // Opening (and seeking) starts the next volume's transfer; the current
    // stays first in line.
    if (volumeAt(volume, offset) && m_open.size() > 1) {
        std::lock_guard lock(m_mutex);
        std::swap(m_open[0], m_open[1]);
    }
}

qint64 ArchiveFileReader::read(char* data, qint64 maxBytes)
{
    {
        std::lock_guard lock(m_mutex);
        if (m_cancelled)
            return -1;
    }
    if (m_position >= m_entry.size || maxBytes <= 0)
        return 0;
    const auto it = std::upper_bound(m_starts.begin(), m_starts.end(), m_position);
    if (it == m_starts.begin())
        return -1;
    const size_t k = size_t(it - m_starts.begin()) - 1;
    const Span& span = m_entry.spans[qsizetype(k)];
    const qint64 into = m_position - m_starts[k];
    if (into >= span.length) {
        std::lock_guard lock(m_mutex);
        m_error = QStringLiteral("a volume of the archive is missing");
        return -1;
    }
    ByteReader* r = volumeAt(span.volume, span.offset + into);
    if (!r) {
        std::lock_guard lock(m_mutex);
        if (m_error.isEmpty())
            m_error = QStringLiteral("could not open %1").arg(m_volumes.value(span.volume).name);
        return -1;
    }
    const qint64 want = std::min({maxBytes, span.length - into, m_entry.size - m_position});
    const qint64 n = r->read(data, want);
    if (n <= 0) {
        std::lock_guard lock(m_mutex);
        if (m_error.isEmpty())
            m_error = n == 0 ? QStringLiteral("a volume ends before its member does") : r->error();
        return -1;
    }
    m_open.front().position += n;
    m_position += n;
    // Close to this volume's end: get the next one going.
    if (span.length - (into + n) < kOpenAheadBytes && k + 1 < m_starts.size()) {
        const Span& following = m_entry.spans[qsizetype(k + 1)];
        if (following.volume != span.volume)
            prepare(following.volume, following.offset);
    }
    return n;
}

// --- Deflate -------------------------------------------------------------------

#ifdef CJ_HAVE_ZLIB
namespace {

class InflateReader : public ByteReader
{
public:
    InflateReader(ByteReaderPtr packed, qint64 size) : m_packed(std::move(packed)), m_size(size), m_in(256 * 1024, '\0')
    {
        restart();
    }
    ~InflateReader() override { inflateEnd(&m_z); }

    qint64 size() const override { return m_size; }
    bool seek(qint64 offset) override
    {
        if (offset < 0 || offset > m_size)
            return false;
        if (offset < m_position && !restart())
            return false;
        // Forward: unpack and drop.
        QByteArray scratch(256 * 1024, Qt::Uninitialized);
        while (m_position < offset) {
            const qint64 n = read(scratch.data(), std::min<qint64>(scratch.size(), offset - m_position));
            if (n <= 0)
                return false;
        }
        return true;
    }
    qint64 read(char* data, qint64 maxBytes) override
    {
        if (m_position >= m_size)
            return 0;
        m_z.next_out = reinterpret_cast<Bytef*>(data);
        m_z.avail_out = uInt(std::min<qint64>(maxBytes, 1 << 30));
        while (m_z.avail_out == uInt(std::min<qint64>(maxBytes, 1 << 30))) {
            if (m_z.avail_in == 0) {
                const qint64 n = m_packed->read(m_in.data(), m_in.size());
                if (n < 0)
                    return m_error = m_packed->error(), -1;
                if (n == 0)
                    return m_error = QStringLiteral("the packed data ends early"), -1;
                m_z.next_in = reinterpret_cast<Bytef*>(m_in.data());
                m_z.avail_in = uInt(n);
            }
            const int rc = inflate(&m_z, Z_NO_FLUSH);
            if (rc == Z_STREAM_END)
                break;
            if (rc != Z_OK && rc != Z_BUF_ERROR)
                return m_error = QStringLiteral("broken deflate data"), -1;
        }
        const qint64 n = qint64(std::min<qint64>(maxBytes, 1 << 30)) - m_z.avail_out;
        m_position += n;
        return n;
    }
    void cancel() override { m_packed->cancel(); }
    QString error() const override { return m_error; }

private:
    bool restart()
    {
        if (m_started)
            inflateEnd(&m_z);
        std::memset(&m_z, 0, sizeof m_z);
        m_started = inflateInit2(&m_z, -15) == Z_OK;
        m_position = 0;
        return m_started && m_packed->seek(0);
    }

    ByteReaderPtr m_packed;
    qint64 m_size;
    QByteArray m_in;
    z_stream m_z{};
    bool m_started = false;
    qint64 m_position = 0;
    QString m_error;
};

} // namespace

bool canInflate() { return true; }
ByteReaderPtr openInflated(ByteReaderPtr packed, qint64 unpackedSize)
{
    return std::make_unique<InflateReader>(std::move(packed), unpackedSize);
}
#else
bool canInflate() { return false; }
ByteReaderPtr openInflated(ByteReaderPtr, qint64) { return nullptr; }
#endif

ByteReaderPtr openEntry(const QList<Volume>& volumes, const ArchiveEntry& entry, QString* why)
{
    if (entry.encrypted)
        return *why = QStringLiteral("%1 has a password").arg(entry.name), nullptr;
    if (entry.stored)
        return std::make_unique<ArchiveFileReader>(volumes, entry);
    if (entry.deflated && canInflate()) {
        ArchiveEntry packed = entry;
        packed.size = entry.packedSize();
        return openInflated(std::make_unique<ArchiveFileReader>(volumes, packed), entry.size);
    }
    *why = QStringLiteral("%1 is compressed inside the archive, and only stored (not compressed) videos can stream")
               .arg(entry.name);
    return nullptr;
}

} // namespace cj::packed
