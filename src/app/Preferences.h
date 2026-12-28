#pragma once
// App-wide preferences the UI edits that are not part of playback: where and
// how torrents are stored. Saved in the app's database. Exposed to QML as
// `preferences`.
//
// The torrent engine reads these once at start, so changes apply the next
// time the app opens; `restartNeeded` says when that is the case.

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QUrl>
#include <QVariantMap>

namespace cj {

class LibraryDatabase;
struct Choice;

class Preferences : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool torrentsInMemory READ torrentsInMemory WRITE setTorrentsInMemory NOTIFY changed)
    Q_PROPERTY(int memoryCapMB READ memoryCapMB WRITE setMemoryCapMB NOTIFY changed)
    Q_PROPERTY(int diskCacheGB READ diskCacheGB WRITE setDiskCacheGB NOTIFY changed)
    Q_PROPERTY(QString cacheFolder READ cacheFolder NOTIFY changed)
    Q_PROPERTY(bool customCacheFolder READ customCacheFolder NOTIFY changed)
    Q_PROPERTY(bool restartNeeded READ restartNeeded NOTIFY changed)
    // Which third parties the app may contact. All off until the person has
    // answered the first-run screen; each applies at once.
    Q_PROPERTY(bool privacyChosen READ privacyChosen NOTIFY privacyChanged)
    Q_PROPERTY(bool useCatalogAddon READ useCatalogAddon WRITE setUseCatalogAddon NOTIFY privacyChanged)
    Q_PROPERTY(bool useDht READ useDht WRITE setUseDht NOTIFY privacyChanged)
    Q_PROPERTY(bool usePublicTrackers READ usePublicTrackers WRITE setUsePublicTrackers NOTIFY privacyChanged)
    Q_PROPERTY(bool usePortMapping READ usePortMapping WRITE setUsePortMapping NOTIFY privacyChanged)
    // Playing torrents at all. Off: the torrent engine never starts.
    Q_PROPERTY(bool useTorrents READ useTorrents WRITE setUseTorrents NOTIFY privacyChanged)
    // Sending pieces of a torrent to other peers while it plays. Off until
    // the person turns it on; applies at once.
    Q_PROPERTY(bool allowUploads READ allowUploads WRITE setAllowUploads NOTIFY privacyChanged)
    // The answers saved before the screen was last changed, to start it from
    // when it asks again: {catalogAddon, dht, trackers, portMapping}.
    Q_PROPERTY(QVariantMap earlierChoices READ earlierChoices CONSTANT)
    // The look: "dark" (olive), "oled" or "bright", and the colours the
    // person changed in each, as {mode: {accent, canvas, panel, text}}.
    Q_PROPERTY(QString colorMode READ colorMode WRITE setColorMode NOTIFY themeChanged)
    Q_PROPERTY(QVariantMap colorEdits READ colorEdits WRITE setColorEdits NOTIFY themeChanged)
    // The upscaler badge over the video (top left).
    Q_PROPERTY(bool screenshots READ screenshots WRITE setScreenshots NOTIFY screenshotsChanged)
    // The next-episode card counts down and plays the next episode, asking
    // the add-ons for its streams by itself. Off until switched on: no
    // stream search the person did not ask for (Tomer, 2026-11-15).
    Q_PROPERTY(bool autoNextEpisode READ autoNextEpisode WRITE setAutoNextEpisode NOTIFY autoNextEpisodeChanged)
    // A TV remote (Tomer, 2026-12-25): its Back button goes back in the app
    // (closes a panel, the bar, the video, a page) instead of leaving it;
    // and in the player Up from the bar's buttons stops on the time bar,
    // where left and right then jump.
    Q_PROPERTY(bool remoteBack READ remoteBack WRITE setRemoteBack NOTIFY remoteChanged)
    Q_PROPERTY(bool upToSeekBar READ upToSeekBar WRITE setUpToSeekBar NOTIFY remoteChanged)
    // What a TV box has little power for (Tomer, 2026-12-25): off on Android
    // TV unless switched on; the light version has none of it.
    Q_PROPERTY(bool tvAnimations READ tvAnimations WRITE setTvAnimations NOTIFY tvEffectsChanged)
    Q_PROPERTY(bool tvPosterEffects READ tvPosterEffects WRITE setTvPosterEffects NOTIFY tvEffectsChanged)
    Q_PROPERTY(bool tvUpscaling READ tvUpscaling WRITE setTvUpscaling NOTIFY tvEffectsChanged)
    Q_PROPERTY(bool showUpscalerBadge READ showUpscalerBadge WRITE setShowUpscalerBadge NOTIFY upscalerBadgeChanged)
    // With white or near-white panels the player's controls turn charcoal,
    // unless this is on.
    Q_PROPERTY(QString playerHalo READ playerHalo WRITE setPlayerHalo NOTIFY playerHaloChanged)
    // How big the whole interface is: "auto" (follows the window's size, and
    // a TV's distance when the screen reports 45 inch or more), "tv" (the
    // same, always as for a TV) or a fixed percent ("90" to "250"). See
    // docs/GUI_SCALING.md.
    Q_PROPERTY(QString interfaceSize READ interfaceSize WRITE setInterfaceSize NOTIFY interfaceSizeChanged)
    // Opening a movie asks the add-ons for its streams at once, without the
    // Find streams button. Off unless the person turns it on (the button is
    // the deliberate step; see docs/PRIVACY.md).
    Q_PROPERTY(bool findStreamsAutomatically READ findStreamsAutomatically WRITE setFindStreamsAutomatically NOTIFY findStreamsAutomaticallyChanged)
    // Touch vibration on Android (on by default; Android still plays it only
    // when the phone's own touch vibration is on). Tomer, 2026-12-14.
    Q_PROPERTY(bool vibration READ vibration WRITE setVibration NOTIFY vibrationChanged)
    // Windows: mpv draws the video in a window of its own under the app
    // window, about half the graphics load (docs/NATIVE_VIDEO.md). On unless
    // switched off (Tomer, 2026-12-13: lighter than VLC on Intel). Read at
    // start; `nativeVideoRestartNeeded` until the app opens again.
    Q_PROPERTY(bool nativeVideo READ nativeVideo WRITE setNativeVideo NOTIFY nativeVideoChanged)
    Q_PROPERTY(bool nativeVideoRestartNeeded READ nativeVideoRestartNeeded NOTIFY nativeVideoChanged)
    // Settings > Subtitles: put the ticked languages first and turn one on.
    // Off: the add-ons' subtitles in the order they sent, none turned on.
    Q_PROPERTY(bool subtitleLanguagesFirst READ subtitleLanguagesFirst WRITE setSubtitleLanguagesFirst NOTIFY subtitleLanguagesFirstChanged)
    // Discover shows what a title is while the pointer rests on its poster.
    Q_PROPERTY(bool discoverPreviews READ discoverPreviews WRITE setDiscoverPreviews NOTIFY discoverPreviewsChanged)
    // "" until picked; else a code from Languages (src/app/Languages.h).
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    // The side bar folded to its icons by its own button (a narrow window
    // shows only the icons anyway).
    Q_PROPERTY(bool sideBarCollapsed READ sideBarCollapsed WRITE setSideBarCollapsed NOTIFY sideBarCollapsedChanged)
    // Subtitle languages shown from add-ons (OpenSubtitles' codes, see
    // SubtitleLanguages.h). At first WikiMaze's 11 languages.
    Q_PROPERTY(QStringList subtitleLanguages READ subtitleLanguages WRITE setSubtitleLanguages NOTIFY subtitleLanguagesChanged)
    // The Library page's saved row: "added" (newest first), "name" or
    // "watched" (last played first), and the type shown ("" = all, "movie",
    // "series").
    Q_PROPERTY(QString librarySort READ librarySort WRITE setLibrarySort NOTIFY libraryViewChanged)
    Q_PROPERTY(QString libraryType READ libraryType WRITE setLibraryType NOTIFY libraryViewChanged)
    // Palettes the person named and saved: [{name, accent, canvas, panel, text}].
    Q_PROPERTY(QVariantList savedPalettes READ savedPalettes NOTIFY savedPalettesChanged)

public:
    // defaultCacheFolder: the torrent cache under the app's cache folder.
    Preferences(LibraryDatabase& storage, const QString& defaultCacheFolder, QObject* parent = nullptr);

    bool torrentsInMemory() const { return m_inMemory; }
    int memoryCapMB() const { return m_memoryCapMB; }
    int diskCacheGB() const { return m_diskCacheGB; }
    QString cacheFolder() const;   // as a path, native separators
    bool customCacheFolder() const { return !m_cacheFolder.isEmpty(); }
    bool restartNeeded() const;

    bool privacyChosen() const { return m_privacyChosen; }
    // The default add-ons: WikiMaze (lists, details and search) and Public
    // Domain Movies (public-domain films and their torrents).
    bool useCatalogAddon() const { return m_catalogAddon; }
    // The DHT and discovery on the local network, to find more peers.
    bool useDht() const { return m_dht; }
    // The app's own list of open trackers, added to public torrents.
    bool usePublicTrackers() const { return m_publicTrackers; }
    // Asking the router to open a port (UPnP, NAT-PMP).
    bool usePortMapping() const { return m_portMapping; }
    void setUseCatalogAddon(bool on);
    void setUseDht(bool on);
    void setUsePublicTrackers(bool on);
    void setUsePortMapping(bool on);
    bool useTorrents() const { return m_torrents; }
    void setUseTorrents(bool on);
    bool allowUploads() const { return m_uploads; }
    void setAllowUploads(bool on);
    QVariantMap earlierChoices() const { return m_earlier; }
    // The first-run screen's answer: records every choice and that the
    // person has chosen. Nothing is applied before this.
    Q_INVOKABLE void choosePrivacy(bool catalogAddon, bool dht, bool publicTrackers, bool portMapping,
                                   bool torrents = false, bool uploads = false);

    QString colorMode() const { return m_colorMode; }
    bool screenshots() const { return m_screenshots; }
    void setScreenshots(bool on);
    bool autoNextEpisode() const { return m_autoNextEpisode; }
    void setAutoNextEpisode(bool on);
    bool remoteBack() const { return m_remoteBack; }
    void setRemoteBack(bool on);
    bool upToSeekBar() const { return m_upToSeekBar; }
    void setUpToSeekBar(bool on);
    bool tvAnimations() const { return m_tvAnimations; }
    void setTvAnimations(bool on);
    bool tvPosterEffects() const { return m_tvPosterEffects; }
    void setTvPosterEffects(bool on);
    bool tvUpscaling() const { return m_tvUpscaling; }
    void setTvUpscaling(bool on);
    bool showUpscalerBadge() const { return m_upscalerBadge; }
    void setShowUpscalerBadge(bool on);
    // How strong the fade behind the player's controls is: full, half, little or off.
    QString playerHalo() const { return m_playerHalo; }
    void setPlayerHalo(const QString& level);
    QString interfaceSize() const { return m_interfaceSize; }
    void setInterfaceSize(const QString& size);
    bool findStreamsAutomatically() const { return m_findStreams; }
    bool vibration() const { return m_vibration; }
    bool nativeVideo() const { return m_nativeVideo; }
    void setNativeVideo(bool on);
    bool nativeVideoRestartNeeded() const { return m_nativeVideo != m_nativeVideoAtStart; }
    bool subtitleLanguagesFirst() const { return m_subtitleLanguagesFirst; }
    void setSubtitleLanguagesFirst(bool on);
    bool discoverPreviews() const { return m_discoverPreviews; }
    void setDiscoverPreviews(bool on);
    QString language() const { return m_language; }
    void setLanguage(const QString& code);
    bool sideBarCollapsed() const { return m_sideBarCollapsed; }
    void setSideBarCollapsed(bool on);
    QStringList subtitleLanguages() const { return m_subtitleLanguages; }
    void setSubtitleLanguages(const QStringList& codes);
    Q_INVOKABLE void setSubtitleLanguage(const QString& code, bool ticked);
    // Every language to pick from: [{code, name}], English first.
    Q_INVOKABLE QVariantList subtitleLanguageChoices() const;
    void setFindStreamsAutomatically(bool on);
    void setVibration(bool on);
    QString librarySort() const { return m_librarySort; }
    void setLibrarySort(const QString& sort);
    QString libraryType() const { return m_libraryType; }
    void setLibraryType(const QString& type);
    QVariantList savedPalettes() const { return m_savedPalettes; }
    // Adds a palette under `name` (one of the same name is replaced). ""
    // or what went wrong.
    Q_INVOKABLE QString savePalette(const QString& name, const QVariantMap& colors);
    Q_INVOKABLE void removePalette(const QString& name);
    void setColorMode(const QString& mode);
    QVariantMap colorEdits() const { return m_colorEdits; }
    void setColorEdits(const QVariantMap& edits);
    Q_INVOKABLE void setTheme(const QString& mode, const QVariantMap& edits);
    // The four colours (accent, canvas, panel, text) to a small JSON file,
    // and back: an import is saved under its name and becomes the Custom
    // mode. "" or what went wrong.
    Q_INVOKABLE QString exportColors(const QUrl& file, const QString& name, const QVariantMap& colors) const;
    Q_INVOKABLE QString importColors(const QUrl& file);

    void setTorrentsInMemory(bool on);
    void setMemoryCapMB(int mb);
    void setDiskCacheGB(int gb);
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
    template <typename T>
    void change(T& field, const T& value, const QString& key, void (Preferences::*changed)());
    void change(QString& field, const QString& word, const Choice& choice, void (Preferences::*changed)());
    void save();
    void savePrivacy(bool catalogBefore);
    QString effectiveFolder() const;

    LibraryDatabase& m_storage;
    QString m_defaultFolder;
    bool m_inMemory = false;
    int m_memoryCapMB = 1024;
    int m_diskCacheGB = 10;
    QString m_cacheFolder;  // empty = default
    bool m_privacyChosen = false;
    bool m_nativeVideo = true;
    bool m_nativeVideoAtStart = true;
    bool m_catalogAddon = false;
    bool m_dht = false;
    bool m_publicTrackers = false;
    bool m_portMapping = false;
    bool m_torrents = false;
    bool m_uploads = false;
    QVariantMap m_earlier;
    QString m_colorMode = QStringLiteral("dark");
    QVariantMap m_colorEdits;
    bool m_upscalerBadge = true;
    bool m_screenshots = true;
    bool m_autoNextEpisode = false;
    bool m_remoteBack = true;
    bool m_upToSeekBar = true;
    bool m_tvAnimations = false;
    bool m_tvPosterEffects = false;
    bool m_tvUpscaling = false;
    QString m_playerHalo = QStringLiteral("full");
    QString m_interfaceSize = QStringLiteral("auto");
    QVariantList m_savedPalettes;
    bool m_findStreams = false;
    bool m_vibration = true;
    bool m_subtitleLanguagesFirst = true;
    bool m_discoverPreviews = true;
    QString m_language;
    bool m_sideBarCollapsed = false;
    QString m_librarySort = QStringLiteral("added");
    QString m_libraryType;
    QStringList m_subtitleLanguages;
    void storePalettes();
    struct Started { bool inMemory; int memoryCapMB; int diskCacheGB; QString folder; } m_started;
};

} // namespace cj
