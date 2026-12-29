#include "StremioEpg.h"

#include "LinkRules.h"
#include "StremioProtocol.h"

#include <QHash>
#include <QJsonArray>
#include <QSet>

#include <algorithm>

namespace cj::stremio {

namespace {

constexpr int kMaxChannels = 2000;
constexpr int kMaxProgrammes = 1000;  // a channel, over the days asked

QDateTime timeOf(const QJsonValue& v)
{
    if (v.isDouble()) {  // some add-ons send milliseconds
        const double ms = v.toDouble();
        return ms > 0 ? QDateTime::fromMSecsSinceEpoch(qint64(ms)).toUTC() : QDateTime();
    }
    QDateTime t = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    if (!t.isValid())
        t = QDateTime::fromString(v.toString(), Qt::ISODate);
    return t.isValid() ? t.toUTC() : QDateTime();
}

void tidy(QList<Programme>& list)
{
    std::stable_sort(list.begin(), list.end(), [](const Programme& a, const Programme& b) { return a.start < b.start; });
    // An overlap is cut where the next one starts: a grid has one row a channel.
    QList<Programme> out;
    for (const Programme& p : std::as_const(list)) {
        if (!out.isEmpty() && out.last().end > p.start) {
            if (out.last().start == p.start)
                continue;  // the same slot twice
            out.last().end = p.start;
        }
        out << p;
        if (out.size() >= kMaxProgrammes)
            break;
    }
    list = out;
}

} // namespace

QList<Channel> parseGuide(const QJsonObject& json)
{
    QList<Channel> out;
    const bool detailed = json.contains("metasDetailed");
    const QJsonArray all = json.value(detailed ? "metasDetailed" : "metas").toArray();
    QSet<QString> seen;
    for (const QJsonValue& v : all) {
        const QJsonObject o = v.toObject();
        const auto meta = parseMeta(QJsonObject{{"meta", o}});
        if (!meta || meta->preview.name.isEmpty() || seen.contains(meta->preview.id))
            continue;
        seen.insert(meta->preview.id);
        Channel c;
        c.meta = *meta;
        c.meta.videos.clear();
        if (c.meta.preview.type.isEmpty())
            c.meta.preview.type = QStringLiteral("tv");
        c.logo = links::imageLinkOrEmpty(o.value("logo").toString());
        for (const QJsonValue& pv : o.value("videos").toArray()) {
            const QJsonObject po = pv.toObject();
            Programme p;
            p.id = po.value("id").toString();
            p.title = po.value("title").toString();
            if (p.title.isEmpty())
                p.title = po.value("name").toString();
            p.overview = po.value("overview").toString();
            if (p.overview.isEmpty())
                p.overview = po.value("description").toString();
            p.thumbnail = links::imageLinkOrEmpty(po.value("thumbnail").toString());
            p.start = timeOf(po.value("startTime"));
            p.end = timeOf(po.value("endTime"));
            if (!p.start.isValid() || !p.end.isValid() || p.end <= p.start || p.title.isEmpty())
                continue;
            if (p.start.secsTo(p.end) > 24 * 3600)
                p.end = p.start.addSecs(24 * 3600);
            c.programmes << p;
        }
        tidy(c.programmes);
        out << c;
        if (out.size() >= kMaxChannels)
            break;
    }
    return out;
}

void mergeGuide(QList<Channel>& into, const QList<Channel>& more)
{
    QHash<QString, qsizetype> at;
    for (qsizetype i = 0; i < into.size(); ++i)
        at.insert(into[i].meta.preview.id, i);
    for (const Channel& c : more) {
        const auto found = at.constFind(c.meta.preview.id);
        if (found == at.constEnd()) {
            if (into.size() >= kMaxChannels)
                continue;
            at.insert(c.meta.preview.id, into.size());
            into << c;
            continue;
        }
        Channel& mine = into[*found];
        QSet<QString> ids;
        QSet<qint64> starts;
        for (const Programme& p : std::as_const(mine.programmes)) {
            if (!p.id.isEmpty())
                ids.insert(p.id);
            starts.insert(p.start.toMSecsSinceEpoch());
        }
        for (const Programme& p : c.programmes)
            if (!(p.id.isEmpty() ? false : ids.contains(p.id)) && !starts.contains(p.start.toMSecsSinceEpoch()))
                mine.programmes << p;
        tidy(mine.programmes);
        if (mine.logo.isEmpty())
            mine.logo = c.logo;
    }
}

QList<QDate> guideDays(const QDateTime& from, const QDateTime& to)
{
    QList<QDate> out;
    const QDate last = to.toUTC().addMSecs(-1).date();
    for (QDate d = from.toUTC().date(); d.isValid() && d <= last && out.size() < 8; d = d.addDays(1))
        out << d;
    return out;
}

} // namespace cj::stremio
