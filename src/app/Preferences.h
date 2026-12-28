#pragma once
// App-wide preferences the UI edits that are not part of playback: where and
// how torrents are stored. Saved in the app's database. Exposed to QML as
// `preferences`.
//
// The torrent engine reads these once at start, so changes apply the next
// time the app opens; `restartNeeded` says when that is the case.

#include "Common.h"

namespace cj {

class LibraryDatabase;

// A setting that is saved the moment it changes: its key in the database and
// what it is until the person changes it.
#define CJ_SETTING(Type, name, set, changed, key, fallback)                                      \
    Q_PROPERTY(Type name READ name WRITE set NOTIFY changed)                                     \
public:                                                                                          \
    void set(cj::In<Type> value) { change(m_##name, value, u"" key ""_s, &Preferences::changed); } \
    CJ_MEMBER(Type, name, stored(u"" key ""_s, fallback).value<Type>())

// A setting that is one of a few words; the first is the default.
#define CJ_CHOICE(name, set, changed, key, ...)                                                  \
    Q_PROPERTY(QString name READ name WRITE set NOTIFY changed)                                  \
public:                                                                                          \
    void set(const QString& word)                                                                \
    {                                                                                            \
        if (QStringList{__VA_ARGS__}.contains(word))                                             \
            change(m_##name, word, u"" key ""_s, &Preferences::changed);                         \
    }                                                                                            \
    CJ_MEMBER(QString, name, storedWord(u"" key ""_s, {__VA_ARGS__}))

class Preferences : public QObject
{
    Q_OBJECT
    // Declared first: the settings below start from it.
    LibraryDatabase& m_storage;

    CJ_PROPERTY(bool, torrentsInMemory, setTorrentsInMemory, changed)
    CJ_PROPERTY(int, memoryCapMB, setMemoryCapMB, changed, 1024)
    CJ_PROPERTY(int, diskCacheGB, setDiskCacheGB, changed, 10)
    Q_PROPERTY(QString cacheFolder READ cacheFolder NOTIFY changed)
    Q_PROPERTY(bool customCacheFolder READ customCacheFolder NOTIFY changed)
    Q_PROPERTY(bool restartNeeded READ restartNeeded NOTIFY changed)
    // Which third parties the app may contact. All off until the person has
    // answered the first-run screen; each applies at once.
    CJ_VALUE(bool, privacyChosen, privacyChanged)
    // The default add-ons: WikiMaze (lists, details and search) and Public
    // Domain Movies (public-domain films and their torrents).
    CJ_PROPERTY(bool, useCatalogAddon, setUseCatalogAddon, privacyChanged)
    // The DHT and discovery on the local network, to find more peers.
    CJ_PROPERTY(bool, useDht, setUseDht, privacyChanged)
    // The app's own list of open trackers, added to public torrents.
    CJ_PROPERTY(bool, usePublicTrackers, setUsePublicTrackers, privacyChanged)
    // Asking the router to open a port (UPnP, NAT-PMP).
    CJ_PROPERTY(bool, usePortMapping, setUsePortMapping, privacyChanged)
    // Playing torrents at all. Off: the torrent engine never starts.
    CJ_PROPERTY(bool, useTorrents, setUseTorrents, privacyChanged)
    // Sending pieces of a torrent to other peers while it plays. Off until
    // the person turns it on; applies at once.
    CJ_PROPERTY(bool, allowUploads, setAllowUploads, privacyChanged)
    // The answers saved before the screen was last changed, to start it from
    // when it asks again: {catalogAddon, dht, trackers, portMapping}.
    CJ_CONSTANT(QVariantMap, earlierChoices)
    // The look: "dark" (olive), "oled" or "bright", and the colours the
    // person changed in each, as {mode: {accent, canvas, panel, text}}.
    CJ_PROPERTY(QString, colorMode, setColorMode, themeChanged)
    CJ_PROPERTY(QVariantMap, colorEdits, setColorEdits, themeChanged)
    CJ_SETTING(bool, screenshots, setScreenshots, screenshotsChanged, "ui/screenshots", true)
    // The next-episode card counts down and plays the next episode, asking
    // the add-ons for its streams by itself. Off until switched on: no
    // stream search the person did not ask for (Tomer, 2026-11-15).
    CJ_SETTING(bool, autoNextEpisode, setAutoNextEpisode, autoNextEpisodeChanged, "player/autoNextEpisode", false)
    // A TV remote (Tomer, 2026-12-25): its Back button goes back in the app
    // (closes a panel, the bar, the video, a page) instead of leaving it;
    // and in the player Up from the bar's buttons stops on the time bar,
    // where left and right then jump.
    CJ_SETTING(bool, remoteBack, setRemoteBack, remoteChanged, "input/remoteBack", true)
    CJ_SETTING(bool, upToSeekBar, setUpToSeekBar, remoteChanged, "input/upToSeekBar", true)
    // What a TV box has little power for (Tomer, 2026-12-25): off on Android
    // TV unless switched on; the light version has none of it.
    CJ_SETTING(bool, tvAnimations, setTvAnimations, tvEffectsChanged, "tv/animations", false)
    CJ_SETTING(bool, tvPosterEffects, setTvPosterEffects, tvEffectsChanged, "tv/posterEffects", false)
    CJ_SETTING(bool, tvUpscaling, setTvUpscaling, tvEffectsChanged, "tv/upscaling", false)
    // The upscaler badge over the video (top left).
    CJ_SETTING(bool, showUpscalerBadge, setShowUpscalerBadge, upscalerBadgeChanged, "ui/showUpscalerBadge", true)
    // How strong the fade behind the player's controls is. With white or
    // near-white panels the controls turn charcoal, unless this is on.
    CJ_CHOICE(playerHalo, setPlayerHalo, playerHaloChanged, "ui/playerHalo", u"full"_s, u"half"_s, u"little"_s, u"off"_s)
    // How big the whole interface is: "auto" (follows the window's size, and
    // a TV's distance when the screen reports 45 inch or more), "tv" (the
    // same, always as for a TV) or a fixed percent ("90" to "250"). See
    // docs/GUI_SCALING.md.
    CJ_CHOICE(interfaceSize, setInterfaceSize, interfaceSizeChanged, "ui/interfaceSize", u"auto"_s, u"tv"_s, u"90"_s,
              u"100"_s, u"115"_s, u"130"_s, u"150"_s, u"175"_s, u"200"_s, u"250"_s)
    // Opening a movie asks the add-ons for its streams at once, without the
    // Find streams button. Off unless the person turns it on (the button is
    // the deliberate step; see docs/PRIVACY.md).
    CJ_SETTING(bool, findStreamsAutomatically, setFindStreamsAutomatically, findStreamsAutomaticallyChanged,
               "streams/findAutomatically", false)
    // Touch vibration on Android (on by default; Android still plays it only
    // when the phone's own touch vibration is on). Tomer, 2026-12-14.
    CJ_SETTING(bool, vibration, setVibration, vibrationChanged, "interface/vibration", true)
    // Windows: mpv draws the video in a window of its own under the app
    // window, about half the graphics load (docs/NATIVE_VIDEO.md). On unless
    // switched off (Tomer, 2026-12-13: lighter than VLC on Intel). Read at
    // start; `nativeVideoRestartNeeded` until the app opens again.
    CJ_SETTING(bool, nativeVideo, setNativeVideo, nativeVideoChanged, "video/nativeWindow", true)
    Q_PROPERTY(bool nativeVideoRestartNeeded READ nativeVideoRestartNeeded NOTIFY nativeVideoChanged)
    // Settings > Subtitles: put the ticked languages first and turn one on.
    // Off: the add-ons' subtitles in the order they sent, none turned on.
    CJ_SETTING(bool, subtitleLanguagesFirst, setSubtitleLanguagesFirst, subtitleLanguagesFirstChanged,
               "subtitles/languagesFirst", true)
    // Discover shows what a title is while the pointer rests on its poster.
    CJ_SETTING(bool, discoverPreviews, setDiscoverPreviews, discoverPreviewsChanged, "ui/discoverPreviews", true)
    // "" until picked; else a code from Languages (src/app/Languages.h).
    CJ_SETTING(QString, language, setLanguage, languageChanged, "ui/language", QString())
    // The side bar folded to its icons by its own button (a narrow window
    // shows only the icons anyway).
    CJ_SETTING(bool, sideBarCollapsed, setSideBarCollapsed, sideBarCollapsedChanged, "ui/sideBarCollapsed", false)
    // Subtitle languages shown from add-ons (OpenSubtitles' codes, see
    // SubtitleLanguages.h). At first WikiMaze's 11 languages.
    CJ_PROPERTY(QStringList, subtitleLanguages, setSubtitleLanguages, subtitleLanguagesChanged)
    // The Library page's saved row: "added" (newest first), "name" or
    // "watched" (last played first), and the type shown ("" = all, "movie",
    // "series").
    CJ_CHOICE(librarySort, setLibrarySort, libraryViewChanged, "ui/librarySort", u"added"_s, u"name"_s, u"watched"_s)
    CJ_CHOICE(libraryType, setLibraryType, libraryViewChanged, "ui/libraryType", QString(), u"movie"_s, u"series"_s)
    // Palettes the person named and saved: [{name, accent, canvas, panel, text}].
    CJ_VALUE(QVariantList, savedPalettes, savedPalettesChanged)

public:
    // defaultCacheFolder: the torrent cache under the app's cache folder.
    Preferences(LibraryDatabase& storage, const QString& defaultCacheFolder, QObject* parent = nullptr);

    QString cacheFolder() const;   // as a path, native separators
    bool customCacheFolder() const { return !m_cacheFolder.isEmpty(); }
    bool restartNeeded() const;
    bool nativeVideoRestartNeeded() const { return m_nativeVideo != m_nativeVideoAtStart; }

    // The first-run screen's answer: records every choice and that the
    // person has chosen. Nothing is applied before this.
    Q_INVOKABLE void choosePrivacy(bool catalogAddon, bool dht, bool publicTrackers, bool portMapping,
                                   bool torrents = false, bool uploads = false);
    Q_INVOKABLE void setSubtitleLanguage(const QString& code, bool ticked);
    // Every language to pick from: [{code, name}], English first.
    Q_INVOKABLE QVariantList subtitleLanguageChoices() const;
    // Adds a palette under `name` (one of the same name is replaced). ""
    // or what went wrong.
    Q_INVOKABLE QString savePalette(const QString& name, const QVariantMap& colors);
    Q_INVOKABLE void removePalette(const QString& name);
    Q_INVOKABLE void setTheme(const QString& mode, const QVariantMap& edits);
    // The four colours (accent, canvas, panel, text) to a small JSON file,
    // and back: an import is saved under its name and becomes the Custom
    // mode. "" or what went wrong.
    Q_INVOKABLE QString exportColors(const QUrl& file, const QString& name, const QVariantMap& colors) const;
    Q_INVOKABLE QString importColors(const QUrl& file);

    Q_INVOKABLE void setCacheFolder(const QUrl& folder);
    Q_INVOKABLE void resetCacheFolder();

    // What the running engine uses: call once at start, before the engine.
    bool startInMemory() const { return m_started.inMemory; }
    qint64 startMemoryCapBytes() const { return qint64(m_started.memoryCapMB) * 1024 * 1024; }
    qint64 startDiskCacheBytes() const { return qint64(m_started.diskCacheGB) * 1024 * 1024 * 1024; }
    QString startCacheFolder() const { return m_started.folder; }

signals:
    void changed();
    // Any of the four choices, or that they were made.
    void privacyChanged();
    // The catalog add-on went from off to on or back: install or remove it.
    void catalogAddonChoiceChanged(bool on);
    void themeChanged();
    void upscalerBadgeChanged();
    void screenshotsChanged();
    void autoNextEpisodeChanged();
    void remoteChanged();
    void tvEffectsChanged();
    void playerHaloChanged();
    void interfaceSizeChanged();
    void savedPalettesChanged();
    void findStreamsAutomaticallyChanged();
    void vibrationChanged();
    void nativeVideoChanged();
    void subtitleLanguagesFirstChanged();
    void discoverPreviewsChanged();
    void languageChanged();
    void sideBarCollapsedChanged();
    void libraryViewChanged();
    void subtitleLanguagesChanged();

private:
    QVariant stored(const QString& key, const QVariant& fallback) const;
    void store(const QString& key, const QVariant& value);
    QString storedWord(const QString& key, const QStringList& words) const;
    // Sets one setting, saves it and tells the screens, if it is new.
    template <typename T>
    void change(T& field, const T& value, const QString& key, void (Preferences::*changed)())
    {
        if (!assign(field, value))
            return;
        store(key, value);
        emit (this->*changed)();
    }
    void save();
    void savePrivacy(bool catalogBefore);
    void storePalettes();
    qsizetype paletteNamed(const QString& name, Qt::CaseSensitivity cs) const;
    QString effectiveFolder() const;

    QString m_defaultFolder;
    QString m_cacheFolder;  // empty = default
    const bool m_nativeVideoAtStart = m_nativeVideo;
    struct Started { bool inMemory; int memoryCapMB; int diskCacheGB; QString folder; } m_started;
};

} // namespace cj
