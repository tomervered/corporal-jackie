#pragma once
// The Cast v2 wire format, as plain functions: a device speaks TLS on port
// 8009 and every message is a 4-byte big-endian length and a protobuf
// CastMessage (cast_channel.proto in Chromium: protocol version, source,
// destination, namespace, payload). The payloads used here are JSON text.
// No network here, so every rule is unit-tested.

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <optional>

namespace cj::cast {

inline const QString kSender = QStringLiteral("sender-0");
inline const QString kReceiver = QStringLiteral("receiver-0");
inline const QString kConnectionNs = QStringLiteral("urn:x-cast:com.google.cast.tp.connection");
inline const QString kHeartbeatNs = QStringLiteral("urn:x-cast:com.google.cast.tp.heartbeat");
inline const QString kReceiverNs = QStringLiteral("urn:x-cast:com.google.cast.receiver");
inline const QString kMediaNs = QStringLiteral("urn:x-cast:com.google.cast.media");
// Google's Default Media Receiver: plays a link it is given, no app of ours
// on the TV.
inline const QString kDefaultReceiverApp = QStringLiteral("CC1AD845");

struct Message
{
    QString source;
    QString destination;
    QString ns;
    QString payload;  // JSON text
    QJsonObject json() const;
};

// One framed message: length + CastMessage.
QByteArray encode(const Message& m);
QByteArray encode(const QString& source, const QString& destination, const QString& ns, const QJsonObject& payload);

// Takes whole messages off the front of `buffer`. Returns nothing while the
// next one is incomplete; sets *broken on a message that cannot be one (too
// large, or not a CastMessage), and the connection must then be dropped.
std::optional<Message> takeMessage(QByteArray& buffer, bool* broken);

constexpr int kMaxMessageBytes = 64 * 1024;

} // namespace cj::cast
