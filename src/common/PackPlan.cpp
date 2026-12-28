#include "PackPlan.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>

namespace cj {

namespace {
const QString kOriginPrefix = QStringLiteral("cjpack:");
}

QJsonObject PackPlan::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("kind"), kind == Kind::Usenet ? QStringLiteral("usenet") : QStringLiteral("archive"));
    if (!format.isEmpty())
        o.insert(QStringLiteral("format"), format);
    QJsonArray vols;
    for (const auto& [url, bytes] : volumes)
        vols.append(bytes >= 0 ? QJsonValue(QJsonArray{url.toString(QUrl::FullyEncoded), double(bytes)})
                               : QJsonValue(QJsonArray{url.toString(QUrl::FullyEncoded)}));
    if (!vols.isEmpty())
        o.insert(QStringLiteral("volumes"), vols);
    if (!nzb.isEmpty())
        o.insert(QStringLiteral("nzb"), nzb.toString(QUrl::FullyEncoded));
    if (!servers.isEmpty())
        o.insert(QStringLiteral("servers"), QJsonArray::fromStringList(servers));
    if (fileIdx >= 0)
        o.insert(QStringLiteral("fileIdx"), fileIdx);
    if (!mustInclude.isEmpty())
        o.insert(QStringLiteral("must"), mustInclude);
    return o;
}

std::optional<PackPlan> PackPlan::fromJson(const QJsonObject& o)
{
    PackPlan p;
    const QString kind = o.value(QStringLiteral("kind")).toString();
    if (kind == QLatin1String("usenet"))
        p.kind = Kind::Usenet;
    else if (kind != QLatin1String("archive"))
        return std::nullopt;
    p.format = o.value(QStringLiteral("format")).toString();
    for (const QJsonValue& v : o.value(QStringLiteral("volumes")).toArray()) {
        const QJsonArray a = v.toArray();
        const QUrl url(a.at(0).toString(), QUrl::StrictMode);
        const bool web = url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https");
        if (!url.isValid() || !(web || url.isLocalFile()))
            return std::nullopt;
        p.volumes.append({url, a.size() > 1 ? qint64(a.at(1).toDouble(-1)) : -1});
    }
    p.nzb = QUrl(o.value(QStringLiteral("nzb")).toString(), QUrl::StrictMode);
    for (const QJsonValue& v : o.value(QStringLiteral("servers")).toArray())
        p.servers << v.toString();
    p.fileIdx = o.value(QStringLiteral("fileIdx")).toInt(-1);
    p.mustInclude = o.value(QStringLiteral("must")).toString();
    if (p.kind == Kind::Archive && p.volumes.isEmpty())
        return std::nullopt;
    if (p.kind == Kind::Usenet && (!(p.nzb.scheme() == QLatin1String("http") || p.nzb.scheme() == QLatin1String("https"))))
        return std::nullopt;
    return p;
}

QString PackPlan::toOrigin() const
{
    return kOriginPrefix + QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact));
}

std::optional<PackPlan> PackPlan::fromOrigin(const QString& text)
{
    if (!text.startsWith(kOriginPrefix + QLatin1Char('{')))
        return std::nullopt;
    const QJsonDocument doc = QJsonDocument::fromJson(text.mid(kOriginPrefix.size()).toUtf8());
    return doc.isObject() ? fromJson(doc.object()) : std::nullopt;
}

QUrl PackPlan::url() const
{
    const QByteArray hash = QCryptographicHash::hash(toOrigin().toUtf8(), QCryptographicHash::Sha1).toHex().left(24);
    return QUrl(QStringLiteral("cjpack://%1/").arg(QString::fromLatin1(hash)));
}

bool isPlayableArchiveFormat(const QString& format)
{
    return format.isEmpty() || format == QLatin1String("rar") || format == QLatin1String("zip")
        || format == QLatin1String("tar");
}

} // namespace cj
