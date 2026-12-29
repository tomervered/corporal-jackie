#pragma once
// The audio and subtitle tracks picked in a series, carried to its next
// episodes (as Stremio does). A pick is kept per show: the track's language
// and name, or subtitles off. When another episode of the show loads, the
// track that matches best is chosen, the language first and then the name;
// nothing is chosen when no track has the language, and the person's own
// picks in that episode always win.
//
// Kept in the app's database, on this device only, and only while watch
// history is kept (it names the shows watched); cleared with the history.

#include "PlaybackTypes.h"

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantMap>

#include <optional>

namespace cj {

class CatalogBrowser;
class LibraryDatabase;
class PlaybackSession;

class TrackMemory : public QObject
{
    Q_OBJECT
public:
    TrackMemory(LibraryDatabase& storage, PlaybackSession& session, CatalogBrowser& browser, QObject* parent = nullptr);

    static const QString kSettingKey;   // in the settings table: {show key: pick}

    // What is kept of a pick.
    struct Pick {
        bool off = false;   // subtitles: none
        QString language;
        QString title;
        bool external = false;
        bool picture = false;
        bool isSet() const { return off || !language.isEmpty() || !title.isEmpty(); }
    };
    // The track of `type` among `tracks` that matches `pick` best: its id
    // (-1 for "off"), or nothing when none fits.
    static std::optional<int> bestMatch(const QList<Track>& tracks, Track::Type type, const Pick& pick);

private:
    void onPicked(bool subtitle, int id);
    void apply();
    QString showKey() const;
    // {show key: {audio, subtitle, at}}; kept in memory only with history off.
    QVariantMap picks() const;
    void setPicks(const QVariantMap& all);

    LibraryDatabase& m_storage;
    PlaybackSession& m_session;
    CatalogBrowser& m_browser;
    QVariantMap m_unsaved;     // with history off: this run only
    // The item now playing: what was set for it already.
    QUrl m_item;
    bool m_audioDone = false;
    bool m_subtitleDone = false;
    bool m_applying = false;
};

} // namespace cj
