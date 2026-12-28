#include "Preferences.h"

#include "PickedFile.h"

#include "LibraryDatabase.h"
#include "SubtitleLanguages.h"
#include "WriteFile.h"

namespace cj {

// A preference that is one of a few words; the first is the default.
struct Choice
{
    QString key;
    QStringList words;
};

namespace {

// The known codes among `codes`, in the list's order, each once.
QStringList knownLanguages(const QStringList& codes)
{
    QStringList out;
    for (const subtitleLanguages::Language& l : subtitleLanguages::all())
        if (codes.contains(l.code))
            out << l.code;
    return out;
}

QString compactJson(const QJsonDocument& json) { return QString::fromUtf8(json.toJson(QJsonDocument::Compact)); }

const QString kInMemory = u"torrents/inMemory"_s;
// Bumped when a storage default changes, so installs that saved the old one
// move to the new one once. 2: disk instead of RAM only (2026-11-14).
const QString kStorageDefaults = u"torrents/defaultsVersion"_s;
constexpr int kStorageDefaultsVersion = 2;
const QString kMemoryCap = u"torrents/memoryCapMB"_s;
const QString kDiskCap = u"torrents/diskCacheGB"_s;
const QString kFolder = u"torrents/cacheFolder"_s;
const QString kPrivacyChosen = u"privacy/chosen"_s;
// The default add-ons, WikiMaze and Public Domain Movies; "privacy/cinemeta"
// was Stremio's server.
const QString kCatalogAddon = u"privacy/catalogAddon"_s;
const QString kDht = u"privacy/dht"_s;
const QString kTrackers = u"privacy/publicTrackers"_s;
const QString kPortMapping = u"privacy/portMapping"_s;
const QString kTorrents = u"privacy/torrents"_s;
const QString kUploads = u"privacy/uploads"_s;
// Bumped when the first-run screen gains a question, so it asks once more.
// 2: playing torrents and uploading (2026-11-15).
const QString kPrivacyVersion = u"privacy/version"_s;
constexpr int kPrivacyScreenVersion = 2;
const Choice kColorMode = {u"ui/colorMode"_s,
                           {u"dark"_s, u"oled"_s, u"bright"_s, u"custom"_s}};
const QString kUpscalerBadge = u"ui/showUpscalerBadge"_s;
const QString kScreenshots = u"ui/screenshots"_s;
const QString kRemoteBack = u"input/remoteBack"_s;
const QString kUpToSeekBar = u"input/upToSeekBar"_s;
const QString kTvAnimations = u"tv/animations"_s;
const QString kTvPosterEffects = u"tv/posterEffects"_s;
const QString kTvUpscaling = u"tv/upscaling"_s;
const Choice kPlayerHalo = {u"ui/playerHalo"_s,
                            {u"full"_s, u"half"_s, u"little"_s, u"off"_s}};
const Choice kInterfaceSize = {u"ui/interfaceSize"_s,
                               {u"auto"_s, u"tv"_s, u"90"_s,
                                u"100"_s, u"115"_s, u"130"_s,
                                u"150"_s, u"175"_s, u"200"_s,
                                u"250"_s}};
const QString kSavedPalettes = u"ui/savedPalettes"_s;   // JSON text
const QString kFindStreams = u"streams/findAutomatically"_s;
const QString kVibration = u"interface/vibration"_s;
const QString kNativeVideo = u"video/nativeWindow"_s;
const QString kSubtitleLanguagesFirst = u"subtitles/languagesFirst"_s;
const QString kSideBarCollapsed = u"ui/sideBarCollapsed"_s;
const Choice kLibrarySort = {u"ui/librarySort"_s,
                             {u"added"_s, u"name"_s, u"watched"_s}};
const Choice kLibraryType = {u"ui/libraryType"_s, {QString(), u"movie"_s, u"series"_s}};
const QString kSubtitleLanguages = u"subtitles/languages"_s;
constexpr int kMaxPalettes = 50;
constexpr int kMaxPaletteName = 40;
const QString kColorEdits = u"ui/colorEdits"_s;   // JSON text

// A colour file: {"corporalJackieColors": 1, "accent": "#rrggbb", ...}.
const QLatin1String kColorFileMark("corporalJackieColors");
constexpr qint64 kColorFileMaxBytes = 16 * 1024;

// Only #rrggbb values for the four colours of a known mode are kept.
QVariantMap cleanEdits(const QVariantMap& edits)
{
    static const QRegularExpression hex(u"^#[0-9a-fA-F]{6}$"_s);
    QVariantMap out;
    for (auto mode = edits.begin(); mode != edits.end(); ++mode) {
        if (!kColorMode.words.contains(mode.key()))
            continue;
        QVariantMap colors;
        const QVariantMap given = mode.value().toMap();
        for (const char* key : {"accent", "canvas", "panel", "text"}) {
            const QString value = given.value(QLatin1String(key)).toString();
            if (hex.match(value).hasMatch())
                colors.insert(QLatin1String(key), value.toLower());
        }
        if (!colors.isEmpty())
            out.insert(mode.key(), colors);
    }
    return out;
}
// Four valid colours, or an empty map.
QVariantMap cleanColors(const QVariantMap& colors)
{
    const QVariantMap clean = cleanEdits({{u"custom"_s, colors}}).value(u"custom"_s).toMap();
    return clean.size() == 4 ? clean : QVariantMap();
}
QString cleanName(const QString& name)
{
    QString out = name.simplified();
    out.remove(QRegularExpression(u"[\\x00-\\x1f]"_s));
    return out.left(kMaxPaletteName);
}

} // namespace

Preferences::Preferences(LibraryDatabase& storage, const QString& defaultCacheFolder, QObject* parent)
    : QObject(parent)
    , m_storage(storage)
    , m_defaultFolder(defaultCacheFolder)
{
    const auto value = [&](const QString& key, const QVariant& fallback) { return storage.setting(key, fallback); };
    const auto chosen = [&](const Choice& choice) {
        const QString word = value(choice.key, {}).toString();
        return choice.words.contains(word) ? word : choice.words.first();
    };
    const auto agreed = [&](const QString& key) { return m_privacyChosen && value(key, false).toBool(); };
    m_inMemory = value(kInMemory, false).toBool();
    if (value(kStorageDefaults, 1).toInt() < kStorageDefaultsVersion) {
        // RAM only was the default and held up to its whole cap (1 GB) on top
        // of mpv's own buffer; disk mode keeps the app's memory flat.
        m_inMemory = false;
        storage.setSetting(kInMemory, false);
        storage.setSetting(kStorageDefaults, kStorageDefaultsVersion);
    }
    m_memoryCapMB = qBound(256, value(kMemoryCap, 1024).toInt(), 16384);
    m_diskCacheGB = qBound(1, value(kDiskCap, 10).toInt(), 1000);
    m_cacheFolder = value(kFolder, QString()).toString();
    if (!m_cacheFolder.isEmpty() && !QDir().mkpath(m_cacheFolder)) {
        qCWarning(lcApp).noquote() << "Torrent cache folder" << m_cacheFolder << "is not usable; using the default";
        m_cacheFolder.clear();
    }
    // The default add-ons come installed: their switch starts on until the
    // person answers. The other switches start off.
    m_earlier = {{u"catalogAddon"_s, value(kCatalogAddon, true).toBool()},
                 {u"dht"_s, value(kDht, false).toBool()},
                 {u"trackers"_s, value(kTrackers, false).toBool()},
                 {u"portMapping"_s, value(kPortMapping, false).toBool()}};
    m_privacyChosen = value(kPrivacyChosen, false).toBool()
        && value(kPrivacyVersion, 1).toInt() >= kPrivacyScreenVersion;
    // Off unless the person said yes: a missing answer is a no.
    m_catalogAddon = agreed(kCatalogAddon);
    m_dht = agreed(kDht);
    m_publicTrackers = agreed(kTrackers);
    m_portMapping = agreed(kPortMapping);
    m_torrents = agreed(kTorrents);
    m_uploads = agreed(kUploads);
    m_colorMode = chosen(kColorMode);
    m_upscalerBadge = value(kUpscalerBadge, true).toBool();
    m_screenshots = value(kScreenshots, true).toBool();
    m_remoteBack = value(kRemoteBack, true).toBool();
    m_upToSeekBar = value(kUpToSeekBar, true).toBool();
    m_tvAnimations = value(kTvAnimations, false).toBool();
    m_tvPosterEffects = value(kTvPosterEffects, false).toBool();
    m_tvUpscaling = value(kTvUpscaling, false).toBool();
    m_findStreams = value(kFindStreams, false).toBool();
    m_vibration = value(kVibration, true).toBool();
    m_nativeVideo = m_nativeVideoAtStart = value(kNativeVideo, true).toBool();
    m_subtitleLanguagesFirst = value(kSubtitleLanguagesFirst, true).toBool();
    m_sideBarCollapsed = value(kSideBarCollapsed, false).toBool();
    m_librarySort = chosen(kLibrarySort);
    m_libraryType = chosen(kLibraryType);
    m_playerHalo = chosen(kPlayerHalo);
    m_interfaceSize = chosen(kInterfaceSize);
    {
        // Never set: WikiMaze's languages. Set to none: none.
        const QVariant stored = value(kSubtitleLanguages, QVariant());
        m_subtitleLanguages = knownLanguages(stored.isNull() ? subtitleLanguages::defaults()
                                                             : stored.toString().split(QLatin1Char(','), Qt::SkipEmptyParts));
    }
    for (const QJsonValue& v : QJsonDocument::fromJson(value(kSavedPalettes, QString()).toString().toUtf8()).array()) {
        const QVariantMap given = v.toObject().toVariantMap();
        QVariantMap colors = cleanColors(given);
        const QString name = cleanName(given.value(u"name"_s).toString());
        if (colors.isEmpty() || name.isEmpty() || m_savedPalettes.size() >= kMaxPalettes)
            continue;
        colors.insert(u"name"_s, name);
        m_savedPalettes.append(colors);
    }
    m_colorEdits = cleanEdits(QJsonDocument::fromJson(value(kColorEdits, QString()).toString().toUtf8()).object().toVariantMap());
    m_started = {m_inMemory, m_memoryCapMB, m_diskCacheGB, effectiveFolder()};
}

// Sets one preference, saves it and tells the screens, if it is new.
template <typename T>
void Preferences::change(T& field, const T& value, const QString& key, void (Preferences::*changed)())
{
    if (!assign(field, value))
        return;
    m_storage.setSetting(key, value);
    emit (this->*changed)();
}

void Preferences::change(QString& field, const QString& word, const Choice& choice, void (Preferences::*changed)())
{
    if (choice.words.contains(word))
        change(field, word, choice.key, changed);
}

QString Preferences::effectiveFolder() const { return m_cacheFolder.isEmpty() ? m_defaultFolder : m_cacheFolder; }

QString Preferences::cacheFolder() const { return QDir::toNativeSeparators(effectiveFolder()); }

bool Preferences::restartNeeded() const
{
    return m_inMemory != m_started.inMemory || m_memoryCapMB != m_started.memoryCapMB
        || m_diskCacheGB != m_started.diskCacheGB || effectiveFolder() != m_started.folder;
}

void Preferences::setTorrentsInMemory(bool on) { if (assign(m_inMemory, on)) save(); }
void Preferences::setMemoryCapMB(int mb) { if (assign(m_memoryCapMB, qBound(256, mb, 16384))) save(); }
void Preferences::setDiskCacheGB(int gb) { if (assign(m_diskCacheGB, qBound(1, gb, 1000))) save(); }
void Preferences::setUseCatalogAddon(bool on) { if (assign(m_catalogAddon, on)) savePrivacy(!on); }
void Preferences::setUseDht(bool on) { if (assign(m_dht, on)) savePrivacy(m_catalogAddon); }
void Preferences::setUsePublicTrackers(bool on) { if (assign(m_publicTrackers, on)) savePrivacy(m_catalogAddon); }
void Preferences::setUsePortMapping(bool on) { if (assign(m_portMapping, on)) savePrivacy(m_catalogAddon); }
void Preferences::setUseTorrents(bool on) { if (assign(m_torrents, on)) savePrivacy(m_catalogAddon); }
void Preferences::setAllowUploads(bool on) { if (assign(m_uploads, on)) savePrivacy(m_catalogAddon); }

void Preferences::choosePrivacy(bool catalogAddon, bool dht, bool publicTrackers, bool portMapping, bool torrents,
                                bool uploads)
{
    // Before the first answer the built-in add-ons follow the screen's
    // starting switch (PlayerApplication installs them), so that is what changes.
    const bool catalogBefore = m_privacyChosen ? m_catalogAddon : m_earlier.value(u"catalogAddon"_s).toBool();
    m_catalogAddon = catalogAddon;
    m_dht = dht;
    m_publicTrackers = publicTrackers;
    m_portMapping = portMapping;
    m_torrents = torrents;
    m_uploads = uploads;
    m_privacyChosen = true;
    savePrivacy(catalogBefore);
}

// Saves the four answers and tells the app, which acts on them.
void Preferences::savePrivacy(bool catalogBefore)
{
    // Choosing from Settings is choosing: the first-run screen is not needed after.
    m_privacyChosen = true;
    m_storage.setSetting(kPrivacyChosen, true);
    m_storage.setSetting(kPrivacyVersion, kPrivacyScreenVersion);
    m_storage.setSetting(kTorrents, m_torrents);
    m_storage.setSetting(kUploads, m_uploads);
    m_storage.setSetting(kCatalogAddon, m_catalogAddon);
    m_storage.setSetting(kDht, m_dht);
    m_storage.setSetting(kTrackers, m_publicTrackers);
    m_storage.setSetting(kPortMapping, m_portMapping);
    qCInfo(lcApp).noquote() << "Network choices: catalog add-on" << m_catalogAddon << "DHT and LAN discovery" << m_dht
                            << "open trackers" << m_publicTrackers << "port mapping" << m_portMapping
                            << "torrents" << m_torrents << "uploads" << m_uploads;
    emit privacyChanged();
    if (catalogBefore != m_catalogAddon)
        emit catalogAddonChoiceChanged(m_catalogAddon);
}

void Preferences::setCacheFolder(const QUrl& folder)
{
    const QString path = folder.isLocalFile() ? folder.toLocalFile() : folder.toString();
    if (path.isEmpty())
        return;
    // A folder of our own inside the chosen one, so clearing the cache never
    // touches the user's other files.
    const QString ours = QDir(path).filePath(u"Corporal Jackie torrents"_s);
    if (!QDir().mkpath(ours)) {
        qCWarning(lcApp).noquote() << "Cannot use" << ours << "for the torrent cache";
        return;
    }
    m_cacheFolder = QDir::cleanPath(ours);
    save();
}

void Preferences::resetCacheFolder()
{
    if (m_cacheFolder.isEmpty())
        return;
    m_cacheFolder.clear();
    save();
}

void Preferences::save()
{
    m_storage.setSetting(kInMemory, m_inMemory);
    m_storage.setSetting(kMemoryCap, m_memoryCapMB);
    m_storage.setSetting(kDiskCap, m_diskCacheGB);
    m_storage.setSetting(kFolder, m_cacheFolder);
    qCInfo(lcApp).noquote() << "Torrent storage:" << (m_inMemory ? "RAM only" : "disk") << m_memoryCapMB << "MB RAM,"
                            << m_diskCacheGB << "GB disk, folder" << effectiveFolder()
                            << (restartNeeded() ? "(applies after a restart)" : "");
    emit changed();
}

void Preferences::setColorMode(const QString& mode)
{
    setTheme(mode, m_colorEdits);
}

void Preferences::setScreenshots(bool on) { change(m_screenshots, on, kScreenshots, &Preferences::screenshotsChanged); }
void Preferences::setRemoteBack(bool on) { change(m_remoteBack, on, kRemoteBack, &Preferences::remoteChanged); }
void Preferences::setUpToSeekBar(bool on) { change(m_upToSeekBar, on, kUpToSeekBar, &Preferences::remoteChanged); }
void Preferences::setTvAnimations(bool on) { change(m_tvAnimations, on, kTvAnimations, &Preferences::tvEffectsChanged); }
void Preferences::setTvPosterEffects(bool on) { change(m_tvPosterEffects, on, kTvPosterEffects, &Preferences::tvEffectsChanged); }
void Preferences::setTvUpscaling(bool on) { change(m_tvUpscaling, on, kTvUpscaling, &Preferences::tvEffectsChanged); }
void Preferences::setSubtitleLanguagesFirst(bool on) { change(m_subtitleLanguagesFirst, on, kSubtitleLanguagesFirst, &Preferences::subtitleLanguagesFirstChanged); }
void Preferences::setSideBarCollapsed(bool on) { change(m_sideBarCollapsed, on, kSideBarCollapsed, &Preferences::sideBarCollapsedChanged); }
void Preferences::setLibrarySort(const QString& sort) { change(m_librarySort, sort, kLibrarySort, &Preferences::libraryViewChanged); }
void Preferences::setLibraryType(const QString& type) { change(m_libraryType, type, kLibraryType, &Preferences::libraryViewChanged); }
void Preferences::setFindStreamsAutomatically(bool on) { change(m_findStreams, on, kFindStreams, &Preferences::findStreamsAutomaticallyChanged); }
void Preferences::setVibration(bool on) { change(m_vibration, on, kVibration, &Preferences::vibrationChanged); }
void Preferences::setNativeVideo(bool on) { change(m_nativeVideo, on, kNativeVideo, &Preferences::nativeVideoChanged); }

void Preferences::setSubtitleLanguages(const QStringList& codes)
{
    const QStringList known = knownLanguages(codes);
    if (!assign(m_subtitleLanguages, known))
        return;
    m_storage.setSetting(kSubtitleLanguages, known.join(QLatin1Char(',')));
    emit subtitleLanguagesChanged();
}

void Preferences::setSubtitleLanguage(const QString& code, bool ticked)
{
    QStringList codes = m_subtitleLanguages;
    codes.removeAll(code);
    if (ticked)
        codes << code;
    setSubtitleLanguages(codes);
}

QVariantList Preferences::subtitleLanguageChoices() const
{
    QVariantList out;
    for (const subtitleLanguages::Language& l : subtitleLanguages::all())
        out << QVariantMap{{u"code"_s, l.code}, {u"name"_s, l.name}};
    return out;
}

void Preferences::setShowUpscalerBadge(bool on) { change(m_upscalerBadge, on, kUpscalerBadge, &Preferences::upscalerBadgeChanged); }

void Preferences::setColorEdits(const QVariantMap& edits)
{
    setTheme(m_colorMode, edits);
}

void Preferences::setTheme(const QString& mode, const QVariantMap& edits)
{
    if (!kColorMode.words.contains(mode))
        return;
    const QVariantMap clean = cleanEdits(edits);
    if (mode == m_colorMode && clean == m_colorEdits)
        return;
    if (assign(m_colorEdits, clean))
        m_storage.setSetting(kColorEdits, compactJson(QJsonDocument(QJsonObject::fromVariantMap(clean))));
    if (assign(m_colorMode, mode))
        m_storage.setSetting(kColorMode.key, mode);
    emit themeChanged();
}

void Preferences::setPlayerHalo(const QString& level) { change(m_playerHalo, level, kPlayerHalo, &Preferences::playerHaloChanged); }
void Preferences::setInterfaceSize(const QString& size) { change(m_interfaceSize, size, kInterfaceSize, &Preferences::interfaceSizeChanged); }

void Preferences::storePalettes()
{
    m_storage.setSetting(kSavedPalettes, compactJson(QJsonDocument(QJsonArray::fromVariantList(m_savedPalettes))));
    emit savedPalettesChanged();
}

QString Preferences::savePalette(const QString& name, const QVariantMap& colors)
{
    const QString clean = cleanName(name);
    if (clean.isEmpty())
        return u"Give the palette a name."_s;
    QVariantMap palette = cleanColors(colors);
    if (palette.isEmpty())
        return u"These colors could not be saved."_s;
    palette.insert(u"name"_s, clean);
    for (int i = 0; i < m_savedPalettes.size(); ++i) {
        if (m_savedPalettes[i].toMap().value(u"name"_s).toString().compare(clean, Qt::CaseInsensitive) == 0) {
            m_savedPalettes[i] = palette;
            storePalettes();
            return {};
        }
    }
    if (m_savedPalettes.size() >= kMaxPalettes)
        return u"There are already %1 saved palettes. Remove one first."_s.arg(kMaxPalettes);
    m_savedPalettes.append(palette);
    storePalettes();
    return {};
}

void Preferences::removePalette(const QString& name)
{
    for (int i = 0; i < m_savedPalettes.size(); ++i) {
        if (m_savedPalettes[i].toMap().value(u"name"_s).toString() == name) {
            m_savedPalettes.removeAt(i);
            storePalettes();
            return;
        }
    }
}

QString Preferences::exportColors(const QUrl& file, const QString& name, const QVariantMap& colors) const
{
    const QVariantMap clean = cleanColors(colors);
    if (clean.isEmpty())
        return u"These colors could not be saved."_s;
    if (!isPickedFile(file))
        return u"Pick a file on this computer."_s;
    QJsonObject out = QJsonObject::fromVariantMap(clean);
    out.insert(kColorFileMark, 1);
    const QString cleanedName = cleanName(name);
    if (!cleanedName.isEmpty())
        out.insert(u"name"_s, cleanedName);
    if (!writeFile(pickedPath(file), QJsonDocument(out).toJson()).isEmpty())
        return u"Could not write "_s + file.fileName() + u"."_s;
    return {};
}

QString Preferences::importColors(const QUrl& file)
{
    if (!isPickedFile(file))
        return u"Pick a file on this computer."_s;
    QFile f(pickedPath(file));
    if (!f.open(QIODevice::ReadOnly))
        return u"Could not open "_s + file.fileName() + u"."_s;
    if (f.size() > kColorFileMaxBytes)
        return u"That is not a colors file."_s;
    const QJsonObject in = QJsonDocument::fromJson(f.read(kColorFileMaxBytes)).object();
    if (!in.contains(kColorFileMark))
        return u"That is not a colors file."_s;
    const QVariantMap clean = cleanColors(in.toVariantMap());
    if (clean.isEmpty())
        return u"That colors file is missing some colors."_s;
    QString name = cleanName(in.value(u"name"_s).toString());
    if (name.isEmpty())
        name = cleanName(QFileInfo(pickedPath(file)).completeBaseName());
    if (!name.isEmpty())
        savePalette(name, clean);   // a full list just skips this
    QVariantMap edits = m_colorEdits;
    edits.insert(u"custom"_s, clean);
    setTheme(u"custom"_s, edits);
    return {};
}

} // namespace cj
