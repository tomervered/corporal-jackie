#include "ReleaseCalendar.h"

#include "CatalogBrowser.h"
#include "LibraryDatabase.h"
#include "Logging.h"

#include <QDateTime>

#include <algorithm>

namespace cj {

const QString ReleaseCalendar::kSettingKey = QStringLiteral("calendar/shows");

namespace {
QString keyOf(const MetaPreview& m)
{
    return m.adapter + QLatin1Char(':') + m.id;
}
} // namespace

ReleaseCalendar::ReleaseCalendar(LibraryDatabase& storage, CatalogBrowser& browser, QObject* parent)
    : QObject(parent), m_storage(storage), m_browser(browser)
{
    load();
    connect(&storage, &LibraryDatabase::libraryChanged, this, &ReleaseCalendar::changed);
    connect(&storage, &LibraryDatabase::historyChanged, this, &ReleaseCalendar::changed);
}

int ReleaseCalendar::showCount() const
{
    const QList<LibraryItem> saved = m_storage.library();
    return int(std::count_if(saved.begin(), saved.end(), [](const LibraryItem& i) { return i.type == QLatin1String("series"); }));
}

void ReleaseCalendar::load()
{
    const QVariantMap stored = m_storage.setting(kSettingKey).toMap();
    for (auto it = stored.begin(); it != stored.end(); ++it) {
        const QVariantMap m = it.value().toMap();
        Show show{m.value("at").toLongLong(), m.value("airs").toBool(), {}};
        for (const QVariant& v : m.value("episodes").toList()) {
            const QVariantMap e = v.toMap();
            show.episodes << Episode{e.value("id").toString(), e.value("s").toInt(), e.value("e").toInt(),
                                     e.value("title").toString(), QDate::fromString(e.value("day").toString(), Qt::ISODate)};
        }
        m_shows.insert(it.key(), show);
    }
}

void ReleaseCalendar::save() const
{
    QVariantMap out;
    for (auto it = m_shows.begin(); it != m_shows.end(); ++it) {
        QVariantList episodes;
        for (const Episode& e : it->episodes)
            episodes << QVariantMap{{"id", e.id}, {"s", e.season}, {"e", e.episode}, {"title", e.title},
                                    {"day", e.day.toString(Qt::ISODate)}};
        out.insert(it.key(), QVariantMap{{"at", it->askedAt}, {"airs", it->airs}, {"episodes", episodes}});
    }
    m_storage.setSetting(kSettingKey, out);
}

void ReleaseCalendar::refresh(bool all)
{
    if (loading())
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QHash<QString, Show> kept;   // a series taken out of the library goes
    for (const LibraryItem& i : m_storage.library()) {
        if (i.type != QLatin1String("series"))
            continue;
        const auto known = m_shows.constFind(i.key());
        if (known != m_shows.constEnd())
            kept.insert(i.key(), *known);
        if (all || known == m_shows.constEnd() || now - known->askedAt > (known->airs ? kAiringMs : kEndedMs))
            m_waiting << MetaPreview{i.adapter, i.provider, i.itemId, i.type, i.name, i.poster, i.releaseInfo, {}, {}};
    }
    const bool dropped = kept.size() != m_shows.size();
    m_shows = kept;
    m_failed = 0;
    if (m_waiting.isEmpty() && dropped)
        save();
    askNext();
    emit changed();
}

void ReleaseCalendar::askNext()
{
    while (m_asking < kAtOnce && !m_waiting.isEmpty()) {
        const MetaPreview item = m_waiting.takeFirst();
        ++m_asking;
        m_browser.fetchShow(item, [this, key = keyOf(item)](const std::optional<MetaDetail>& meta, const QString& error) {
            --m_asking;
            if (meta)
                take(key, *meta);
            else {
                ++m_failed;
                qCInfo(lcStorage).noquote() << "Calendar: a series did not answer:" << error;
            }
            if (!loading())
                save();
            askNext();
            emit changed();
        });
    }
}

void ReleaseCalendar::take(const QString& key, const MetaDetail& meta)
{
    if (!m_storage.inLibrary(key))
        return;   // removed meanwhile
    Show show;
    show.askedAt = QDateTime::currentMSecsSinceEpoch();
    const QDate from = today().addDays(-kDaysBack), to = today().addDays(kDaysAhead);
    for (const VideoEntry& v : meta.videos) {
        const QDate day = QDate::fromString(v.released, Qt::ISODate);
        if (day.isValid() && day >= from && day <= to)
            show.episodes << Episode{v.id, v.season, v.episode, v.title, day};
    }
    show.airs = !show.episodes.isEmpty();
    m_shows.insert(key, show);
}

QVariantList ReleaseCalendar::month(int year, int month, int firstDay) const
{
    const QDate first(year, month, 1);
    if (!first.isValid())
        return {};
    const int weekStart = firstDay == 0 ? 7 : firstDay;   // JavaScript's Sunday is 0
    const QDate from = first.addDays(-((first.dayOfWeek() - weekStart + 7) % 7));
    QList<QVariantList> episodes(42);
    for (const LibraryItem& i : m_storage.library()) {
        const auto show = m_shows.constFind(i.key());
        if (show == m_shows.constEnd())
            continue;
        const std::optional<SeriesRecord> seen = m_storage.series(i.key());
        for (const Episode& e : show->episodes) {
            const qint64 at = from.daysTo(e.day);
            if (at < 0 || at >= 42)
                continue;
            episodes[at] << QVariantMap{{"key", i.key()},
                                        {"videoId", e.id},
                                        {"show", i.name},
                                        {"poster", i.poster},
                                        {"season", e.season},
                                        {"episode", e.episode},
                                        {"title", e.title},
                                        {"watched", seen && seen->watched.contains(e.id)}};
        }
    }
    QVariantList out;
    for (int d = 0; d < 42; ++d) {
        const QDate day = from.addDays(d);
        out << QVariantMap{{"date", day}, {"day", day.day()}, {"inMonth", day.month() == month},
                           {"today", day == today()}, {"episodes", episodes[d]}};
    }
    return out;
}

} // namespace cj
