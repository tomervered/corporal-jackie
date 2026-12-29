#pragma once
// Writes small archives for tests: RAR 4 and RAR 5 (stored members, split
// over volumes, the way scene releases pack video), ZIP (stored or deflated)
// and TAR. Only what the readers in src/packed need; the RAR ones were
// checked against unar and 7-Zip, which list and extract them.

#include "Usenet.h"

#include <QByteArray>
#include <QList>
#include <QString>

#ifdef CJ_HAVE_ZLIB
#include <zlib.h>
#endif
#include <cstring>

namespace cj::test {

struct Member
{
    Member(QString n, QByteArray d, bool c = false) : name(std::move(n)), data(std::move(d)), compressed(c) {}
    QString name;
    QByteArray data;
    bool compressed = false;  // RAR: mark as compressed (method 3); ZIP: deflate
};

inline void putLe(QByteArray& out, quint64 v, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        out.append(char((v >> (8 * i)) & 0xff));
}

inline QByteArray vint(quint64 v)
{
    QByteArray out;
    do {
        uchar b = v & 0x7f;
        v >>= 7;
        if (v)
            b |= 0x80;
        out.append(char(b));
    } while (v);
    return out;
}

inline quint32 crc(const QByteArray& b) { return packed::crc32(b.constData(), b.size()); }

// RAR 5: each member's data split evenly over `volumes` volumes (the small
// members go whole into the first one).
inline QList<QByteArray> rar5(const QList<Member>& members, int volumes, bool password = false)
{
    auto block = [](const QByteArray& body) {  // body = type, flags, ...
        QByteArray sized = vint(quint64(body.size())) + body;
        QByteArray out;
        putLe(out, crc(sized), 4);
        return out + sized;
    };
    QList<QByteArray> out;
    const Member& big = members.last();
    const qint64 chunk = (big.data.size() + volumes - 1) / volumes;
    for (int v = 0; v < volumes; ++v) {
        QByteArray vol("Rar!\x1a\x07\x01\x00", 8);
        if (password) {
            QByteArray enc = vint(4) + vint(0) + vint(0) + vint(0) + QByteArray(16 + 1 + 16 + 12, 'k');
            vol += block(enc);
        }
        QByteArray main = vint(1) + vint(0);
        quint64 archFlags = volumes > 1 ? 0x0001 : 0;
        if (v > 0)
            archFlags |= 0x0002;
        main += vint(archFlags);
        if (v > 0)
            main += vint(quint64(v));
        vol += block(main);
        auto fileBlock = [&](const Member& m, const QByteArray& part, bool before, bool after) {
            quint64 flags = 0x0002 | (before ? 0x0008 : 0) | (after ? 0x0010 : 0);
            QByteArray h = vint(2) + vint(flags) + vint(quint64(part.size()));
            h += vint(0x0004);  // file flags: CRC32 present
            h += vint(quint64(m.data.size())) + vint(0x20);
            QByteArray c;
            putLe(c, after ? crc(part) : crc(m.data), 4);  // the last part carries the whole file's
            h += c;
            h += vint(m.compressed ? (3u << 7) : 0) + vint(0) + vint(quint64(m.name.toUtf8().size())) + m.name.toUtf8();
            vol += block(h) + part;
        };
        if (v == 0)
            for (int i = 0; i + 1 < members.size(); ++i)
                fileBlock(members[i], members[i].data, false, false);
        const QByteArray part = big.data.mid(v * chunk, chunk);
        fileBlock(big, part, v > 0, v + 1 < volumes);
        vol += block(vint(5) + vint(0) + vint(v + 1 < volumes ? 1 : 0));
        out << vol;
    }
    return out;
}

// RAR 4 (2.9 format), the same layout.
inline QList<QByteArray> rar4(const QList<Member>& members, int volumes, bool largeHeaders = false)
{
    auto block = [](uchar type, quint16 flags, const QByteArray& rest) {
        QByteArray h;
        h.append(char(type));
        putLe(h, flags, 2);
        putLe(h, quint64(7 + rest.size()), 2);
        h += rest;
        QByteArray out;
        putLe(out, crc(h) & 0xffff, 2);
        return out + h;
    };
    QList<QByteArray> out;
    const Member& big = members.last();
    const qint64 chunk = (big.data.size() + volumes - 1) / volumes;
    for (int v = 0; v < volumes; ++v) {
        QByteArray vol("Rar!\x1a\x07\x00", 7);
        quint16 mainFlags = volumes > 1 ? 0x0001 | 0x0010 : 0;
        if (v == 0)
            mainFlags |= 0x0100;
        vol += block(0x73, mainFlags, QByteArray(6, '\0'));
        auto fileBlock = [&](const Member& m, const QByteArray& part, bool before, bool after) {
            quint16 flags = 0x8000 | (before ? 0x01 : 0) | (after ? 0x02 : 0) | (largeHeaders ? 0x0100 : 0);
            QByteArray r;
            putLe(r, quint64(part.size()) & 0xffffffff, 4);
            putLe(r, quint64(m.data.size()) & 0xffffffff, 4);
            r.append(char(2));  // Windows
            putLe(r, after ? crc(part) : crc(m.data), 4);
            putLe(r, 0x5a000000, 4);
            r.append(char(29));
            r.append(char(m.compressed ? 0x33 : 0x30));
            putLe(r, quint64(m.name.toLatin1().size()), 2);
            putLe(r, 0x20, 4);
            if (largeHeaders) {
                putLe(r, quint64(part.size()) >> 32, 4);
                putLe(r, quint64(m.data.size()) >> 32, 4);
            }
            r += m.name.toLatin1();
            vol += block(0x74, flags, r) + part;
        };
        if (v == 0)
            for (int i = 0; i + 1 < members.size(); ++i)
                fileBlock(members[i], members[i].data, false, false);
        fileBlock(big, big.data.mid(v * chunk, chunk), v > 0, v + 1 < volumes);
        vol += block(0x7b, 0x4000, {});
        out << vol;
    }
    return out;
}

#ifdef CJ_HAVE_ZLIB
inline QByteArray rawDeflate(const QByteArray& data)
{
    z_stream z{};
    deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    QByteArray out(int(deflateBound(&z, uLong(data.size()))), '\0');
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.constData()));
    z.avail_in = uInt(data.size());
    z.next_out = reinterpret_cast<Bytef*>(out.data());
    z.avail_out = uInt(out.size());
    deflate(&z, Z_FINISH);
    out.resize(qsizetype(z.total_out));
    deflateEnd(&z);
    return out;
}
#else
inline QByteArray rawDeflate(const QByteArray&) { return {}; }  // the tests skip deflate
#endif

inline QByteArray zip(const QList<Member>& members)
{
    QByteArray out, cd;
    for (const Member& m : members) {
        const QByteArray packed = m.compressed ? rawDeflate(m.data) : m.data;
        const QByteArray name = m.name.toUtf8();
        const qint64 local = out.size();
        QByteArray h("PK\x03\x04", 4);
        putLe(h, 20, 2); putLe(h, 0, 2); putLe(h, m.compressed ? 8 : 0, 2); putLe(h, 0, 4);
        putLe(h, crc(m.data), 4); putLe(h, quint64(packed.size()), 4); putLe(h, quint64(m.data.size()), 4);
        putLe(h, quint64(name.size()), 2); putLe(h, 4, 2);
        out += h + name + QByteArray("\xfe\xca\0\0", 4) + packed;  // an extra field the directory lacks
        QByteArray c("PK\x01\x02", 4);
        putLe(c, 20, 2); putLe(c, 20, 2); putLe(c, 0, 2); putLe(c, m.compressed ? 8 : 0, 2); putLe(c, 0, 4);
        putLe(c, crc(m.data), 4); putLe(c, quint64(packed.size()), 4); putLe(c, quint64(m.data.size()), 4);
        putLe(c, quint64(name.size()), 2); putLe(c, 0, 2); putLe(c, 0, 2); putLe(c, 0, 2); putLe(c, 0, 2);
        putLe(c, 0, 4); putLe(c, quint64(local), 4);
        cd += c + name;
    }
    QByteArray e("PK\x05\x06", 4);
    putLe(e, 0, 2); putLe(e, 0, 2); putLe(e, quint64(members.size()), 2); putLe(e, quint64(members.size()), 2);
    putLe(e, quint64(cd.size()), 4); putLe(e, quint64(out.size()), 4); putLe(e, 0, 2);
    return out + cd + e;
}

inline QByteArray tar(const QList<Member>& members)
{
    QByteArray out;
    auto header = [](const QByteArray& name, qint64 size, char type) {
        QByteArray h(512, '\0');
        std::memcpy(h.data(), name.constData(), size_t(std::min<qsizetype>(name.size(), 100)));
        std::memcpy(h.data() + 100, "0000644", 7);
        const QByteArray sz = QByteArray::number(size, 8).rightJustified(11, '0');
        std::memcpy(h.data() + 124, sz.constData(), 11);
        h[156] = type;
        std::memcpy(h.data() + 257, "ustar\0" "00", 8);
        std::memset(h.data() + 148, ' ', 8);
        unsigned sum = 0;
        for (char c : h)
            sum += uchar(c);
        const QByteArray s = QByteArray::number(sum, 8).rightJustified(6, '0');
        std::memcpy(h.data() + 148, s.constData(), 6);
        h[154] = '\0';
        return h;
    };
    auto pad = [](QByteArray d) { d.append(QByteArray((512 - d.size() % 512) % 512, '\0')); return d; };
    for (const Member& m : members) {
        const QByteArray name = m.name.toUtf8();
        if (name.size() > 99)
            out += header("././@LongLink", name.size() + 1, 'L') + pad(name + '\0');
        out += header(name.left(99), m.data.size(), '0') + pad(m.data);
    }
    return out + QByteArray(1024, '\0');
}

// yEnc, as posters write it: 128-character lines, part headers, CRC32.
inline QByteArray yencArticle(const QString& name, const QByteArray& file, qint64 begin, qint64 length, int part, int parts)
{
    const QByteArray data = file.mid(begin, length);
    QByteArray out = "=ybegin part=" + QByteArray::number(part) + " total=" + QByteArray::number(parts) + " line=128 size="
                   + QByteArray::number(file.size()) + " name=" + name.toUtf8() + "\r\n";
    out += "=ypart begin=" + QByteArray::number(begin + 1) + " end=" + QByteArray::number(begin + length) + "\r\n";
    int col = 0;
    for (char c : data) {
        uchar e = uchar(uchar(c) + 42);
        if (e == 0 || e == '\n' || e == '\r' || e == '=' || ((e == '.' || e == '\t' || e == ' ') && col == 0)) {
            out += '=';
            e = uchar(e + 64);
            ++col;
        }
        out += char(e);
        if (++col >= 128) {
            out += "\r\n";
            col = 0;
        }
    }
    if (col)
        out += "\r\n";
    out += "=yend size=" + QByteArray::number(length) + " part=" + QByteArray::number(part) + " pcrc32="
         + QByteArray::number(crc(data), 16).rightJustified(8, '0') + "\r\n";
    return out;
}

} // namespace cj::test
