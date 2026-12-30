#pragma once
// What to open for a file packed in archives or posted to Usenet: made from
// an add-on's stream (Stremio's rarUrls, zipUrls, 7zipUrls, tgzUrls,
// tarUrls, nzbUrl + servers) or from a local archive. A PlayableSource's
// origin carries it as "cjpack:" + JSON; src/packed plays it.

#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <optional>

namespace cj {

struct PackPlan
{
    enum class Kind { Archive, Usenet };
    Kind kind = Kind::Archive;
    QString format;                         // "rar", "zip", "tar", "7z", "tgz"; empty for Usenet
    QList<QPair<QUrl, qint64>> volumes;     // web or file links, with their size when known (-1)
    QUrl nzb;                               // Usenet
    QStringList servers;                    // nntp(s)://user:pass@host:port/connections
    int fileIdx = -1;
    QString mustInclude;                    // Stremio's fileMustInclude

    QJsonObject toJson() const;
    static std::optional<PackPlan> fromJson(const QJsonObject& json);
    // "cjpack:{...}", what a source's origin holds.
    QString toOrigin() const;
    static std::optional<PackPlan> fromOrigin(const QString& text);
    // cjpack://<id>/: the link the player opens, the same for the same plan.
    // Names nothing secret (the id is a hash of the plan).
    QUrl url() const;
    bool operator==(const PackPlan&) const = default;
};

// Formats the readers here can open. 7-Zip and tar.gz are refused with a
// reason (their headers and members are compressed).
bool isPlayableArchiveFormat(const QString& format);

} // namespace cj
