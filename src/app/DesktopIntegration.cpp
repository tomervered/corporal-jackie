#include "DesktopIntegration.h"

#include "LibraryDatabase.h"
#include "Logging.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#ifdef Q_OS_WIN
#  include <windows.h>
#  include <shlobj.h>
#endif

namespace cj {

namespace {

const QString kStartMenuSetting = QStringLiteral("windows/startMenuShortcut");
const QString kOpenLinksSetting = QStringLiteral("windows/openLinks");
// What a scheme's own key started before we took it, to put back when the
// person turns the setting off.
const QString kPreviousCommand = QStringLiteral("windows/previousCommand/");
const QStringList kSchemes = {QStringLiteral("magnet"), QStringLiteral("stremio")};
const QString kAppKey = QStringLiteral("CorporalJackie");

#ifdef Q_OS_WIN
// Explorer and the browsers read link handlers once; this tells them to read again.
void tellWindowsAssociationsChanged()
{
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

QString openCommandIn(QSettings& key)
{
    return key.value(QStringLiteral("shell/open/command/Default")).toString();
}
#endif

} // namespace

DesktopIntegration::Places DesktopIntegration::places()
{
    Places p;
    p.startMenuFolder = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    p.registryRoot = QStringLiteral("HKEY_CURRENT_USER\\Software");
    p.userChoiceRoot = QStringLiteral(
        "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations");
    // The shipped folder has the small launcher at the top and this program
    // in app\ (src/launcher). A build run from its own folder starts itself.
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString launcher = QDir(appDir.filePath(QStringLiteral(".."))).filePath(QStringLiteral("CorporalJackie.exe"));
    p.target = appDir.dirName().compare(QLatin1String("app"), Qt::CaseInsensitive) == 0 && QFileInfo::exists(launcher)
        ? QDir::cleanPath(launcher)
        : QCoreApplication::applicationFilePath();
    p.target = QDir::toNativeSeparators(p.target);
    return p;
}

DesktopIntegration::DesktopIntegration(LibraryDatabase& storage, Places places, QObject* parent)
    : QObject(parent)
    , m_storage(storage)
    , m_places(std::move(places))
    , m_startMenu(storage.setting(kStartMenuSetting, true).toBool())
    , m_openLinks(storage.setting(kOpenLinksSetting, false).toBool())
{
}

bool DesktopIntegration::available() const
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

void DesktopIntegration::setStartMenuShortcut(bool on)
{
    if (on == m_startMenu)
        return;
    m_startMenu = on;
    m_storage.setSetting(kStartMenuSetting, on);
    if (on)
        writeShortcut();
    else
        removeShortcut();
    emit changed();
}

void DesktopIntegration::setOpenLinks(bool on)
{
    if (on == m_openLinks)
        return;
    m_openLinks = on;
    m_storage.setSetting(kOpenLinksSetting, on);
    if (on)
        registerLinks();
    else
        unregisterLinks();
    emit changed();
}

void DesktopIntegration::applyAtStart()
{
    if (!available())
        return;
    if (m_startMenu)
        writeShortcut();
    // Only when on: an install that never turned it on writes nothing.
    if (m_openLinks)
        registerLinks();
}

QString DesktopIntegration::shortcutPath() const
{
    return QDir(m_places.startMenuFolder).filePath(QString::fromLatin1(kShortcutName));
}

QString DesktopIntegration::command() const
{
    return QStringLiteral("\"%1\" \"%2\"").arg(m_places.target, QStringLiteral("%1"));
}

// A command this app wrote: this copy's, or another copy's (moved or older).
bool DesktopIntegration::isOurs(const QString& openCommand) const
{
    return openCommand == command() || openCommand.contains(QLatin1String("CorporalJackie.exe"), Qt::CaseInsensitive);
}

void DesktopIntegration::writeShortcut() const
{
    if (!available())
        return;
    const QString path = shortcutPath();
    const QFileInfo existing(path);
    // Already pointing here: leave it (and its place in the Start menu) alone.
    if (existing.exists()
        && QDir::toNativeSeparators(existing.symLinkTarget()).compare(m_places.target, Qt::CaseInsensitive) == 0)
        return;
    QDir().mkpath(m_places.startMenuFolder);
    QFile::remove(path);
    // On Windows, QFile::link makes a .lnk shortcut. It shows the target's icon.
    if (QFile::link(m_places.target, path))
        qCInfo(lcApp).noquote() << "Start menu shortcut points at" << m_places.target;
    else
        qCWarning(lcApp).noquote() << "Could not make the Start menu shortcut" << path;
}

void DesktopIntegration::removeShortcut() const
{
    if (available() && QFile::exists(shortcutPath()))
        QFile::remove(shortcutPath());
}

bool DesktopIntegration::linksRegistered() const
{
#ifdef Q_OS_WIN
    QSettings progId(m_places.registryRoot + QStringLiteral("\\Classes\\") + QString::fromLatin1(kProgId),
                     QSettings::NativeFormat);
    return openCommandIn(progId) == command();
#else
    return false;
#endif
}

bool DesktopIntegration::linksNeedWindowsChoice() const
{
#ifdef Q_OS_WIN
    if (!m_openLinks)
        return false;
    for (const QString& scheme : kSchemes) {
        // Empty: no choice made, the scheme's own key (ours) is used. The
        // scheme's own name as the choice also reads that key.
        QSettings choice(m_places.userChoiceRoot + QLatin1Char('\\') + scheme + QStringLiteral("\\UserChoice"),
                         QSettings::NativeFormat);
        const QString progId = choice.value(QStringLiteral("ProgId")).toString();
        if (!progId.isEmpty() && progId != QLatin1String(kProgId) && progId.compare(scheme, Qt::CaseInsensitive) != 0)
            return true;
    }
#endif
    return false;
}

void DesktopIntegration::registerLinks()
{
#ifdef Q_OS_WIN
    const QString classes = m_places.registryRoot + QStringLiteral("\\Classes\\");
    const QString icon = QStringLiteral("\"%1\",0").arg(m_places.target);
    {
        // Our own handler, which Windows Settings > Default apps can offer.
        QSettings progId(classes + QString::fromLatin1(kProgId), QSettings::NativeFormat);
        progId.setValue(QStringLiteral("Default"), QStringLiteral("Corporal Jackie link"));
        progId.setValue(QStringLiteral("URL Protocol"), QString());
        progId.setValue(QStringLiteral("DefaultIcon/Default"), icon);
        progId.setValue(QStringLiteral("shell/open/command/Default"), command());
    }
    {
        QSettings caps(m_places.registryRoot + QLatin1Char('\\') + kAppKey + QStringLiteral("\\Capabilities"),
                       QSettings::NativeFormat);
        caps.setValue(QStringLiteral("ApplicationName"), QStringLiteral("Corporal Jackie"));
        caps.setValue(QStringLiteral("ApplicationDescription"),
                      QStringLiteral("Opens magnet links and Stremio add-on links."));
        for (const QString& scheme : kSchemes)
            caps.setValue(QStringLiteral("URLAssociations/") + scheme, QString::fromLatin1(kProgId));
        QSettings registered(m_places.registryRoot + QStringLiteral("\\RegisteredApplications"), QSettings::NativeFormat);
        registered.setValue(QStringLiteral("Corporal Jackie"),
                            QStringLiteral("Software\\") + kAppKey + QStringLiteral("\\Capabilities"));
    }
    // The schemes' own keys: what Windows uses when no default app was
    // picked for them. Another program's command is kept to put back.
    for (const QString& scheme : kSchemes) {
        QSettings key(classes + scheme, QSettings::NativeFormat);
        const QString before = openCommandIn(key);
        if (!before.isEmpty() && !isOurs(before))
            m_storage.setSetting(kPreviousCommand + scheme, before);
        key.setValue(QStringLiteral("Default"), QStringLiteral("URL:%1 link").arg(scheme));
        key.setValue(QStringLiteral("URL Protocol"), QString());
        key.setValue(QStringLiteral("DefaultIcon/Default"), icon);
        key.setValue(QStringLiteral("shell/open/command/Default"), command());
    }
    tellWindowsAssociationsChanged();
    qCInfo(lcApp).noquote() << "magnet: and stremio:// links open" << m_places.target;
#endif
}

void DesktopIntegration::unregisterLinks()
{
#ifdef Q_OS_WIN
    const QString classes = m_places.registryRoot + QStringLiteral("\\Classes\\");
    for (const QString& scheme : kSchemes) {
        QSettings key(classes + scheme, QSettings::NativeFormat);
        // Someone else took it since: leave theirs alone.
        if (!isOurs(openCommandIn(key)))
            continue;
        const QString before = m_storage.setting(kPreviousCommand + scheme).toString();
        if (before.isEmpty()) {
            key.remove(QString());  // the whole key: it was ours
        } else {
            key.setValue(QStringLiteral("shell/open/command/Default"), before);
            key.remove(QStringLiteral("DefaultIcon"));
        }
    }
    QSettings(classes + QString::fromLatin1(kProgId), QSettings::NativeFormat).remove(QString());
    QSettings(m_places.registryRoot + QLatin1Char('\\') + kAppKey, QSettings::NativeFormat).remove(QString());
    QSettings(m_places.registryRoot + QStringLiteral("\\RegisteredApplications"), QSettings::NativeFormat)
        .remove(QStringLiteral("Corporal Jackie"));
    tellWindowsAssociationsChanged();
    qCInfo(lcApp) << "magnet: and stremio:// links no longer open this app";
#endif
}

void DesktopIntegration::openWindowsDefaultApps() const
{
#ifdef Q_OS_WIN
    // Windows 11 opens straight at the app's page; Windows 10 shows the list.
    QDesktopServices::openUrl(QUrl(QStringLiteral("ms-settings:defaultapps?registeredAppUser=Corporal%20Jackie")));
#endif
}

} // namespace cj
