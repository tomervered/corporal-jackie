#include "PlayerApplication.h"

#include "AppInfo.h"
#include "CatalogBrowser.h"
#include "Caches.h"
#include "DeviceScreen.h"
#include "FileList.h"
#include "FilePicker.h"
#include "KeyedListModel.h"
#include "Casting.h"
#include "LightVersion.h"
#include "PlayerRing.h"
#include "InputRouter.h"
#include "DesktopIntegration.h"
#include "LinkInbox.h"
#include "Downloads.h"
#include "GraphicsCards.h"
#include "Library.h"
#include "LocalLibrary.h"
#include "Preferences.h"
#include "PlaybackSession.h"
#include "SleepBlocker.h"
#include "LibraryDatabase.h"
#include "LiveGuide.h"
#include "StremioAdapter.h"
#include "PackedTransport.h"
#include "TorrentTransport.h"
#include "Languages.h"
#include "ReleaseCalendar.h"
#include "TrackMemory.h"
#include "ExternalPlayer.h"

#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QSettings>

namespace cj {

namespace {
const QString kHwdec = u"playback/hwdec"_s;
const QString kUpscaler = u"playback/upscaler"_s;
const QString kUpscaleHeight = u"playback/upscaleHeight"_s;
const QString kIntelCopyback = u"playback/intelVsrCopyback"_s;
const QString kSubtitleStyle = u"subtitles/style"_s;
const QString kSubtitleScale = u"subtitles/scale"_s;
const QString kScreenFit = u"player/screenFit"_s;
const QString kCinemetaRetired = u"addons/cinemetaRetired"_s;
// Bumped when a default add-on is added, so installs that kept the defaults
// get the new one once. 2: Public Domain Movies (0.3.1).
const QString kDefaultsVersion = u"addons/defaultsVersion"_s;
constexpr int kDefaultAddonsVersion = 2;

QVariantMap styleToMap(const SubtitleStyle& s)
{
    return {{u"font"_s, s.font}, {u"color"_s, s.color},
            {u"outline"_s, s.outline}, {u"background"_s, s.background},
            {u"restyleAll"_s, s.restyleAll}};
}

SubtitleStyle styleFromMap(const QVariantMap& m)
{
    SubtitleStyle s;
    s.font = m.value(u"font"_s, s.font).toString();
    s.color = m.value(u"color"_s, s.color).toString();
    s.outline = m.value(u"outline"_s, s.outline).toDouble();
    s.background = m.value(u"background"_s, s.background).toInt();
    s.restyleAll = m.value(u"restyleAll"_s, s.restyleAll).toBool();
    return s;
}
} // namespace

void PlayerApplication::useLeftToRight()
{
    // Qt Quick's controls mirror themselves when the locale reads right to
    // left, whatever the application's direction: the locale changes too.
    // Sizes and numbers then read the same as the rest of the window.
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QGuiApplication::setLayoutDirection(Qt::LeftToRight);
}

PlayerApplication::PlayerApplication(const QString& dataDir, const QString& cacheDir, QObject* parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_cacheDir(cacheDir)
    , m_storage(std::make_unique<LibraryDatabase>(QDir(dataDir).filePath(u"corporal-jackie.sqlite"_s)))
{
    importOldSettings();
    m_preferences = std::make_unique<Preferences>(*m_storage, QDir(cacheDir).filePath(u"torrents"_s));
    m_graphics = std::make_unique<GraphicsCards>();
    // Kept for the next run, which runs on the card that has it.
    connect(m_graphics.get(), &GraphicsCards::upscalerPicked, this,
            [this](const QString& upscaler) { m_storage->setSetting(kUpscaler, upscaler); });
    m_deviceScreen = std::make_unique<DeviceScreen>();
    m_input = std::make_unique<InputRouter>();
    m_fileList = std::make_unique<FileList>();
    // An Android TV has no file window of its own.
    const auto pickFiles = [this] { FilePicker::setList(m_input->tvDevice() ? m_fileList.get() : nullptr); };
    pickFiles();
    connect(m_input.get(), &InputRouter::tvDeviceChanged, this, pickFiles);
    m_input->setRemoteBack(m_preferences->remoteBack());
    connect(m_preferences.get(), &Preferences::remoteChanged, this,
            [this] { m_input->setRemoteBack(m_preferences->remoteBack()); });
    m_desktop = std::make_unique<DesktopIntegration>(*m_storage, DesktopIntegration::places());
    m_inbox = std::make_unique<LinkInbox>(LinkInbox::serverName(dataDir), *m_preferences);
}

PlayerApplication::~PlayerApplication() { FilePicker::setList(nullptr); }

bool PlayerApplication::moveToUpscalerCard()
{
    return m_graphics->moveToCardFor(m_storage->setting(kUpscaler, u"off"_s).toString());
}

BrokerSettings PlayerApplication::brokerSettings() const
{
    BrokerSettings s;
    s.cacheDir = m_preferences->startCacheFolder();
    s.cacheCapBytes = m_preferences->startDiskCacheBytes();
    s.memoryOnly = m_preferences->startInMemory();
    s.memoryCapBytes = m_preferences->startMemoryCapBytes();
    // A 2 GB box with slow flash storage: a torrent written to it costs the
    // processor and holds up the whole box while the video plays (Tomer,
    // 2026-12-25). So never the disk, and a store that fits beside the video:
    // 48 MB ahead, 20 seconds of a usual 4K film.
    if (lightVersion()) {
        s.memoryOnly = true;
        s.memoryCapBytes = qint64(96) * 1024 * 1024;
        s.connectionsLimit = 60;
        s.weakDevice = true;
    }
    // What the person allowed (nothing until they answer the first-run
    // screen), as it is now: these apply while running.
    s.dht = m_preferences->useDht();
    s.localDiscovery = m_preferences->useDht();
    s.portMapping = m_preferences->usePortMapping();
    s.publicTrackers = m_preferences->usePublicTrackers();
    s.torrents = m_preferences->useTorrents();
    s.upload = m_preferences->allowUploads();
    return s;
}

void PlayerApplication::start(PlaybackTarget* target, TorrentTransport& torrents, bool registerTorrents,
                              PackedTransport* packed, ScopedHttp* http)
{
    m_torrents = &torrents;
    m_packed = packed;
    // The UI talks only to the PlaybackSession (rule 1).
    m_session = std::make_unique<PlaybackSession>(target);
    PlaybackSession* session = m_session.get();

    // Torrents while the person has not turned them on: refused here with
    // their own message (the transport refuses too, if one gets past).
    session->setSourceCheck([this](const PlayableSource& s) -> std::optional<std::pair<PlaybackError, QString>> {
        if (s.kind == PlayableSource::Kind::Torrent && !m_preferences->useTorrents())
            return std::pair{PlaybackError::TorrentsOff, u"Torrent playback is off."_s};
        return std::nullopt;
    });
    if (registerTorrents) {
        session->addSourceResolver([&torrents](const QString& input) { return torrents.resolve(input); });
        connect(session, &PlaybackSession::sourceChanged, &torrents, [session, &torrents] {
            torrents.setCurrent(session->source());
        });
        connect(session, &PlaybackSession::stateChanged, &torrents, [session, &torrents] {
            if (session->state() == PlaybackState::Idle)
                torrents.setCurrent({});
        });
        connect(session, &PlaybackSession::durationChanged, &torrents, [session, &torrents] {
            torrents.setDuration(session->duration());
        });
        connect(&torrents, &TorrentTransport::statusChanged, session, &PlaybackSession::setStreamStatus);
        connect(&torrents, &TorrentTransport::openFailed, session, &PlaybackSession::reportSourceError);
    }

    if (packed) {
        // Archives and Usenet posts: the plan an add-on's stream carries, or
        // a local .rar/.zip/.tar, becomes a cjpack:// link.
        session->addSourceResolver([packed](const QString& input) { return packed->resolve(input); });
        packed->setUsenetCacheBytes(lightVersion() ? 32ll * 1024 * 1024 : 96ll * 1024 * 1024);
        connect(session, &PlaybackSession::sourceChanged, packed, [session, packed] { packed->setCurrent(session->source()); });
        connect(session, &PlaybackSession::stateChanged, packed, [session, packed] {
            if (session->state() == PlaybackState::Idle)
                packed->setCurrent({});
        });
        connect(packed, &PackedTransport::statusChanged, session, &PlaybackSession::setStreamStatus);
        connect(packed, &PackedTransport::openFailed, session, &PlaybackSession::reportSourceError);
    }

    restorePlaybackSettings();

    m_sleepBlocker = std::make_unique<SleepBlocker>();
    connect(session, &PlaybackSession::stateChanged, this, [this] {
        m_sleepBlocker->setActive(m_session->state() == PlaybackState::Playing);
    });

    restoreSources();
    m_browser = std::make_unique<CatalogBrowser>(session);
    m_browser->setStremio(m_addons.get());
    m_browser->setLocal(m_localFiles.get());
    m_liveGuide = std::make_unique<LiveGuide>(*m_addons, *m_browser);
    // A YouTube adapter would be added here with m_browser->addAdapter().

    m_library = std::make_unique<Library>(*m_storage, *session, *m_browser);
    m_trackMemory = std::make_unique<TrackMemory>(*m_storage, *session, *m_browser);
    m_languages = std::make_unique<Languages>();
    // Never asked yet (a first run): the system's language, if we have it.
    if (m_preferences->language().isEmpty() && !m_preferences->privacyChosen())
        m_preferences->setLanguage(Languages::ofSystem());
    m_languages->use(m_preferences->language());
    connect(m_preferences.get(), &Preferences::languageChanged, this, [this] { m_languages->use(m_preferences->language()); });
    m_calendar = std::make_unique<ReleaseCalendar>(*m_storage, *m_browser);
    m_externalPlayer = std::make_unique<ExternalPlayer>(*session);
    m_casting = std::make_unique<Casting>(*session, *target, registerTorrents ? &torrents : nullptr, packed, http);
    // The choices apply as they are made.
    connect(m_preferences.get(), &Preferences::privacyChanged, this,
            [this] { m_torrents->setNetwork(brokerSettings()); });
    connect(m_preferences.get(), &Preferences::catalogAddonChoiceChanged, this, [this](bool on) { syncDefaultAddon(on); });

    m_caches = std::make_unique<Caches>(*m_storage, torrents, QDir(m_cacheDir).filePath(u"images"_s));

    // Saved videos go to a folder of their own in Downloads unless the
    // person picks another.
    QString downloadsHome = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (downloadsHome.isEmpty())
        downloadsHome = QDir::homePath();
    m_downloads = std::make_unique<Downloads>(*m_storage, *m_preferences, &torrents,
                                              QDir(downloadsHome).filePath(u"Corporal Jackie"_s));
    m_downloads->setBrowser(m_browser.get());
    m_downloads->setSession(session);
    // The download folder is scanned as lists of its own (Downloaded).
    LocalLibrary* local = m_localFiles.get();
    Downloads* downloads = m_downloads.get();
    local->setDownloadFolder(QDir::fromNativeSeparators(downloads->folder()));
    connect(downloads, &Downloads::folderChanged, local,
            [local, downloads] { local->setDownloadFolder(QDir::fromNativeSeparators(downloads->folder())); });
    connect(downloads, &Downloads::savedFilesChanged, local, [local] { local->rescan(); });
    m_browser->setSubtitleLanguages([this] { return m_preferences->subtitleLanguages(); },
                                    [this] { return m_preferences->subtitleLanguagesFirst(); });
    m_browser->setDownloadedFileLookup([this](const QString& videoId) { return m_downloads ? m_downloads->downloadedFile(videoId) : QString(); });
    // The same network choices as the stream engine (tests: loopback only).
    const auto network = [this, &torrents] {
        BrokerSettings n = brokerSettings();
        n.loopbackOnly = torrents.loopbackOnly();
        return n;
    };
    m_downloads->setNetwork(network());
    connect(m_preferences.get(), &Preferences::privacyChanged, this, [this, network] { m_downloads->setNetwork(network()); });
}

void PlayerApplication::registerQmlTypes()
{
    qmlRegisterType<KeyedListModel>(kQmlModule, 1, 0, "KeyedList");
    qmlRegisterType<FilePicker>(kQmlModule, 1, 0, "FilePicker");
    qmlRegisterType<PlayerRing>(kQmlModule, 1, 0, "PlayerRing");
    qmlRegisterUncreatableType<PlaybackSession>(kQmlModule, 1, 0, "Session", u"Use the app's session"_s);
    qmlRegisterUncreatableMetaObject(cj::staticMetaObject, kQmlModule, 1, 0, "Playback", u"Enums only"_s);
}

void PlayerApplication::exposeTo(QQmlContext* context) const
{
    context->setContextProperty(u"appVersion"_s, QString::fromLatin1(app::kVersion));
    context->setContextProperty(u"session"_s, m_session.get());
    context->setContextProperty(u"browser"_s, m_browser.get());
    context->setContextProperty(u"preferences"_s, m_preferences.get());
    context->setContextProperty(u"library"_s, m_library.get());
    context->setContextProperty(QStringLiteral("languages"), m_languages.get());
    connect(m_languages.get(), &Languages::changed, context->engine(), &QQmlEngine::retranslate);
    context->setContextProperty(QStringLiteral("calendar"), m_calendar.get());
    context->setContextProperty(u"externalPlayer"_s, m_externalPlayer.get());
    context->setContextProperty(u"cast"_s, m_casting.get());
    context->setContextProperty(u"liveGuide"_s, m_liveGuide.get());
    context->setContextProperty(u"caches"_s, m_caches.get());
    context->setContextProperty(u"downloads"_s, m_downloads.get());
    context->setContextProperty(u"graphics"_s, m_graphics.get());
    context->setContextProperty(u"deviceScreen"_s, m_deviceScreen.get());
    context->setContextProperty(u"fileList"_s, m_fileList.get());
    context->setContextProperty(u"desktop"_s, m_desktop.get());
    context->setContextProperty(u"inbox"_s, m_inbox.get());
    // Gamepads, TV remotes, focus mode (docs/CONTROLLERS.md).
    context->setContextProperty(u"input"_s, m_input.get());
    // The video is drawn in a window under this one (docs/NATIVE_VIDEO.md).
    context->setContextProperty(u"nativeVideo"_s, m_nativeVideo);
    // The light version (LightVersion.h): Theme.light.
    context->setContextProperty(u"lightVersion"_s, lightVersion());
}

void PlayerApplication::shutDown()
{
    if (m_library)
        m_library->saveNow();
    if (m_caches)
        m_caches->stop();
    // Before the torrent transport's abort: the downloads' readers let go.
    if (m_downloads)
        m_downloads->stop();
    // mpv waits for its streams when it shuts down; a torrent still looking
    // for peers must not hold that up.
    if (m_torrents)
        m_torrents->abort();
    if (m_packed)
        m_packed->abort();  // a Usenet post or a web archive still opening, too
}

// The default add-ons (WikiMaze and Public Domain Movies) come installed:
// until the person answers the first-run screen, the list matches that
// screen's switch, which starts on unless they said no to it before. Nothing
// is asked of them before the answer (Pages and main.cpp wait for it).
void PlayerApplication::matchDefaultAddonsUntilChosen()
{
    if (!m_preferences->privacyChosen())
        syncDefaultAddon(m_preferences->earlierChoices().value(u"catalogAddon"_s).toBool());
}

// Cinemeta (Stremio's server) was the default add-on before WikiMaze. An
// install from that time loses it once, at its first start with this
// version; an imported list always does. Pasting its link adds it again.
void PlayerApplication::retireCinemeta(bool always)
{
    if (!always && m_storage->setting(kCinemetaRetired, false).toBool())
        return;
    m_addons->uninstall(QString::fromLatin1(StremioAdapter::kCinemetaId));
    m_storage->setSetting(kCinemetaRetired, true);
}

void PlayerApplication::syncDefaultAddon(bool on)
{
    if (on)
        m_addons->installDefaults();
    else
        m_addons->uninstallDefaults();
}

// Hardware decoding, the upscaler and the subtitle look, kept between runs.
// An upscaler this computer can no longer run (a new graphics card) stays off.
void PlayerApplication::restorePlaybackSettings()
{
    PlaybackSession* session = m_session.get();
    LibraryDatabase* storage = m_storage.get();
    session->setHardwareDecoding(storage->setting(kHwdec, true).toBool());
    session->setIntelVsrCopyback(storage->setting(kIntelCopyback, true).toBool());
    session->setUpscaleHeight(storage->setting(kUpscaleHeight, 0).toInt());
    session->setUpscaler(storage->setting(kUpscaler, u"off"_s).toString());
    session->setSubtitleStyle(styleFromMap(storage->setting(kSubtitleStyle).toMap()));
    session->setSubtitleScale(storage->setting(kSubtitleScale, 1.0).toDouble());
    session->setScreenFit(storage->setting(kScreenFit).toString());

    connect(session, &PlaybackSession::hardwareDecodingChanged, this,
            [session, storage] { storage->setSetting(kHwdec, session->hardwareDecoding()); });
    connect(session, &PlaybackSession::upscalerChanged, this, [session, storage] {
        storage->setSetting(kUpscaler, session->upscaler());
        storage->setSetting(kUpscaleHeight, session->upscaleHeight());
    });
    connect(session, &PlaybackSession::intelVsrCopybackChanged, this,
            [session, storage] { storage->setSetting(kIntelCopyback, session->intelVsrCopyback()); });
    connect(session, &PlaybackSession::subtitleStyleChanged, this,
            [session, storage] { storage->setSetting(kSubtitleStyle, styleToMap(session->subtitleStyle())); });
    connect(session, &PlaybackSession::subtitleScaleChanged, this,
            [session, storage] { storage->setSetting(kSubtitleScale, session->subtitleScale()); });
    connect(session, &PlaybackSession::screenFitChanged, this,
            [session, storage] { storage->setSetting(kScreenFit, session->screenFit()); });
}

// The add-on and folder lists live in the database; a fresh install starts
// with the default add-ons. Changes are saved as they happen, and an import reloads them.
void PlayerApplication::restoreSources()
{
    LibraryDatabase* storage = m_storage.get();
    m_addons = std::make_unique<StremioAdapter>();
    StremioAdapter* addons = m_addons.get();
    if (const auto stored = storage->addons())
        addons->restore(*stored);
    retireCinemeta(false);
    matchDefaultAddonsUntilChosen();
    // An install that said yes to the defaults before Public Domain Movies
    // joined them gets it once; one that removed it later keeps it removed.
    if (storage->setting(kDefaultsVersion, 1).toInt() < kDefaultAddonsVersion) {
        if (m_preferences->privacyChosen() && m_preferences->useCatalogAddon())
            addons->installDefaults({QString::fromLatin1(StremioAdapter::kPublicDomainId)});
        storage->setSetting(kDefaultsVersion, kDefaultAddonsVersion);
    }
    storage->saveAddons(addons->storedList());
    connect(addons, &StremioAdapter::addonsChanged, storage, [storage, addons] { storage->saveAddons(addons->storedList()); });

    m_localFiles = std::make_unique<LocalLibrary>();
    LocalLibrary* local = m_localFiles.get();
    if (const auto stored = storage->folders(); stored && !stored->isEmpty())
        local->restoreFolders(*stored);
    connect(local, &LocalLibrary::foldersChanged, storage, [storage, local] { storage->saveFolders(local->folders()); });

    connect(storage, &LibraryDatabase::addonsImported, addons, [this, storage, addons] {
        addons->restore(*storage->addons());
        retireCinemeta(true);
        matchDefaultAddonsUntilChosen();
    });
    connect(storage, &LibraryDatabase::foldersImported, local, [storage, local] { local->restoreFolders(*storage->folders()); });
}

// Before the database, settings were in QSettings and the add-ons and
// folders in two JSON files. Copied over once; the old ones stay as they were.
void PlayerApplication::importOldSettings()
{
    LibraryDatabase& storage = *m_storage;
    const QString done = QString::fromLatin1(kImportedOldSettings);
    if (!storage.isOpen() || storage.setting(done).toBool())
        return;
    QSettings old;
    int copied = 0;
    const auto copy = [&](const QString& key, QMetaType::Type type) {
        if (old.contains(key) && !storage.setting(key).isValid()) {
            QVariant v = old.value(key);
            v.convert(QMetaType(type));
            storage.setSetting(key, v);
            ++copied;
        }
    };
    copy(kHwdec, QMetaType::Bool);
    copy(u"torrents/inMemory"_s, QMetaType::Bool);
    copy(u"torrents/memoryCapMB"_s, QMetaType::Int);
    copy(u"torrents/diskCacheGB"_s, QMetaType::Int);
    copy(u"torrents/cacheFolder"_s, QMetaType::QString);

    const auto readJson = [&](const QString& name) {
        QFile file(QDir(m_dataDir).filePath(name));
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.read(16 * 1024 * 1024)).object()
                                              : QJsonObject();
    };
    if (!storage.addons()) {
        const QJsonObject json = readJson(u"addons.json"_s);
        if (json.contains("addons"_L1)) {
            storage.saveAddons(json.value("addons").toArray());
            ++copied;
        }
    }
    if (!storage.folders()) {
        const QJsonObject json = readJson(u"local-folders.json"_s);
        if (json.contains("folders"_L1)) {
            QStringList folders;
            for (const QJsonValue& v : json.value("folders").toArray())
                folders << v.toString();
            storage.saveFolders(folders);
            ++copied;
        }
    }
    storage.setSetting(done, true);
    if (copied > 0)
        qCInfo(lcApp) << "Copied" << copied << "old settings and lists into the database";
}

} // namespace cj
