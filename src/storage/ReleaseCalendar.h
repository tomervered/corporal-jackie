#pragma once
// The calendar of episodes for the series in the library (exposed to QML as
// `calendar`). The dates come from each series' own add-on, asked only while
// the person has the calendar open, a few at a time, and kept in the
// database so the page shows at once the next time. A series that still
// airs is asked again after half a day, an ended one after a week.

#include "SourceTypes.h"

#include <QDate>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantList>

namespace cj {

class CatalogBrowser;
class LibraryDatabase;

class ReleaseCalendar : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(int showCount READ showCount NOTIFY changed)   // series in the library
    Q_PROPERTY(int failed READ failed NOTIFY changed)         // series whose add-on did not answer
    Q_PROPERTY(QDate today READ today NOTIFY changed)

public:
    static constexpr int kAtOnce = 6;
    static constexpr int kDaysBack = 92;     // what is kept of a series
    static constexpr int kDaysAhead = 400;
    static constexpr qint64 kAiringMs = 12LL * 60 * 60 * 1000;
    static constexpr qint64 kEndedMs = 7LL * 24 * 60 * 60 * 1000;
    static const QString kSettingKey;

    ReleaseCalendar(LibraryDatabase& storage, CatalogBrowser& browser, QObject* parent = nullptr);

    bool loading() const { return m_asking > 0 || !m_waiting.isEmpty(); }
    int showCount() const;
    int failed() const { return m_failed; }
    QDate today() const { return m_today.isValid() ? m_today : QDate::currentDate(); }
    void setToday(const QDate& day) { m_today = day; }   // for tests and pictures

    // Asks for what is not known yet, or is old (everything with `all`).
    Q_INVOKABLE void refresh(bool all = false);
    // The six weeks a month's page shows, from `firstDay` (Qt.Sunday...):
    // [{date, day, inMonth, today, episodes: [{key, videoId, show, poster,
    // number, title, watched}]}, ...].
    Q_INVOKABLE QVariantList month(int year, int month, int firstDay) const;

signals:
    void changed();

private:
    struct Episode
    {
        QString id;
        int season = 0;
        int episode = 0;
        QString title;
        QDate day;
    };
    struct Show
    {
        qint64 askedAt = 0;   // ms since the epoch
        bool airs = false;    // something came out lately, or is to come
        QList<Episode> episodes;
    };
    void load();
    void save() const;
    void forgetRemoved();   // a series taken out of the library
    void askNext();
    void take(const QString& key, const MetaDetail& meta);

    LibraryDatabase& m_storage;
    CatalogBrowser& m_browser;
    QHash<QString, Show> m_shows;
    QList<MetaPreview> m_waiting;
    int m_asking = 0;
    int m_failed = 0;
    QDate m_today;
};

} // namespace cj
