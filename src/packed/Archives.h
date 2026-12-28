#pragma once
// Files inside RAR, ZIP and TAR archives, read without unpacking them first.
//
// A video in an archive is almost always stored, not compressed (scene
// releases pack with "store"), so each of its bytes sits at a known place in
// one of the archive's volumes. The index below finds those places from the
// archive's own headers, and ArchiveFileReader turns a read at any position
// of the video into reads of the right volume: seeking is as fast as in the
// volumes themselves. What Stremio's server does, and its limits too:
// compressed RAR members cannot play (RAR's compression is under a licence
// that does not fit the GPL), compressed ZIP members play only when the app
// was built with zlib, and then without fast seeking.
//
// Every number comes from a file someone else made: each one is checked
// against the volume's size before it is used.

#include "ByteReader.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace cj::packed {

enum class ArchiveFormat { Unknown, Rar, Zip, Tar };

// The archive's format from its first bytes, or Unknown.
ArchiveFormat sniffArchive(const QByteArray& head);
// From a file name: "x.rar", "x.part01.rar", "x.r00", "x.zip", "x.z01",
// "x.tar"; Unknown otherwise.
ArchiveFormat archiveFormatOfName(const QString& name);
QString formatName(ArchiveFormat f);

// One volume of an archive: how to read it, and its size when known.
struct Volume
{
    QString name;                           // for the log and for sorting
    qint64 size = -1;                       // -1 = ask the reader
    std::function<ByteReaderPtr()> open;    // a new reader at offset 0; nullptr on failure
};

// Puts volumes in reading order: x.part1.rar before x.part2.rar, x.rar
// before x.r00, x.z01 ... before x.zip. Volumes of other sets stay out:
// only the set of `first` (or of the first name, when empty) is kept.
QList<Volume> orderVolumes(QList<Volume> volumes);

// Where some of a member's bytes are: `length` bytes at `offset` in volume
// `volume`.
struct Span
{
    int volume = 0;
    qint64 offset = 0;
    qint64 length = 0;
};

struct ArchiveEntry
{
    QString name;        // the path inside the archive, with '/'
    qint64 size = 0;     // unpacked
    bool stored = true;  // false: compressed
    bool deflated = false;  // ZIP's deflate (playable with zlib)
    bool encrypted = false;
    QList<Span> spans;   // in order; their lengths add up to the packed size
    qint64 packedSize() const;
};

struct ArchiveIndex
{
    ArchiveFormat format = ArchiveFormat::Unknown;
    QList<ArchiveEntry> entries;  // files only, in archive order
    QString error;                // why there is no index
};

// Reads the headers of every volume (the volumes' first bytes, and for ZIP
// the end of the last one) and lists the files. Volumes are read in
// parallel, at most `parallel` at a time.
ArchiveIndex indexArchive(const QList<Volume>& volumes, int parallel = 8);

// Each format on its own (tests).
ArchiveIndex indexRar(const QList<Volume>& volumes, int parallel = 8);
ArchiveIndex indexZip(const QList<Volume>& volumes);
ArchiveIndex indexTar(const QList<Volume>& volumes);

// The member to play: fileIdx (its index in entries) when given, else the
// first whose name matches mustInclude (a Stremio "/regex/flags" or a plain
// pattern), else the largest video. -1 when there is none.
int pickEntry(const ArchiveIndex& index, int fileIdx, const QString& mustInclude);
bool isVideoName(const QString& name);
// "/.mkv$|.mp4$/i" (JavaScript style) or a bare pattern, as a Qt pattern.
QString jsRegexPattern(const QString& text, bool* caseInsensitive);

// Reads one stored member as a file of its own. Opens the volumes it needs
// as reads reach them, keeps the last few open, and opens the next one ahead
// of a read near the end of a volume so crossing it does not wait.
class ArchiveFileReader : public ByteReader
{
public:
    ArchiveFileReader(QList<Volume> volumes, ArchiveEntry entry);
    ~ArchiveFileReader() override;

    qint64 size() const override { return m_entry.size; }
    bool seek(qint64 offset) override;
    qint64 read(char* data, qint64 maxBytes) override;
    void cancel() override;
    QString error() const override;
    ByteReaderPtr clone() const override { return std::make_unique<ArchiveFileReader>(m_volumes, m_entry); }

private:
    ByteReader* volumeAt(int volume, qint64 offset);
    void prepare(int volume, qint64 offset);  // opens ahead

    struct Open
    {
        int volume = -1;
        qint64 position = -1;  // where its next read is
        ByteReaderPtr reader;
    };

    QList<Volume> m_volumes;
    ArchiveEntry m_entry;
    std::vector<qint64> m_starts;  // each span's offset in the member
    qint64 m_position = 0;
    std::vector<Open> m_open;      // most recently used first
    mutable std::mutex m_mutex;    // guards m_open's readers for cancel()
    bool m_cancelled = false;
    QString m_error;
};

// Reads a deflated ZIP member by unpacking it as it goes. Seeking forward
// unpacks and drops; seeking back starts over. Only with zlib.
bool canInflate();
ByteReaderPtr openInflated(ByteReaderPtr packed, qint64 unpackedSize);

// The reader for any member: stored, or deflated (when zlib is here).
// nullptr with *why set when it cannot play.
ByteReaderPtr openEntry(const QList<Volume>& volumes, const ArchiveEntry& entry, QString* why);

} // namespace cj::packed
