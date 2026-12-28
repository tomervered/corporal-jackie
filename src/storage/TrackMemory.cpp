#include "TrackMemory.h"

#include "CatalogBrowser.h"
#include "LibraryDatabase.h"
#include "Logging.h"
#include "PlaybackSession.h"
#include "SubtitleLanguages.h"

#include <QDateTime>

#include <algorithm>

namespace cj {

const QString TrackMemory::kSettingKey = QStringLiteral("player/showTracks");

namespace {

constexpr int kMaxShows = 200;   // the oldest picks go past this

// "en", "eng", "English": one code, so an embedded track and an add-on's
// subtitle of the same language match.
QString languageCode(const QString& label)
{
    const QString code = subtitleLanguages::codeOf(label);
    return code.isEmpty() ? label.trimmed().toLower() : code;
}

QVariantMap toMap(const TrackMemory::Pick& p)
{
    return {{"off", p.off}, {"language", p.language}, {"title", p.title}, {"external", p.external}, {"picture", p.picture}};
}

TrackMemory::Pick fromMap(const QVariantMap& m)
{
    return {m.value("off").toBool(), m.value("language").toString(), m.value("title").toString(),
            m.value("external").toBool(), m.value("picture").toBool()};
}

} // namespace

TrackMemory::TrackMemory(LibraryDatabase& storage, PlaybackSession& session, CatalogBrowser& browser, QObject* parent)
    : QObject(parent), m_storage(storage), m_session(session), m_browser(browser)
{
    connect(&session, &PlaybackSession::trackPicked, this, &TrackMemory::onPicked);
    connect(&session, &PlaybackSession::tracksChanged, this, &TrackMemory::apply);
    // An episode opened from Continue Watching learns its show a moment
    // after it starts.
    connect(&browser, &CatalogBrowser::playingShowChanged, this, &TrackMemory::apply);
    connect(&storage, &LibraryDatabase::historyCleared, this, [this] {
        m_unsaved.clear();
        m_storage.setSetting(kSettingKey, QVariantMap());
    });
}

std::optional<int> TrackMemory::bestMatch(const QList<Track>& tracks, Track::Type type, const Pick& pick)
{
    if (pick.off)
        return -1;
    const QString language = languageCode(pick.language);
    std::optional<int> best;
    int bestScore = -1;
    for (const Track& t : tracks) {
        if (t.type != type)
            continue;
        // The language must be the same (when the pick had one); the name,
        // where the file came from and text or pictures only break a tie.
        if (!language.isEmpty() && languageCode(t.language.isEmpty() ? t.title : t.language) != language)
            continue;
        if (language.isEmpty() && (pick.title.isEmpty() || t.title != pick.title))
            continue;
        const int score = (!pick.title.isEmpty() && t.title == pick.title ? 4 : 0) + (t.external == pick.external ? 2 : 0)
                          + (t.isPicture() == pick.picture ? 1 : 0);
        if (score > bestScore) {
            bestScore = score;
            best = t.id;
        }
    }
    return best;
}

QString TrackMemory::showKey() const
{
    const auto& show = m_browser.playingShow();
    if (!show || show->videos.isEmpty() || show->preview.id.isEmpty())
        return {};
    return show->preview.adapter + QLatin1Char(':') + show->preview.id;
}

QVariantMap TrackMemory::picks() const
{
    return m_storage.keepsHistory() ? m_storage.setting(kSettingKey).toMap() : m_unsaved;
}

void TrackMemory::setPicks(const QVariantMap& all)
{
    if (m_storage.keepsHistory())
        m_storage.setSetting(kSettingKey, all);
    else
        m_unsaved = all;
}

void TrackMemory::onPicked(bool subtitle, int id)
{
    if (m_applying)
        return;
    // The person chose in this episode: nothing more is changed for them.
    (subtitle ? m_subtitleDone : m_audioDone) = true;
    const QString show = showKey();
    if (show.isEmpty())
        return;
    Pick pick;
    if (id < 0) {
        if (!subtitle)
            return;
        pick.off = true;
    } else {
        const Track::Type type = subtitle ? Track::Type::Subtitle : Track::Type::Audio;
        const QList<Track> tracks = m_session.tracks();
        const auto t = std::find_if(tracks.begin(), tracks.end(), [&](const Track& x) { return x.type == type && x.id == id; });
        if (t == tracks.end())
            return;
        pick.language = t->language.isEmpty() ? QString() : languageCode(t->language);
        pick.title = t->title;
        pick.external = t->external;
        pick.picture = t->isPicture();
        if (!pick.isSet())
            return;
    }
    QVariantMap all = picks();
    QVariantMap entry = all.take(show).toMap();
    entry.insert(subtitle ? "subtitle" : "audio", toMap(pick));
    entry.insert("at", QDateTime::currentSecsSinceEpoch());
    all.insert(show, entry);
    const auto older = [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("at").toLongLong() < b.toMap().value("at").toLongLong();
    };
    while (all.size() > kMaxShows)
        all.erase(std::min_element(all.begin(), all.end(), older));
    setPicks(all);
}

void TrackMemory::apply()
{
    if (m_session.source() != m_item) {
        m_item = m_session.source();
        m_audioDone = m_subtitleDone = false;
    }
    if ((m_audioDone && m_subtitleDone) || !m_session.hasMedia())
        return;
    const QString show = showKey();
    if (show.isEmpty())
        return;
    const QVariantMap picked = picks().value(show).toMap();
    m_applying = true;
    for (const bool subtitle : {false, true}) {
        bool& done = subtitle ? m_subtitleDone : m_audioDone;
        if (done)
            continue;
        const Pick pick = fromMap(picked.value(subtitle ? "subtitle" : "audio").toMap());
        if (!pick.isSet()) {
            done = true;
            continue;
        }
        const Track::Type type = subtitle ? Track::Type::Subtitle : Track::Type::Audio;
        const std::optional<int> id = bestMatch(m_session.tracks(), type, pick);
        if (!id)
            continue;   // an add-on's subtitles can still come
        done = true;
        if (*id == (subtitle ? m_session.subtitleTrack() : m_session.audioTrack()))
            continue;
        qCInfo(lcStorage) << (subtitle ? "Subtitles" : "Audio") << "as picked earlier in the show:" << *id;
        subtitle ? m_session.setSubtitleTrack(*id) : m_session.setAudioTrack(*id);
    }
    m_applying = false;
}

} // namespace cj
