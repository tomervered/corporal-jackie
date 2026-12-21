#include "HomeSnapshot.h"
#include "Logging.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace cj::HomeSnapshot {

namespace {

constexpr int kVersion = 1;
constexpr qint64 kMaxBytes = 4 * 1024 * 1024;  // 20 rows of 30 titles is about 150 KB

QJsonObject toJson(const MetaPreview& m)
{
    return {{"adapter", m.adapter}, {"provider", m.provider}, {"id", m.id}, {"type", m.type},
            {"name", m.name}, {"poster", m.poster}, {"releaseInfo", m.releaseInfo},
            {"description", m.description}, {"background", m.background}};
}

MetaPreview fromJson(const QJsonObject& o)
{
    MetaPreview m;
    m.adapter = o.value("adapter").toString();
    m.provider = o.value("provider").toString();
    m.id = o.value("id").toString();
    m.type = o.value("type").toString();
    m.name = o.value("name").toString();
    m.poster = o.value("poster").toString();
    m.releaseInfo = o.value("releaseInfo").toString();
    m.description = o.value("description").toString();
    m.background = o.value("background").toString();
    return m;
}

} // namespace

QHash<QString, QList<MetaPreview>> read(const QString& path)
{
    QHash<QString, QList<MetaPreview>> rows;
    QFile file(path);
    if (path.isEmpty() || file.size() > kMaxBytes || !file.open(QIODevice::ReadOnly))
        return rows;
    const QJsonObject top = QJsonDocument::fromJson(file.readAll()).object();
    if (top.value("version").toInt() != kVersion)
        return rows;
    for (const QJsonValue& r : top.value("rows").toArray()) {
        const QJsonObject row = r.toObject();
        QList<MetaPreview> items;
        for (const QJsonValue& item : row.value("items").toArray())
            items << fromJson(item.toObject());
        if (!items.isEmpty())
            rows.insert(row.value("key").toString(), items);
    }
    return rows;
}

void write(const QString& path, const QList<QPair<QString, QList<MetaPreview>>>& rows)
{
    if (path.isEmpty())
        return;
    QJsonArray list;
    for (const auto& [key, items] : rows) {
        QJsonArray out;
        for (const MetaPreview& m : items)
            out << toJson(m);
        list << QJsonObject{{"key", key}, {"items", out}};
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(QJsonObject{{"version", kVersion}, {"rows", list}}).toJson(QJsonDocument::Compact)) < 0
        || !file.commit())
        qCWarning(lcSources) << "Could not save the Home rows to" << path;
}

} // namespace cj::HomeSnapshot
