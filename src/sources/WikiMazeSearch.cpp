#include "WikiMazeSearch.h"

namespace cj {

namespace {

// The adapter that answers for these ids: WikiMaze's results open as any
// add-on's item, through the Stremio adapter's details and streams.
constexpr auto kAdapter = "stremio";
constexpr auto kProvider = "community.wikimaze";

} // namespace

WikiMazeSearch::WikiMazeSearch(QObject* parent)
    : QObject(parent)
    , m_searchFetcher(this)
    , m_filterFetcher(this)
{
    m_searchFetcher.setTimeout(kTimeoutMs);
    m_searchFetcher.setDeadline(kTimeoutMs + 2000);
    m_searchFetcher.setAttempts(1);
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(kDebounceMs);
    connect(&m_debounce, &QTimer::timeout, this, &WikiMazeSearch::run);
}

void WikiMazeSearch::reset()
{
    ++m_gen;
    m_debounce.stop();
    m_searchFetcher.abortAll();
    m_loading = false;
    m_unsupported = false;
    m_error.clear();
    m_source.clear();
    m_total = 0;
    m_items.clear();
    m_genreCounts.clear();
    m_decadeCounts.clear();
}

void WikiMazeSearch::setBase(const QString& base)
{
    if (!assign(m_base, base))
        return;
    reset();
    m_filtersAsked = false;
    m_filterFetcher.abortAll();
    m_genres.clear();
    m_lists.clear();
    emit baseChanged();
    emit filtersChanged();
    emit changed();
    if (m_filtersWanted)
        loadFilters();   // the page asked before the address was known, or for the old address
}

QVariantList WikiMazeSearch::results() const
{
    return toMaps(m_items);
}

QUrl WikiMazeSearch::searchUrl(const QString& base, const QString& text, const QString& type, const QString& genre,
                               const QString& year, const QString& list, bool live)
{
    QUrl url(base + u"/api/search"_s);
    QUrlQuery query;
    if (!type.isEmpty())
        query.addQueryItem(u"type"_s, type);
    if (!text.trimmed().isEmpty())
        query.addQueryItem(u"q"_s, text.trimmed());
    if (!genre.isEmpty())
        query.addQueryItem(u"genre"_s, genre);
    // "1995-2003" is a range of years, anything else (2026, 2010s, Older) goes as it is.
    static const QRegularExpression range(u"^(\\d{4})\\s*[-–]\\s*(\\d{4})$"_s);
    const QRegularExpressionMatch inRange = range.match(year.trimmed());
    if (inRange.hasMatch()) {
        query.addQueryItem(u"from"_s, inRange.captured(1));
        query.addQueryItem(u"to"_s, inRange.captured(2));
    } else if (!year.trimmed().isEmpty()) {
        query.addQueryItem(u"year"_s, year.trimmed());
    }
    if (!list.isEmpty())
        query.addQueryItem(u"list"_s, list);
    if (live)
        query.addQueryItem(u"live"_s, u"1"_s);
    query.addQueryItem(u"limit"_s, QString::number(kPageSize));
    url.setQuery(query);
    return url;
}

void WikiMazeSearch::search(const QString& text, const QString& type, const QString& genre,
                            const QString& year, const QString& list, bool live)
{
    if (!available() || m_unsupported)
        return;
    m_request = Request{text.trimmed(), type, genre, year, list, live};
    if (m_request.text.isEmpty() && genre.isEmpty() && year.isEmpty() && list.isEmpty()) {
        clear();
        return;
    }
    // A request in flight is answered for nobody now.
    ++m_gen;
    m_searchFetcher.abortAll();
    m_loading = true;
    m_error.clear();
    emit changed();
    m_debounce.start();
}

void WikiMazeSearch::clear()
{
    const bool had = m_loading || !m_items.isEmpty() || !m_error.isEmpty();
    const bool wasUnsupported = m_unsupported;
    reset();
    m_unsupported = wasUnsupported;   // a 404 stays known until the address changes
    if (had)
        emit changed();
}

void WikiMazeSearch::run()
{
    const quint64 gen = ++m_gen;
    const Request r = m_request;
    const QUrl url = searchUrl(m_base, r.text, r.type, r.genre, r.year, r.list, r.live);
    m_searchFetcher.get(url, [this, gen](const QJsonObject& json, const QString& error) {
        if (gen != m_gen)
            return;
        m_loading = false;
        if (!error.isEmpty()) {
            if (error == "HTTP 404"_L1)
                m_unsupported = true;   // an older WikiMaze: the add-ons' own search stays
            m_error = error;
            m_items.clear();
            emit changed();
            return;
        }
        m_error.clear();
        m_source = json.value(u"source"_s).toString();
        m_total = json.value(u"total"_s).toInt();
        m_items.clear();
        for (const QJsonValue& v : json.value(u"results"_s).toArray()) {
            const QJsonObject o = v.toObject();
            MetaPreview m;
            m.adapter = QLatin1String(kAdapter);
            m.provider = QLatin1String(kProvider);
            m.id = o.value(u"id"_s).toString();
            m.type = o.value(u"type"_s).toString();
            m.name = o.value(u"name"_s).toString();
            m.poster = o.value(u"poster"_s).toString();
            m.releaseInfo = o.value(u"releaseInfo"_s).toString();
            if (!m.id.isEmpty() && !m.name.isEmpty())
                m_items << m;
        }
        const QJsonObject facets = json.value(u"facets"_s).toObject();
        m_genreCounts = facets.value(u"genres"_s).toObject().toVariantMap();
        m_decadeCounts = facets.value(u"decades"_s).toObject().toVariantMap();
        emit changed();
    });
}

void WikiMazeSearch::loadFilters()
{
    m_filtersWanted = true;
    if (!available() || m_filtersAsked)
        return;
    m_filtersAsked = true;
    const QString base = m_base;
    m_filterFetcher.get(QUrl(base + u"/api/genres"_s), [this, base](const QJsonObject& json, const QString& error) {
        if (base != m_base || !error.isEmpty())
            return;
        m_genres = json.value(u"genres"_s).toArray().toVariantList();
        emit filtersChanged();
    });
    m_filterFetcher.get(QUrl(base + u"/api/lists"_s), [this, base](const QJsonObject& json, const QString& error) {
        if (base != m_base || !error.isEmpty())
            return;
        m_lists = json.value(u"lists"_s).toArray().toVariantList();
        emit filtersChanged();
    });
}

} // namespace cj
