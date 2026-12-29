#pragma once
// Everything the app is made of except the window: the database, the
// preferences, the PlaybackSession and how it is wired to the torrent transport, the
// source adapters, the browse model, the library and the caches. main()
// builds one around the real mpv target; tests build one around a fake.
//
// Built in two steps, because the torrent transport has to exist before mpv
// (mpv is handed its stream protocol) yet takes its settings from the
// preferences:
//
//   PlayerApplication core(dataDir, cacheDir);                // database, preferences
//   TorrentTransport torrents(core.brokerSettings());
//   MpvPlayer target;
//   core.start(&target, torrents);                  // the rest

#include "BrokerTypes.h"

class QQmlContext;

namespace cj {

class CatalogBrowser;
class Caches;
class DesktopIntegration;
class LinkInbox;
class Downloads;
class DeviceScreen;
class FileList;
class InputRouter;
class GraphicsCards;
class Library;
class LocalLibrary;
class PlaybackTarget;
class Preferences;
class PlaybackSession;
class SleepBlocker;
class LibraryDatabase;
class StremioAdapter;
class LiveGuide;
class TorrentTransport;
class PackedTransport;
class ScopedHttp;
class Casting;
class Languages;
class ReleaseCalendar;
class TrackMemory;
class ExternalPlayer;

class PlayerApplication : public QObject
{
    Q_OBJECT

public:
    // The window is laid out left to right, in English. Under a right-to-left
    // system language (Hebrew, Arabic) Qt would mirror every row and control.
    // Call before the window loads.
    static void useLeftToRight();

    // The database lives in dataDir; torrents and images are cached under
    // cacheDir unless the preferences say otherwise.
    PlayerApplication(const QString& dataDir, const QString& cacheDir, QObject* parent = nullptr);
    ~PlayerApplication() override;

    // Torrent storage as the preferences were at start.
    BrokerSettings brokerSettings() const;

    // Builds the PlaybackSession around `target` and everything that depends on it.
    // `registerTorrents`: the transport was added to the target as a stream
    // protocol, so magnet links can be resolved.
    // packed: archives and Usenet (src/packed), when the target plays them.
    // http: mpv's web reader, which casting uses for links with credentials.
    void start(PlaybackTarget* target, TorrentTransport& torrents, bool registerTorrents,
               PackedTransport* packed = nullptr, ScopedHttp* http = nullptr);

    // The C++ classes the screens create or name. They have a module of their
    // own: sharing the QML files' URI made Qt 6.12 call "CorporalJackie"
    // ambiguous in the packaged app. The video item ("VideoSurface") is
    // main()'s to add, or a test's stand-in.
    static constexpr auto kQmlModule = "CorporalJackie.Player";
    static void registerQmlTypes();
    // Gives QML its context properties: session, browser, preferences,
    // library, caches, downloads, desktop, inbox, appVersion and nativeVideo.
    void exposeTo(QQmlContext* context) const;
    // This run's video is drawn by mpv in a window under the app window
    // (docs/NATIVE_VIDEO.md), so the app window is see-through there.
    // Set before exposeTo().
    void setNativeVideo(bool on) { m_nativeVideo = on; }
    bool nativeVideo() const { return m_nativeVideo; }

    // Records where playback is and stops the torrent waits; call when the
    // app is about to quit.
    void shutDown();

    LibraryDatabase& storage() const { return *m_storage; }
    Preferences& preferences() const { return *m_preferences; }
    ExternalPlayer& externalPlayer() const { return *m_externalPlayer; }
    Casting& casting() const { return *m_casting; }
    GraphicsCards& graphics() const { return *m_graphics; }
    // The saved upscaler needs the other graphics card: moves the app's
    // preference there. True when the app must start again for it.
    bool moveToUpscalerCard();
    PlaybackSession& session() const { return *m_session; }
    StremioAdapter& addons() const { return *m_addons; }
    LocalLibrary& localFiles() const { return *m_localFiles; }
    CatalogBrowser& browser() const { return *m_browser; }
    LiveGuide& liveGuide() const { return *m_liveGuide; }
    Library& library() const { return *m_library; }
    ReleaseCalendar& calendar() const { return *m_calendar; }
    Caches& caches() const { return *m_caches; }
    Downloads& downloads() const { return *m_downloads; }
    DesktopIntegration& desktop() const { return *m_desktop; }
    LinkInbox& inbox() const { return *m_inbox; }
    InputRouter& input() const { return *m_input; }

    // The database key that records the one-time copy of older settings.
    static constexpr auto kImportedOldSettings = "app/importedOldSettings";

private:
    void importOldSettings();
    void restorePlaybackSettings();
    void restoreSources();
    void matchDefaultAddonsUntilChosen();
    void retireCinemeta(bool always);
    void syncDefaultAddon(bool on);

    QString m_dataDir;
    QString m_cacheDir;
    TorrentTransport* m_torrents = nullptr;
    PackedTransport* m_packed = nullptr;
    bool m_nativeVideo = false;
    // Destroyed in reverse: the library and browser go before the PlaybackSession,
    // the PlaybackSession before the adapters' data, the database last.
    std::unique_ptr<LibraryDatabase> m_storage;
    std::unique_ptr<Preferences> m_preferences;
    std::unique_ptr<PlaybackSession> m_session;
    std::unique_ptr<SleepBlocker> m_sleepBlocker;
    std::unique_ptr<StremioAdapter> m_addons;
    std::unique_ptr<LocalLibrary> m_localFiles;
    std::unique_ptr<CatalogBrowser> m_browser;
    std::unique_ptr<Library> m_library;
    std::unique_ptr<TrackMemory> m_trackMemory;
    std::unique_ptr<Languages> m_languages;
    std::unique_ptr<ReleaseCalendar> m_calendar;
    std::unique_ptr<ExternalPlayer> m_externalPlayer;
    std::unique_ptr<Casting> m_casting;
    std::unique_ptr<LiveGuide> m_liveGuide;
    std::unique_ptr<Caches> m_caches;
    std::unique_ptr<GraphicsCards> m_graphics;
    std::unique_ptr<DeviceScreen> m_deviceScreen;
    std::unique_ptr<FileList> m_fileList;
    std::unique_ptr<DesktopIntegration> m_desktop;
    std::unique_ptr<LinkInbox> m_inbox;
    std::unique_ptr<InputRouter> m_input;
    // First to go: its torrent readers must let go before anything else.
    std::unique_ptr<Downloads> m_downloads;
};

} // namespace cj
