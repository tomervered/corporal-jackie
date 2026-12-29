#pragma once
// The Live TV page's model: the channel guides of the add-ons switched on
// (StremioEpg.h), the channels of the one picked, and their programmes
// from an hour ago to a day ahead. It asks only while the page is open
// (`active`), again every 15 minutes, and a channel opens like any other
// item: its streams are the add-on's "tv" streams for the channel's id.

#include "StremioAdapter.h"

#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QVariantList>

namespace cj {

class CatalogBrowser;

class LiveGuide : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY guidesChanged)
    Q_PROPERTY(QVariantList guides READ guidesForUi NOTIFY guidesChanged)
    Q_PROPERTY(int guideIndex READ guideIndex NOTIFY channelsChanged)
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY channelsChanged)
    Q_PROPERTY(QString error READ error NOTIFY channelsChanged)
    // Milliseconds since 1970: the guide's left edge, its right edge, and now.
    Q_PROPERTY(double windowStart READ windowStart NOTIFY channelsChanged)
    Q_PROPERTY(double windowEnd READ windowEnd NOTIFY channelsChanged)
    Q_PROPERTY(double now READ now NOTIFY clockChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    static constexpr int kRefreshMs = 15 * 60 * 1000;  // the spec's interval
    static constexpr int kTickMs = 30 * 1000;
    static constexpr int kMaxPages = 25;

    LiveGuide(StremioAdapter& addons, CatalogBrowser& browser, QObject* parent = nullptr);

    bool available() const { return !m_guides.isEmpty(); }
    QVariantList guidesForUi() const;
    int guideIndex() const { return m_guideIndex; }
    QVariantList channels() const { return m_channelsUi; }
    bool loading() const { return m_pending > 0; }
    QString error() const { return m_error; }
    double windowStart() const { return double(m_from.toMSecsSinceEpoch()); }
    double windowEnd() const { return double(m_to.toMSecsSinceEpoch()); }
    double now() const { return double(m_now.toMSecsSinceEpoch()); }
    bool active() const { return m_active; }
    void setActive(bool active);

    Q_INVOKABLE void openGuide(int index);
    Q_INVOKABLE void refresh();
    // The channel's details and ways to play (CatalogBrowser's detail page).
    Q_INVOKABLE void openChannel(int index);

    // Tests: the clock, instead of the system's.
    void setClock(std::function<QDateTime()> clock) { m_clock = std::move(clock); }
    QList<stremio::Channel> channelList() const { return m_channels; }

signals:
    void guidesChanged();
    void channelsChanged();
    void clockChanged();
    void activeChanged();

private:
    void updateGuides();
    void fetchPage(quint64 gen, const StremioAdapter::GuideRef& guide, const QDate& day, int skip, int page);
    void tick();
    void rebuild();

    StremioAdapter& m_addons;
    CatalogBrowser& m_browser;
    QList<StremioAdapter::GuideRef> m_guides;
    int m_guideIndex = -1;
    QList<stremio::Channel> m_channels;
    QList<stremio::Channel> m_incoming;  // a refresh, until every day is in
    QVariantList m_channelsUi;
    QString m_error;
    int m_pending = 0;
    quint64 m_gen = 0;
    bool m_active = false;
    QDateTime m_fetched;  // when the guide shown was asked for
    QDateTime m_from, m_to, m_now;
    QTimer m_ticker;
    std::function<QDateTime()> m_clock;
};

} // namespace cj
