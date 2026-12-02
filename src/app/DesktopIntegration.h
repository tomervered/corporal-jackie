#pragma once
// How Windows finds the app: a Start menu shortcut (so typing "corporal
// jackie" in Windows search finds it), and, if the person turns it on, the
// app as the handler of magnet: and stremio:// links from the browser.
//
// Everything is written under the current user (the Start menu folder in
// %APPDATA% and HKEY_CURRENT_USER), needs no administrator, and points at the
// launcher in the top folder, so a copy moved to another folder fixes its
// entries the next time it starts. Nothing here leaves the computer.
//
// Exposed to QML as `desktop`. On macOS and Linux it does nothing and
// `available` is false.

#include <QObject>
#include <QString>

namespace cj {

class LibraryDatabase;

class DesktopIntegration : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    // Settings > General: on by default.
    Q_PROPERTY(bool startMenuShortcut READ startMenuShortcut WRITE setStartMenuShortcut NOTIFY changed)
    // Settings > General: off by default (it takes these links from any
    // torrent app or Stremio the person has).
    Q_PROPERTY(bool openLinks READ openLinks WRITE setOpenLinks NOTIFY changed)
    // On, but Windows' own default-app choice still sends the links to
    // another program: the person has to pick this app in Windows Settings.
    Q_PROPERTY(bool linksNeedWindowsChoice READ linksNeedWindowsChoice NOTIFY changed)

public:
    // Where the entries go. The real places come from places(); tests use
    // their own registry key and folder.
    struct Places
    {
        QString startMenuFolder;  // the .lnk goes here
        QString registryRoot;     // "HKEY_CURRENT_USER\\Software": Classes, RegisteredApplications and ours under it
        QString userChoiceRoot;   // Windows' per-link default app choices
        QString target;           // the program the entries start
    };
    static Places places();

    static constexpr auto kProgId = "CorporalJackie.Link";
    static constexpr auto kShortcutName = "Corporal Jackie.lnk";

    DesktopIntegration(LibraryDatabase& storage, Places places, QObject* parent = nullptr);

    bool available() const;
    bool startMenuShortcut() const { return m_startMenu; }
    void setStartMenuShortcut(bool on);
    bool openLinks() const { return m_openLinks; }
    void setOpenLinks(bool on);
    bool linksNeedWindowsChoice() const;

    // At start: puts back what the settings say, pointing at this copy.
    void applyAtStart();

    // Opens Windows Settings > Default apps at this app.
    Q_INVOKABLE void openWindowsDefaultApps() const;

    // The .lnk's full path, and whether the link handler is registered
    // (both for tests).
    QString shortcutPath() const;
    bool linksRegistered() const;

signals:
    void changed();

private:
    void writeShortcut() const;
    void removeShortcut() const;
    void registerLinks();
    void unregisterLinks();
    QString command() const;
    bool isOurs(const QString& openCommand) const;

    LibraryDatabase& m_storage;
    Places m_places;
    bool m_startMenu = true;
    bool m_openLinks = false;
};

} // namespace cj
