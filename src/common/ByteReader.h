#pragma once
// A file somewhere (a web link, a torrent's file, a file inside an archive, a
// Usenet post) read like a local file: blocking reads at a position the
// reader keeps, and seeks. The packed-file transport (src/packed) and the
// Cast media server read every kind of source through it.
//
// read() and seek() run on one worker thread at a time; cancel() may come
// from any thread and makes a waiting read() return -1 at once.

#include <QString>
#include <QtGlobal>

#include <memory>

namespace cj {

class ByteReader
{
public:
    virtual ~ByteReader() = default;

    // The file's length in bytes, or -1 while unknown.
    virtual qint64 size() const = 0;
    // Moves the read position. False when it cannot (outside the file, or a
    // source that only reads forward).
    virtual bool seek(qint64 offset) = 0;
    // Up to maxBytes at the position, which moves on. 0 at the end, -1 on an
    // error (see error()) or after cancel().
    virtual qint64 read(char* data, qint64 maxBytes) = 0;
    virtual void cancel() = 0;
    // What went wrong, in a few words for the log; empty when nothing did.
    virtual QString error() const { return {}; }
    // The MIME type the source gave, when it gave one.
    virtual QByteArray contentType() const { return {}; }
    // Another reader of the same file, at its start, when one is cheap to
    // make (no new index or handshake); nullptr otherwise. A Cast device
    // reads a file over several connections at once.
    virtual std::unique_ptr<ByteReader> clone() const { return nullptr; }

    // Reads exactly maxBytes unless the file ends first. -1 on an error.
    qint64 readFully(char* data, qint64 maxBytes)
    {
        qint64 done = 0;
        while (done < maxBytes) {
            const qint64 n = read(data + done, maxBytes - done);
            if (n < 0)
                return -1;
            if (n == 0)
                break;
            done += n;
        }
        return done;
    }
    // seek() then readFully().
    qint64 readAt(qint64 offset, char* data, qint64 maxBytes)
    {
        return seek(offset) ? readFully(data, maxBytes) : -1;
    }
};

using ByteReaderPtr = std::unique_ptr<ByteReader>;

} // namespace cj
