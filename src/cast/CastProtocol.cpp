#include "CastProtocol.h"

#include <QJsonDocument>

namespace cj::cast {

namespace {

void varint(QByteArray& out, quint64 v)
{
    do {
        uchar b = v & 0x7f;
        v >>= 7;
        if (v)
            b |= 0x80;
        out.append(char(b));
    } while (v);
}

void field(QByteArray& out, int number, const QByteArray& bytes)
{
    varint(out, quint64(number) << 3 | 2);  // length-delimited
    varint(out, quint64(bytes.size()));
    out += bytes;
}

bool readVarint(const uchar*& p, const uchar* end, quint64* v)
{
    *v = 0;
    for (int shift = 0; shift < 64 && p < end; shift += 7) {
        const uchar b = *p++;
        *v |= quint64(b & 0x7f) << shift;
        if (!(b & 0x80))
            return true;
    }
    return false;
}

} // namespace

QJsonObject Message::json() const
{
    return QJsonDocument::fromJson(payload.toUtf8()).object();
}

QByteArray encode(const Message& m)
{
    QByteArray body;
    varint(body, 1 << 3 | 0);  // protocol_version = CASTV2_1_0 (0)
    varint(body, 0);
    field(body, 2, m.source.toUtf8());
    field(body, 3, m.destination.toUtf8());
    field(body, 4, m.ns.toUtf8());
    varint(body, 5 << 3 | 0);  // payload_type = STRING (0)
    varint(body, 0);
    field(body, 6, m.payload.toUtf8());
    QByteArray out(4, '\0');
    const quint32 n = quint32(body.size());
    out[0] = char(n >> 24);
    out[1] = char(n >> 16);
    out[2] = char(n >> 8);
    out[3] = char(n);
    return out + body;
}

QByteArray encode(const QString& source, const QString& destination, const QString& ns, const QJsonObject& payload)
{
    return encode(Message{source, destination, ns,
                          QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))});
}

std::optional<Message> takeMessage(QByteArray& buffer, bool* broken)
{
    *broken = false;
    if (buffer.size() < 4)
        return std::nullopt;
    const auto* u = reinterpret_cast<const uchar*>(buffer.constData());
    const quint32 n = quint32(u[0]) << 24 | quint32(u[1]) << 16 | quint32(u[2]) << 8 | u[3];
    if (n > quint32(kMaxMessageBytes)) {
        *broken = true;
        return std::nullopt;
    }
    if (buffer.size() < qsizetype(4 + n))
        return std::nullopt;
    const uchar* p = u + 4;
    const uchar* end = p + n;
    Message m;
    while (p < end) {
        quint64 key = 0;
        if (!readVarint(p, end, &key)) {
            *broken = true;
            return std::nullopt;
        }
        const int number = int(key >> 3), wire = int(key & 7);
        if (wire == 0) {
            quint64 ignored = 0;
            if (!readVarint(p, end, &ignored)) {
                *broken = true;
                return std::nullopt;
            }
            continue;
        }
        quint64 len = 0;
        if (wire != 2 || !readVarint(p, end, &len) || len > quint64(end - p)) {
            *broken = true;
            return std::nullopt;
        }
        const QString text = QString::fromUtf8(reinterpret_cast<const char*>(p), qsizetype(len));
        switch (number) {
        case 2: m.source = text; break;
        case 3: m.destination = text; break;
        case 4: m.ns = text; break;
        case 6: m.payload = text; break;
        default: break;  // payload_binary (7) and anything newer
        }
        p += len;
    }
    buffer.remove(0, 4 + n);
    return m;
}

} // namespace cj::cast
