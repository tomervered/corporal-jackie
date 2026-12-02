#pragma once
// One running copy of the app, and the links it is handed from outside.
//
// A magnet or stremio:// link clicked in the browser, or a file opened with
// the app, starts the program again with the link on its command line. The
// new copy hands the link to the one already running (a local socket, only
// for this user) and quits, so two copies never share the database and the
// torrent cache. The running copy brings its window forward and opens it.
//
// Links are held until the person has answered the first-run privacy
// question: opening one may contact add-ons or torrent peers.
//
// Exposed to QML as `inbox`.

#include <QObject>
#include <QStringList>

class QLocalServer;
class QLocalSocket;

namespace cj {

class Preferences;

class LinkInbox : public QObject
{
    Q_OBJECT

public:
    static constexpr int kMaxLinks = 16;              // per hand-off
    static constexpr int kMaxLinkBytes = 64 * 1024;   // per link

    // `name` is the socket's name (serverName()). `prefs` gates delivery on
    // the first-run answer.
    LinkInbox(const QString& name, Preferences& prefs, QObject* parent = nullptr);
    ~LinkInbox() override;

    // The socket's name for a data folder: one per user and data folder, so a
    // test's or a second profile's copy is not mistaken for this one.
    static QString serverName(const QString& dataDir);

    // In a starting copy: hands `links` to a copy already running and
    // returns true (this copy should quit), or false if none answers.
    // An empty list only brings that copy's window forward.
    static bool handOff(const QString& name, const QStringList& links, int timeoutMs = 1500);

    // Starts answering other copies. False if the socket could not be made
    // (the app still runs; a second copy just starts on its own).
    bool listen();

    // A link from this copy's own command line, or from another copy.
    void deliver(const QString& link);

signals:
    // A link to open, after the first-run answer. A stremio:// link is an
    // add-on to offer for install; anything else is opened like a typed link.
    void linkArrived(const QString& link);
    // Another copy was started: show the window.
    void raiseRequested();

private:
    void readFrom(QLocalSocket* socket);
    void flushHeld();

    QString m_name;
    Preferences& m_prefs;
    QLocalServer* m_server = nullptr;
    QStringList m_held;  // waiting for the first-run answer
};

} // namespace cj
