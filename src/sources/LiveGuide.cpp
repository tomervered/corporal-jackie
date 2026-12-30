#include "LiveGuide.h"

#include "CatalogBrowser.h"
#include "Logging.h"

namespace cj {

namespace {

constexpr qint64 kBeforeMs = 60 * 60 * 1000;        // the guide starts an hour back
constexpr qint64 kAheadMs = 24 * 60 * 60 * 1000;    // and runs a day ahead
constexpr qint64 kSlotMs = 30 * 60 * 1000;          // on a half hour

QDateTime floorToSlot(const QDateTime& t)
{
    const qint64 ms = t.toMSecsSinceEpoch();
    return QDateTime::fromMSecsSinceEpoch(ms - ms % kSlotMs).toUTC();
}

} // namespace

LiveGuide::LiveGuide(StremioAdapter& addons, CatalogBrowser& browser, QObject* parent)
    : QObject(parent)
    , m_addons(addons)
    , m_browser(browser)
    , m_clock([] { return QDateTime::currentDateTimeUtc(); })
{
    m_now = m_clock();
    m_ticker.setInterval(kTickMs);
    connect(&m_ticker, &QTimer::timeout, this, &LiveGuide::tick);
    connect(&m_addons, &StremioAdapter::addonsChanged, this, &LiveGuide::updateGuides);
    updateGuides();
}

void LiveGuide::updateGuides()
{
    const QList<StremioAdapter::GuideRef> guides = m_addons.guides();
    if (guides == m_guides)
        return;
    const StremioAdapter::GuideRef current = m_guides.value(m_guideIndex);
    m_guides = guides;
    emit guidesChanged();
    const qsizetype still = m_guides.indexOf(current);
    if (still >= 0) {
        m_guideIndex = int(still);
        emit channelsChanged();
        return;
    }
    // The guide shown went away (its add-on removed or switched off).
    ++m_gen;
    m_guideIndex = -1;
    m_channels.clear();
    m_pending = 0;
    m_error.clear();
    m_fetched = QDateTime();
    rebuild();
    if (m_active && !m_guides.isEmpty())
        openGuide(0);
}

QVariantList LiveGuide::guidesForUi() const
{
    QVariantList out;
    for (const StremioAdapter::GuideRef& g : m_guides)
        out << QVariantMap{{"name", g.name}, {"addon", g.addonName}};
    return out;
}

void LiveGuide::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    emit activeChanged();
    if (!active) {
        m_ticker.stop();
        return;
    }
    m_ticker.start();
    tick();
    if (m_guideIndex < 0 && !m_guides.isEmpty())
        openGuide(0);
    else if (!m_fetched.isValid() || m_fetched.msecsTo(m_now) >= kRefreshMs)
        refresh();
}

void LiveGuide::openGuide(int index)
{
    if (index < 0 || index >= m_guides.size())
        return;
    if (index != m_guideIndex) {
        m_guideIndex = index;
        m_channels.clear();
        rebuild();
    }
    refresh();
}

void LiveGuide::refresh()
{
    if (m_guideIndex < 0)
        return;
    const quint64 gen = ++m_gen;
    m_now = m_clock();
    m_fetched = m_now;
    m_from = floorToSlot(m_now.addMSecs(-kBeforeMs));
    m_to = m_from.addMSecs(kBeforeMs + kAheadMs);
    m_error.clear();
    // A fresh copy is built aside: the old one stays on screen meanwhile.
    m_incoming.clear();
    const QList<QDate> days = stremio::guideDays(m_from, m_to);
    m_pending = int(days.size());
    const StremioAdapter::GuideRef guide = m_guides[m_guideIndex];
    for (const QDate& day : days)
        fetchPage(gen, guide, day, 0, 0);
    emit channelsChanged();
}

void LiveGuide::fetchPage(quint64 gen, const StremioAdapter::GuideRef& guide, const QDate& day, int skip, int page)
{
    m_addons.fetchGuide(guide, day, skip, [this, gen, guide, day, skip, page](const QList<stremio::Channel>& channels,
                                                                             const QString& error) {
        if (gen != m_gen)
            return;
        if (!error.isEmpty()) {
            qCInfo(lcSources).noquote() << "Live TV guide:" << error;
            if (m_incoming.isEmpty() && m_channels.isEmpty())
                m_error = error;
        }
        stremio::mergeGuide(m_incoming, channels);
        if (error.isEmpty() && !channels.isEmpty() && page + 1 < kMaxPages) {
            fetchPage(gen, guide, day, skip + int(channels.size()), page + 1);
            return;
        }
        if (--m_pending > 0)
            return;
        // Every day is in: the new guide replaces the old.
        if (!m_incoming.isEmpty() || m_error.isEmpty()) {
            m_channels = m_incoming;
            m_error.clear();
        }
        m_incoming.clear();
        rebuild();
    });
}

void LiveGuide::tick()
{
    m_now = m_clock();
    emit clockChanged();
    // What is on now is the page's to work out from `now`: the list itself
    // stays as it is (a new list would scroll the page back to the top).
    if (m_active && m_fetched.isValid() && m_fetched.msecsTo(m_now) >= kRefreshMs && m_pending == 0)
        refresh();
}

void LiveGuide::rebuild()
{
    QVariantList out;
    out.reserve(m_channels.size());
    const qint64 from = m_from.toMSecsSinceEpoch(), to = m_to.toMSecsSinceEpoch();
    for (int i = 0; i < m_channels.size(); ++i) {
        const stremio::Channel& c = m_channels[i];
        QVariantList programmes;
        for (const stremio::Programme& p : c.programmes) {
            const qint64 start = p.start.toMSecsSinceEpoch(), end = p.end.toMSecsSinceEpoch();
            if (end <= from || start >= to)
                continue;
            programmes << QVariantMap{{"title", p.title}, {"overview", p.overview}, {"start", double(start)},
                                      {"end", double(end)}};
        }
        out << QVariantMap{{"index", i},
                           {"id", c.meta.preview.id},
                           {"name", c.meta.preview.name},
                           {"logo", c.logo.isEmpty() ? c.meta.preview.poster : c.logo},
                           {"programmes", programmes}};
    }
    m_channelsUi = out;
    emit channelsChanged();
}

void LiveGuide::openChannel(int index)
{
    if (index >= 0 && index < m_channels.size())
        m_browser.showDetail(m_channels[index].meta);
}

} // namespace cj
