#pragma once
// The video playing now, somewhere else: its link on the clipboard, or the
// video itself in VLC (Windows, macOS, Linux) or in an app Android offers
// (Open with...). Exposed to QML as `externalPlayer`.
//
// The link is what the video was opened from: a web address, a file's path,
// or for a torrent its magnet link. A torrent does not go to VLC: VLC can
// only read it through a local web server, which Corporal Jackie does not
// run (torrents reach mpv through torrent://, docs/ARCHITECTURE.md).

#include <QObject>
#include <QString>

namespace cj {

class PlaybackSession;

class ExternalPlayer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString link READ link NOTIFY changed)
    Q_PROPERTY(bool canOpen READ canOpen NOTIFY changed)
    Q_PROPERTY(QString openLabel READ openLabel CONSTANT)

public:
    explicit ExternalPlayer(PlaybackSession& session, QObject* parent = nullptr);

    QString link() const;
    bool canOpen() const;
    // "Open in VLC", or on Android "Open with…"; empty when there is no
    // player to send it to.
    QString openLabel() const;

    Q_INVOKABLE bool copyLink();
    // Starts the other player at the current time and pauses this one.
    Q_INVOKABLE bool open();

    // Where VLC is on this computer, or "" (Windows: its registry entry,
    // then Program Files; macOS: /Applications; elsewhere: the PATH).
    static QString findVlc();
    // VLC's arguments for a link at a time.
    static QStringList vlcArguments(const QString& link, double startSeconds, const QString& title);

signals:
    void changed();
    void done(const QString& message, bool isError);

private:
    PlaybackSession& m_session;
    QString m_vlc;
};

} // namespace cj
