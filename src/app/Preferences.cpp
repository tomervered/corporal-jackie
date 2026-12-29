#include "Preferences.h"

#include "PickedFile.h"

#include "LibraryDatabase.h"
#include "SubtitleLanguages.h"
#include "WriteFile.h"
#include "Words.h"

namespace cj {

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
const QString kColorMode = u"ui/colorMode"_s;
const QStringList kColorModes = {u"dark"_s, u"oled"_s, u"bright"_s, u"custom"_s};
const QString kSavedPalettes = u"ui/savedPalettes"_s;   // JSON text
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
        if (!kColorModes.contains(mode.key()))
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

QVariant Preferences::stored(const QString& key, const QVariant& fallback) const { return m_storage.setting(key, fallback); }
void Preferences::store(const QString& key, const QVariant& value) { m_storage.setSetting(key, value); }

// The saved word, or the first of `words`.
QString Preferences::storedWord(const QString& key, const QStringList& words) const
{
    const QString word = stored(key, {}).toString();
    return words.contains(word) ? word : words.first();
}

Preferences::Preferences(LibraryDatabase& storage, const QString& defaultCacheFolder, QObject* parent)
    : QObject(parent)
    , m_storage(storage)
    , m_defaultFolder(defaultCacheFolder)
{
    const auto agreed = [&](const QString& key) { return m_privacyChosen && stored(key, false).toBool(); };
    m_torrentsInMemory = stored(kInMemory, false).toBool();
    if (stored(kStorageDefaults, 1).toInt() < kStorageDefaultsVersion) {
        // RAM only was the default and held up to its whole cap (1 GB) on top
        // of mpv's own buffer; disk mode keeps the app's memory flat.
        m_torrentsInMemory = false;
        store(kInMemory, false);
        store(kStorageDefaults, kStorageDefaultsVersion);
    }
    m_memoryCapMB = qBound(256, stored(kMemoryCap, 1024).toInt(), 16384);
    m_diskCacheGB = qBound(1, stored(kDiskCap, 10).toInt(), 1000);
    m_cacheFolder = stored(kFolder, QString()).toString();
    if (!m_cacheFolder.isEmpty() && !QDir().mkpath(m_cacheFolder)) {
        qCWarning(lcApp).noquote() << "Torrent cache folder" << m_cacheFolder << "is not usable; using the default";
        m_cacheFolder.clear();
    }
    // The default add-ons come installed: their switch starts on until the
    // person answers. The other switches start off.
    m_earlierChoices = {{u"catalogAddon"_s, stored(kCatalogAddon, true).toBool()},
                        {u"dht"_s, stored(kDht, false).toBool()},
                        {u"trackers"_s, stored(kTrackers, false).toBool()},
                        {u"portMapping"_s, stored(kPortMapping, false).toBool()}};
    m_privacyChosen = stored(kPrivacyChosen, false).toBool()
        && stored(kPrivacyVersion, 1).toInt() >= kPrivacyScreenVersion;
    // Off unless the person said yes: a missing answer is a no.
    m_useCatalogAddon = agreed(kCatalogAddon);
    m_useDht = agreed(kDht);
    m_usePublicTrackers = agreed(kTrackers);
    m_usePortMapping = agreed(kPortMapping);
    m_useTorrents = agreed(kTorrents);
    m_allowUploads = agreed(kUploads);
    m_colorMode = storedWord(kColorMode, kColorModes);
    {
        // Never set: WikiMaze's languages. Set to none: none.
        const QVariant codes = stored(kSubtitleLanguages, QVariant());
        m_subtitleLanguages = knownLanguages(codes.isNull() ? subtitleLanguages::defaults()
                                                            : codes.toString().split(QLatin1Char(','), Qt::SkipEmptyParts));
    }
    for (const QJsonValue& v : QJsonDocument::fromJson(stored(kSavedPalettes, QString()).toString().toUtf8()).array()) {
        const QVariantMap given = v.toObject().toVariantMap();
        QVariantMap colors = cleanColors(given);
        const QString name = cleanName(given.value(u"name"_s).toString());
        if (colors.isEmpty() || name.isEmpty() || m_savedPalettes.size() >= kMaxPalettes)
            continue;
        colors.insert(u"name"_s, name);
        m_savedPalettes.append(colors);
    }
    m_colorEdits = cleanEdits(QJsonDocument::fromJson(stored(kColorEdits, QString()).toString().toUtf8()).object().toVariantMap());
    m_started = {m_torrentsInMemory, m_memoryCapMB, m_diskCacheGB, effectiveFolder()};
}

QString Preferences::effectiveFolder() const { return m_cacheFolder.isEmpty() ? m_defaultFolder : m_cacheFolder; }

QString Preferences::cacheFolder() const { return QDir::toNativeSeparators(effectiveFolder()); }

bool Preferences::restartNeeded() const
{
    return m_torrentsInMemory != m_started.inMemory || m_memoryCapMB != m_started.memoryCapMB
        || m_diskCacheGB != m_started.diskCacheGB || effectiveFolder() != m_started.folder;
}

void Preferences::setTorrentsInMemory(bool on) { if (assign(m_torrentsInMemory, on)) save(); }
void Preferences::setMemoryCapMB(int mb) { if (assign(m_memoryCapMB, qBound(256, mb, 16384))) save(); }
void Preferences::setDiskCacheGB(int gb) { if (assign(m_diskCacheGB, qBound(1, gb, 1000))) save(); }
void Preferences::setUseCatalogAddon(bool on) { if (assign(m_useCatalogAddon, on)) savePrivacy(!on); }
void Preferences::setUseDht(bool on) { if (assign(m_useDht, on)) savePrivacy(m_useCatalogAddon); }
void Preferences::setUsePublicTrackers(bool on) { if (assign(m_usePublicTrackers, on)) savePrivacy(m_useCatalogAddon); }
void Preferences::setUsePortMapping(bool on) { if (assign(m_usePortMapping, on)) savePrivacy(m_useCatalogAddon); }
void Preferences::setUseTorrents(bool on) { if (assign(m_useTorrents, on)) savePrivacy(m_useCatalogAddon); }
void Preferences::setAllowUploads(bool on) { if (assign(m_allowUploads, on)) savePrivacy(m_useCatalogAddon); }

void Preferences::choosePrivacy(bool catalogAddon, bool dht, bool publicTrackers, bool portMapping, bool torrents,
                                bool uploads)
{
    // Before the first answer the built-in add-ons follow the screen's
    // starting switch (PlayerApplication installs them), so that is what changes.
    const bool catalogBefore = m_privacyChosen ? m_useCatalogAddon : m_earlierChoices.value(u"catalogAddon"_s).toBool();
    m_useCatalogAddon = catalogAddon;
    m_useDht = dht;
    m_usePublicTrackers = publicTrackers;
    m_usePortMapping = portMapping;
    m_useTorrents = torrents;
    m_allowUploads = uploads;
    m_privacyChosen = true;
    savePrivacy(catalogBefore);
}

// Saves the four answers and tells the app, which acts on them.
void Preferences::savePrivacy(bool catalogBefore)
{
    // Choosing from Settings is choosing: the first-run screen is not needed after.
    m_privacyChosen = true;
    store(kPrivacyChosen, true);
    store(kPrivacyVersion, kPrivacyScreenVersion);
    store(kTorrents, m_useTorrents);
    store(kUploads, m_allowUploads);
    store(kCatalogAddon, m_useCatalogAddon);
    store(kDht, m_useDht);
    store(kTrackers, m_usePublicTrackers);
    store(kPortMapping, m_usePortMapping);
    qCInfo(lcApp).noquote() << "Network choices: catalog add-on" << m_useCatalogAddon << "DHT and LAN discovery" << m_useDht
                            << "open trackers" << m_usePublicTrackers << "port mapping" << m_usePortMapping
                            << "torrents" << m_useTorrents << "uploads" << m_allowUploads;
    emit privacyChanged();
    if (catalogBefore != m_useCatalogAddon)
        emit catalogAddonChoiceChanged(m_useCatalogAddon);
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
    store(kInMemory, m_torrentsInMemory);
    store(kMemoryCap, m_memoryCapMB);
    store(kDiskCap, m_diskCacheGB);
    store(kFolder, m_cacheFolder);
    qCInfo(lcApp).noquote() << "Torrent storage:" << (m_torrentsInMemory ? "RAM only" : "disk") << m_memoryCapMB << "MB RAM,"
                            << m_diskCacheGB << "GB disk, folder" << effectiveFolder()
                            << (restartNeeded() ? "(applies after a restart)" : "");
    emit changed();
}

void Preferences::setColorMode(const QString& mode) { setTheme(mode, m_colorEdits); }

void Preferences::setSubtitleLanguages(const QStringList& codes)
{
    const QStringList known = knownLanguages(codes);
    if (!assign(m_subtitleLanguages, known))
        return;
    store(kSubtitleLanguages, known.join(QLatin1Char(',')));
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
    // English first, then by name in the app's language.
    QList<subtitleLanguages::Language> list = subtitleLanguages::all();
    for (subtitleLanguages::Language& l : list)
        l.name = words(qUtf8Printable(l.name));
    std::sort(list.begin() + 1, list.end(), [](const auto& a, const auto& b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    QVariantList out;
    for (const subtitleLanguages::Language& l : std::as_const(list))
        out << QVariantMap{{u"code"_s, l.code}, {u"name"_s, l.name}};
    return out;
}

void Preferences::setColorEdits(const QVariantMap& edits) { setTheme(m_colorMode, edits); }

void Preferences::setTheme(const QString& mode, const QVariantMap& edits)
{
    if (!kColorModes.contains(mode))
        return;
    const QVariantMap clean = cleanEdits(edits);
    if (mode == m_colorMode && clean == m_colorEdits)
        return;
    if (assign(m_colorEdits, clean))
        store(kColorEdits, compactJson(QJsonDocument(QJsonObject::fromVariantMap(clean))));
    if (assign(m_colorMode, mode))
        store(kColorMode, mode);
    emit themeChanged();
}

void Preferences::storePalettes()
{
    store(kSavedPalettes, compactJson(QJsonDocument(QJsonArray::fromVariantList(m_savedPalettes))));
    emit savedPalettesChanged();
}

// The place of the saved palette of that name, or -1.
qsizetype Preferences::paletteNamed(const QString& name, Qt::CaseSensitivity cs) const
{
    const auto it = std::find_if(m_savedPalettes.begin(), m_savedPalettes.end(), [&](const QVariant& palette) {
        return palette.toMap().value(u"name"_s).toString().compare(name, cs) == 0;
    });
    return it == m_savedPalettes.end() ? -1 : it - m_savedPalettes.begin();
}

QString Preferences::savePalette(const QString& name, const QVariantMap& colors)
{
    const QString clean = cleanName(name);
    if (clean.isEmpty())
        return words("Give the palette a name.");
    QVariantMap palette = cleanColors(colors);
    if (palette.isEmpty())
        return words("These colors could not be saved.");
    palette.insert(u"name"_s, clean);
    if (const qsizetype at = paletteNamed(clean, Qt::CaseInsensitive); at >= 0) {
        m_savedPalettes[at] = palette;
        storePalettes();
        return {};
    }
    if (m_savedPalettes.size() >= kMaxPalettes)
        return words("There are already %1 saved palettes. Remove one first.").arg(kMaxPalettes);
    m_savedPalettes.append(palette);
    storePalettes();
    return {};
}

void Preferences::removePalette(const QString& name)
{
    if (const qsizetype at = paletteNamed(name, Qt::CaseSensitive); at >= 0) {
        m_savedPalettes.removeAt(at);
        storePalettes();
    }
}

QString Preferences::exportColors(const QUrl& file, const QString& name, const QVariantMap& colors) const
{
    const QVariantMap clean = cleanColors(colors);
    if (clean.isEmpty())
        return words("These colors could not be saved.");
    if (!isPickedFile(file))
        return words("Pick a file on this computer.");
    QJsonObject out = QJsonObject::fromVariantMap(clean);
    out.insert(kColorFileMark, 1);
    const QString cleanedName = cleanName(name);
    if (!cleanedName.isEmpty())
        out.insert(u"name"_s, cleanedName);
    if (!writeFile(pickedPath(file), QJsonDocument(out).toJson()).isEmpty())
        return words("Could not write %1.").arg(file.fileName());
    return {};
}

QString Preferences::importColors(const QUrl& file)
{
    if (!isPickedFile(file))
        return words("Pick a file on this computer.");
    QFile f(pickedPath(file));
    if (!f.open(QIODevice::ReadOnly))
        return words("Could not open %1.").arg(file.fileName());
    if (f.size() > kColorFileMaxBytes)
        return words("That is not a colors file.");
    const QJsonObject in = QJsonDocument::fromJson(f.read(kColorFileMaxBytes)).object();
    if (!in.contains(kColorFileMark))
        return words("That is not a colors file.");
    const QVariantMap clean = cleanColors(in.toVariantMap());
    if (clean.isEmpty())
        return words("That colors file is missing some colors.");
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
