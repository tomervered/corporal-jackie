#include "ExternalPlayer.h"

#include "Logging.h"
#include "PlaybackSession.h"
#include "TorrentTransport.h"

#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

#ifdef Q_OS_ANDROID
#include "AndroidSupport.h"
#endif

namespace cj {

ExternalPlayer::ExternalPlayer(PlaybackSession& session, QObject* parent)
    : QObject(parent), m_session(session), m_vlc(findVlc())
{
    connect(&session, &PlaybackSession::sourceChanged, this, &ExternalPlayer::changed);
    connect(&session, &PlaybackSession::stateChanged, this, &ExternalPlayer::changed);
}

QString ExternalPlayer::findVlc()
{
#if defined(Q_OS_WIN)
    for (const char* key : {"HKEY_LOCAL_MACHINE\\SOFTWARE\\VideoLAN\\VLC", "HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\VideoLAN\\VLC"}) {
        const QSettings reg(QString::fromLatin1(key), QSettings::NativeFormat);
        const QString exe = reg.value(QStringLiteral("Default")).toString();
        if (!exe.isEmpty() && QFileInfo(exe).isExecutable())
            return QDir::fromNativeSeparators(exe);
        const QString dir = reg.value(QStringLiteral("InstallDir")).toString();
        if (!dir.isEmpty() && QFileInfo::exists(dir + QStringLiteral("/vlc.exe")))
            return QDir::fromNativeSeparators(dir) + QStringLiteral("/vlc.exe");
    }
    for (const char* env : {"ProgramFiles", "ProgramFiles(x86)", "ProgramW6432"}) {
        const QString base = qEnvironmentVariable(env);
        if (!base.isEmpty() && QFileInfo::exists(base + QStringLiteral("/VideoLAN/VLC/vlc.exe")))
            return QDir::fromNativeSeparators(base) + QStringLiteral("/VideoLAN/VLC/vlc.exe");
    }
    return {};
#elif defined(Q_OS_MACOS)
    for (const QString& app : {QStringLiteral("/Applications/VLC.app"), QDir::homePath() + QStringLiteral("/Applications/VLC.app")})
        if (QFileInfo(app + QStringLiteral("/Contents/MacOS/VLC")).isExecutable())
            return app + QStringLiteral("/Contents/MacOS/VLC");
    return {};
#elif defined(Q_OS_ANDROID)
    return {};
#else
    return QStandardPaths::findExecutable(QStringLiteral("vlc"));
#endif
}

QStringList ExternalPlayer::vlcArguments(const QString& link, double startSeconds, const QString& title)
{
    QStringList args;
    if (startSeconds >= 1)
        args << QStringLiteral("--start-time=%1").arg(qint64(startSeconds));
    if (!title.isEmpty())
        args << QStringLiteral("--meta-title=%1").arg(title);
    args << link;   // a web address or an absolute path: never read as an option
    return args;
}

QString ExternalPlayer::link() const
{
    if (!m_session.hasMedia() && !m_session.loading())
        return {};
    const PlayableSource& s = m_session.playableSource();
    switch (s.kind) {
    case PlayableSource::Kind::LocalFile:
        return QDir::toNativeSeparators(s.url.toLocalFile());
    case PlayableSource::Kind::Http:
        return s.url.toString(QUrl::FullyEncoded);
    case PlayableSource::Kind::Torrent: {
        if (s.origin.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive))
            return s.origin;
        if (s.url.scheme() == QLatin1String("magnet"))
            return s.url.toString(QUrl::FullyEncoded);
        const QString hash = TorrentTransport::infoHashOf(s.url);
        return hash.isEmpty() ? QString() : QStringLiteral("magnet:?xt=urn:btih:") + hash;
    }
    case PlayableSource::Kind::Archive:
    case PlayableSource::Kind::Usenet:
        // Read out of an archive or Usenet by this app: no link another
        // player could open.
        break;
    }
    return {};
}

bool ExternalPlayer::canOpen() const
{
    if (link().isEmpty())
        return false;
    const PlayableSource& s = m_session.playableSource();
    if (s.kind == PlayableSource::Kind::Torrent)
        return false;
    // Headers the server needs, other than the two VLC can send, would be
    // missing: the other player would get an error.
    for (auto it = s.headers.cbegin(); it != s.headers.cend(); ++it)
        if (it.key().compare(QLatin1String("User-Agent"), Qt::CaseInsensitive) != 0
            && it.key().compare(QLatin1String("Referer"), Qt::CaseInsensitive) != 0)
            return false;
#ifdef Q_OS_ANDROID
    return s.kind == PlayableSource::Kind::Http;   // a file would need a content:// link
#else
    return !m_vlc.isEmpty();
#endif
}

QString ExternalPlayer::openLabel() const
{
#ifdef Q_OS_ANDROID
    return QStringLiteral("Open with…");
#else
    return m_vlc.isEmpty() ? QString() : QStringLiteral("Open in VLC");
#endif
}

bool ExternalPlayer::copyLink()
{
    const QString text = link();
    if (text.isEmpty())
        return false;
    QGuiApplication::clipboard()->setText(text);
    const bool torrent = m_session.playableSource().kind == PlayableSource::Kind::Torrent;
    emit done(torrent ? QStringLiteral("Magnet link copied") : QStringLiteral("Link copied"), false);
    return true;
}

bool ExternalPlayer::open()
{
    if (!canOpen())
        return false;
    const PlayableSource& s = m_session.playableSource();
    const QString target = link();
    bool started = false;
#ifdef Q_OS_ANDROID
    started = openAndroidWith(target, m_session.title());
#else
    QStringList args = vlcArguments(target, m_session.position(), m_session.title());
    for (auto it = s.headers.cbegin(); it != s.headers.cend(); ++it)
        args.prepend((it.key().compare(QLatin1String("Referer"), Qt::CaseInsensitive) == 0 ? QStringLiteral("--http-referrer=")
                                                                                             : QStringLiteral("--http-user-agent="))
                     + it.value());
    started = QProcess::startDetached(m_vlc, args);
#endif
    if (!started) {
        qCWarning(lcApp) << "The other player did not start";
        emit done(QStringLiteral("The other player did not start"), true);
        return false;
    }
    qCInfo(lcApp) << "Sent the video to another player";
    m_session.pause();
    return true;
}

} // namespace cj
