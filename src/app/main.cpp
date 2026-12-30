#include "PlayerApplication.h"
#include "FilePicker.h"
#include "KeyedListModel.h"
#include "AppInfo.h"
#include "AppPaths.h"
#include "Caches.h"
#include "CatalogBrowser.h"
#include "CrashHandler.h"
#include "DependencyInfo.h"
#include "GraphicsCards.h"
#include "Logging.h"
#include "MpvPlayer.h"
#ifdef Q_OS_ANDROID
#include "AndroidSupport.h"
#include "AndroidVideo.h"
#endif
#include "MpvVideoItem.h"
#include "Preferences.h"
#include "PlaybackSession.h"
#include "LibraryDatabase.h"
#include "DesktopIntegration.h"
#include "LightVersion.h"
#include "LinkInbox.h"
#include "StremioAdapter.h"
#include "PackedTransport.h"
#include "ScopedHttp.h"
#include "TorrentTransport.h"

#include <QCollator>
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSslSocket>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTimeZone>
#include <QTimer>
#ifdef Q_OS_WIN
#  include "NativeVideoWindow.h"
#endif
#include <algorithm>
#include <clocale>
#include <exception>
#include <functional>
#include <memory>
#include <utility>

namespace {

// The Windows and macOS packages use the system's ICU
// (packaging/windows/use-windows-icu.py, packaging/macos/use-macos-icu.sh).
// This checks the three things Qt uses it for.
// Empty when they all work, else what broke.
QString icuProblem()
{
    QCollator german{QLocale(QLocale::German)};
    if (german.compare(QStringLiteral("\u00e4"), QStringLiteral("z")) >= 0)
        return QStringLiteral("sorting (German \u00e4 after z)");
    const QTimeZone berlin(QByteArrayLiteral("Europe/Berlin"));
    if (!berlin.isValid() || berlin.displayName(QTimeZone::StandardTime, QTimeZone::LongName, QLocale(QLocale::German)).isEmpty())
        return QStringLiteral("time zones (no name for Europe/Berlin)");
    QStringDecoder hebrew("windows-1255");
    const QString alef = hebrew.isValid() ? QString(hebrew("\xe0")) : QString();
    if (alef != QChar(0x05D0))
        return QStringLiteral("text encodings (windows-1255)");
    return {};
}

// Why the smoke test failed, as the process exit code, so a CI log that only
// shows the number still says what broke.
enum SmokeTestExitCode {
    SmokePassed = 0,
    SmokeFileDidNotPlay = 2,
    SmokeNoTls = 3,
    SmokeDatabaseDidNotOpen = 4,
    SmokeQmlWarnings = 5,
    SmokeUpscalerTurnedOff = 6,
    SmokeIcuDataMissing = 7,
};

// The name, version and icon that the window, the taskbar and the folders use.
void setAppIdentity()
{
    QGuiApplication::setApplicationName(QString::fromLatin1(cj::app::kName));
    QGuiApplication::setApplicationDisplayName(QString::fromLatin1(cj::app::kName));
    QGuiApplication::setApplicationVersion(QString::fromLatin1(cj::app::kVersion));
    // The taskbar, title bar and Alt+Tab show this: the side bar's badge without its dark outline
    // (that outline vanishes on a dark taskbar and made the icon look smaller than others).
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/CorporalJackie/images/logo.png")));
    // No organization name on purpose: it would add a second "Corporal Jackie"
    // folder level to every path (see AppPaths.h).
    QGuiApplication::setOrganizationDomain(QString::fromLatin1(cj::app::kOrgDomain));
}

// The first lines of every log: what is running, where its files are, and
// whether the last run crashed.
void logStartup(const cj::AppPaths& paths)
{
    qCInfo(lcApp).noquote() << cj::app::kName << cj::app::kVersion << "starting";
    qCInfo(lcApp).noquote() << "data:" << paths.data << "cache:" << paths.cache;
    for (const auto& dep : cj::dependencyVersions())
        qCInfo(lcApp).noquote() << dep.name << dep.version;

    if (const QString crash = cj::crash::takePreviousReport(paths.logs); !crash.isEmpty())
        qCWarning(lcApp).noquote() << "Previous run crashed:" << crash;
}

// Runs `job` once, when the user answers the first-run privacy question.
// Used for anything that connects to the internet before that answer exists.
void runAfterPrivacyAnswer(cj::PlayerApplication& core, std::function<void()> job)
{
    auto* once = new QObject(&core);
    QObject::connect(&core.preferences(), &cj::Preferences::privacyChanged, once, [once, job = std::move(job)] {
        job();
        once->deleteLater();
    });
}

// The add-ons' manifests are fetched again after the first-run answer,
// never before it.
void refreshAddonsWhenAllowed(cj::PlayerApplication& core)
{
    if (core.preferences().privacyChosen())
        QTimer::singleShot(3000, &core, [&core] { core.addons().refreshManifests(); });
    else
        runAfterPrivacyAnswer(core, [&core] { core.addons().refreshManifests(); });
}

// The C++ classes that the QML screens create or refer to by name.
void registerQmlTypes()
{
    // The C++ types have a module of their own: sharing the QML files' URI
    // made Qt 6.12 call "CorporalJackie" ambiguous in the packaged app.
    qmlRegisterType<cj::MpvVideoItem>("CorporalJackie.Player", 1, 0, "VideoSurface");
    qmlRegisterType<cj::KeyedListModel>("CorporalJackie.Player", 1, 0, "KeyedList");
    qmlRegisterType<cj::FilePicker>("CorporalJackie.Player", 1, 0, "FilePicker");
    qmlRegisterUncreatableType<cj::PlaybackSession>("CorporalJackie.Player", 1, 0, "Session",
                                                    QStringLiteral("Use the app's session"));
    qmlRegisterUncreatableMetaObject(cj::staticMetaObject, "CorporalJackie.Player", 1, 0, "Playback",
                                     QStringLiteral("Enums only"));
}

// Loads Main.qml into `engine`. Every QML warning is added to `qmlWarnings`,
// which the smoke test reads. Returns false if the window could not be made.
bool loadMainWindow(QQmlApplicationEngine& engine, cj::PlayerApplication& core, QStringList& qmlWarnings)
{
    // Posters and other images are kept on disk, up to a limit.
    engine.setNetworkAccessManagerFactory(core.caches().factory());
    // Packaged builds keep Qt's QML modules in a "qml" folder next to the app.
    // Without this, Qt looks in its build machine's install path and fails.
    const QString bundled = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("qml"));
    if (QDir(bundled).exists())
        engine.addImportPath(bundled);
    core.exposeTo(engine.rootContext());

    // A QML warning is a bug (a broken binding, a missing name): the smoke
    // test fails on any. A poster that fails to download or decode is the
    // network's doing, not the code's, so it does not count.
    QObject::connect(&engine, &QQmlEngine::warnings, &engine, [&qmlWarnings](const QList<QQmlError>& errors) {
        for (const QQmlError& e : errors)
            if (!e.description().contains(QLatin1String("QQuickImage")))
                qmlWarnings << e.toString();
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &engine,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/CorporalJackie/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        qCCritical(lcUi) << "Main window failed to load";
        return false;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    // Android draws the app under the status and navigation bars; the window
    // keeps its pages and controls out of them (Main.qml safeLeft and so on).
    if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
        const auto applyMargins = [window] {
            const QMargins m = window->safeAreaMargins();
            window->setProperty("safeLeft", m.left());
            window->setProperty("safeTop", m.top());
            window->setProperty("safeRight", m.right());
            window->setProperty("safeBottom", m.bottom());
        };
        QObject::connect(window, &QWindow::safeAreaMarginsChanged, window, applyMargins);
        applyMargins();
    }
#endif

#ifdef Q_OS_WIN
    // No border, ever, also in full screen (Tomer, 2026-12-07: an always-lit
    // frame is bad for OLED screens). Qt's setHasBorderInFullScreen, its
    // workaround for exclusive full screen, showed as a frame with the
    // picture peeking out; and Windows 11 draws its own 1 px border round
    // framed windows, taken off here.
    if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
        cj::removeWindowBorder(window);
        cj::keepOutOfExclusiveFullScreen(window);
    }
#endif
    return true;
}


// What the command line names, made independent of this copy's working
// folder: a relative file path becomes absolute, since it may be handed to
// a copy that was started somewhere else. Links are left as they are.
QStringList linksFromCommandLine(const QStringList& args)
{
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+:"));
    QStringList out;
    for (const QString& arg : args) {
        const QFileInfo file(arg);
        // "C:\x" matches the scheme pattern too; an existing file wins.
        out << (file.exists() || !scheme.match(arg).hasMatch() ? file.absoluteFilePath() : arg);
    }
    return out;
}

// CJ_SMOKE_UPSCALER=fsr: play with that upscaler on, and fail if the
// graphics driver could not run it (the player turns it off then).
// One this computer does not have (MetalFX on a CI Mac without a GPU for it,
// say) is skipped. Returns the upscaler to check, or "" for none.
QString turnOnSmokeTestUpscaler(cj::PlaybackSession& session)
{
    const QString upscaler = qEnvironmentVariable("CJ_SMOKE_UPSCALER");
    if (upscaler.isEmpty())
        return {};
    if (!session.upscalers().contains(upscaler)) {
        qCInfo(lcApp).noquote() << "Smoke test: upscaler" << upscaler << "is not available here; not tested";
        return {};
    }
    session.setUpscaler(upscaler);
    return upscaler;
}

// The smoke test's checks, run once the window has had time to open (and the
// file, if one was given, time to start). Returns SmokePassed or the first
// failure, after logging it.
SmokeTestExitCode checkSmokeTest(cj::PlayerApplication& core, const QStringList& qmlWarnings,
                                 bool withFile, const QString& upscaler)
{
    cj::PlaybackSession& session = core.session();
    // Add-ons are reached over HTTPS: a package without Qt's TLS plugin
    // would install nothing.
    if (!QSslSocket::supportsSsl()) {
        qCCritical(lcApp) << "Smoke test failed: no TLS backend (available:"
                          << QSslSocket::availableBackends() << ")";
        return SmokeNoTls;
    }
    // CJ_SMOKE_ICU=1 on the packaged Windows and macOS builds, whose ICU
    // data is trimmed. Linux builds may use Qt without ICU.
    if (qEnvironmentVariableIntValue("CJ_SMOKE_ICU") == 1) {
        if (const QString problem = icuProblem(); !problem.isEmpty()) {
            qCCritical(lcApp).noquote() << "Smoke test failed: ICU data is missing something Qt needs:" << problem;
            return SmokeIcuDataMissing;
        }
    }
    if (!core.storage().isOpen()) {
        qCCritical(lcApp).noquote() << "Smoke test failed: the database did not open:" << core.storage().error();
        return SmokeDatabaseDidNotOpen;
    }
    if (!qmlWarnings.isEmpty()) {
        qCCritical(lcApp).noquote() << "Smoke test failed: QML warnings:\n" << qmlWarnings.join(QLatin1Char('\n'));
        return SmokeQmlWarnings;
    }
    if (withFile && !(session.hasMedia() && session.position() > 0.5)) {
        qCCritical(lcApp) << "Smoke test failed: file did not play (state:"
                          << session.state() << "position:" << session.position() << ")";
        return SmokeFileDidNotPlay;
    }
    if (!upscaler.isEmpty() && session.upscaler() != upscaler) {
        qCCritical(lcApp).noquote() << "Smoke test failed: upscaler" << upscaler << "is" << session.upscaler();
        return SmokeUpscalerTurnedOff;
    }
    qCInfo(lcApp) << "Smoke test passed: window opened" << (withFile ? "and the file played" : "")
                  << "TLS:" << QSslSocket::activeBackend();
    return SmokePassed;
}

// --smoke-test: CI opens the window (and plays a file, if given), checks
// that everything came up, and the app quits with a SmokeTestExitCode.
void startSmokeTest(cj::PlayerApplication& core, const QStringList& qmlWarnings, bool withFile)
{
    const QString upscaler = turnOnSmokeTestUpscaler(core.session());
    const int waitMs = withFile ? 4000 : 1000;
    QTimer::singleShot(waitMs, &core, [&core, &qmlWarnings, withFile, upscaler] {
        const SmokeTestExitCode result = checkSmokeTest(core, qmlWarnings, withFile, upscaler);
        if (result == SmokePassed)
            QCoreApplication::quit();  // closes the window the normal way
        else
            QCoreApplication::exit(result);
    });
}

// Logs, once, how long the app took from main() until the window's first
// frame was on screen ("Timing:" lines, docs/PERFORMANCE.md).
void logFirstFrame(QQmlApplicationEngine& engine, const QElapsedTimer& sinceStart)
{
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (!window)
        return;
    // frameSwapped comes from the render thread, so a second one can be
    // queued before the first is handled: the flag keeps it to one line.
    auto done = std::make_shared<bool>(false);
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [done, &sinceStart] {
        if (*done)
            return;
        *done = true;
        qCInfo(lcTiming) << "Window shown after" << sinceStart.elapsed() << "ms";
    });
}

// With CJ_FRAME_TIMES=1 set, every 5 s with drawing logs how many frames the
// window drew and the gaps between them. An idle window should draw none;
// smooth scrolling keeps the slowest gap near one screen refresh.
void logFrameTimes(QQmlApplicationEngine& engine)
{
    if (qEnvironmentVariableIntValue("CJ_FRAME_TIMES") != 1)
        return;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (!window)
        return;
    struct Frames {
        QElapsedTimer sinceLast;
        QList<qint64> gaps;  // microseconds
    };
    auto frames = std::make_shared<Frames>();
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [frames] {
        if (frames->sinceLast.isValid())
            frames->gaps << frames->sinceLast.nsecsElapsed() / 1000;
        frames->sinceLast.start();
    });
    auto* report = new QTimer(window);
    report->setInterval(5000);
    QObject::connect(report, &QTimer::timeout, window, [frames] {
        QList<qint64> gaps = std::exchange(frames->gaps, {});
        if (gaps.isEmpty())
            return;
        std::sort(gaps.begin(), gaps.end());
        const auto ms = [](qint64 us) { return QString::number(double(us) / 1000.0, 'f', 1); };
        qCInfo(lcTiming).noquote() << "Frames in 5 s:" << gaps.size() << "| gap median" << ms(gaps[gaps.size() / 2])
                                   << "ms, 95%" << ms(gaps[gaps.size() * 95 / 100]) << "ms, slowest"
                                   << ms(gaps.last()) << "ms";
    });
    report->start();
}

} // namespace

int main(int argc, char* argv[])
{
    static QElapsedTimer sinceStart;
    sinceStart.start();
    QGuiApplication app(argc, argv);
    setAppIdentity();

    QCommandLineParser args;
    args.setApplicationDescription(QStringLiteral("A native media player that streams torrents."));
    args.addHelpOption();
    args.addVersionOption();
    const QCommandLineOption smokeTestOption(
        QStringLiteral("smoke-test"),
        QStringLiteral("Open the window (and play the given file), then quit. Used by CI."));
    args.addOption(smokeTestOption);
    args.addPositionalArgument(QStringLiteral("file"), QStringLiteral("A video file to open."));
    args.process(app);
    const bool smokeTest = args.isSet(smokeTestOption);
    const QStringList filesToOpen = linksFromCommandLine(args.positionalArguments());
    if (smokeTest)
        QStandardPaths::setTestModeEnabled(true);
    const cj::AppPaths paths = cj::AppPaths::resolve();
    cj::GraphicsCards::waitForEarlierCopy();
    // A copy is running already (a link clicked in the browser, a file
    // opened with the app): it takes the links and comes to the front.
    if (!smokeTest && cj::LinkInbox::handOff(cj::LinkInbox::serverName(paths.data), filesToOpen))
        return 0;
    cj::PlayerApplication::useLeftToRight();

    // mpv parses numbers with the C locale; Qt may have changed it.
    std::setlocale(LC_NUMERIC, "C");

    if (!paths.ensureExist() || !cj::logging::init(paths.logs))
        qCWarning(lcApp) << "Could not create app folders; logging to stderr only";
    cj::crash::install(paths.logs);
    logStartup(paths);

    // Declared in the order they must outlive each other: the transport
    // outlives mpv (mpv reads its streams until it closes), and both outlive
    // the core, whose PlaybackSession drives mpv and whose cache worker asks the
    // transport. They are made after the core, which holds their settings.
    std::unique_ptr<cj::TorrentTransport> transport;
    std::unique_ptr<cj::PackedTransport> packed;
    std::unique_ptr<cj::MpvPlayer> player;

    // The database, preferences and everything that is not the window.
    cj::PlayerApplication core(paths.data, paths.cache);

    // NVIDIA VSR is saved but Windows runs this copy on the other card (a
    // laptop's own graphics, on battery or by preference): it can only run
    // on its card, so the app moves there and starts again, once.
    if (!smokeTest && core.moveToUpscalerCard() && cj::GraphicsCards::relaunch())
        return 0;

    // Torrents reach mpv through this. Its storage settings are the
    // preferences as they were at start; changes in Settings apply the next
    // time the app opens.
    transport = std::make_unique<cj::TorrentTransport>(core.brokerSettings());

    // Windows: mpv draws in its own window under the app window
    // (docs/NATIVE_VIDEO.md). The Settings switch as it was at start.
    const bool nativeVideo = cj::MpvPlayer::nativeWindowWanted(core.preferences().nativeVideo());
    core.setNativeVideo(nativeVideo);

    // Rule 3: one mpv instance for the whole app, reused for every item.
    try {
        player = std::make_unique<cj::MpvPlayer>(nativeVideo ? cj::MpvPlayer::Mode::NativeWindow
                                                             : cj::MpvPlayer::Mode::Video);
    } catch (const std::exception& e) {
        qCCritical(lcTargets) << "Could not start mpv:" << e.what();
        return 1;
    }
#ifdef Q_OS_ANDROID
    // What a TV box has little power for: a switch, off at first.
    if (nativeVideo) {
        const auto upscaling = [&core, &player] {
            player->allowUpscaling(!cj::lightVersion()
                                      && (!cj::isAndroidTv() || core.preferences().tvUpscaling()));
        };
        upscaling();
        QObject::connect(&core.preferences(), &cj::Preferences::tvEffectsChanged, player.get(), upscaling);
    }
#endif
    // Archives and Usenet: volumes and NZBs on the web come through mpv's
    // own web reader, with its rules for headers and redirects.
    cj::ScopedHttp* http = &player->http();
    packed = std::make_unique<cj::PackedTransport>([http](const QUrl& url) { return http->openReader(url); });
    if (!packed->registerWith(player->handle()))
        packed.reset();
    core.start(player.get(), *transport, transport->registerWith(player->handle()), packed.get(), http);
    // Ask the add-ons for Home now: their answers travel while the window is
    // built (Qt's HTTP runs on its own thread). Not in the smoke test, and
    // not when the app starts with a file or link: that plays first.
    if (!smokeTest && filesToOpen.isEmpty() && core.preferences().privacyChosen())
        core.browser().loadHome();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &core, &cj::PlayerApplication::shutDown);
    if (!smokeTest)
        refreshAddonsWhenAllowed(core);

#ifdef Q_OS_WIN
    if (nativeVideo)
        cj::NativeVideoWindow::prepareGraphics();
    else
#endif
        cj::MpvVideoItem::useOpenGL();
    // The light version: Qt's plain text drawing (glyphs from the system's
    // font engine, a simple texture) instead of its distance-field text,
    // which costs more per pixel on an OpenGL ES 2 box.
    if (cj::lightVersion()) {
        QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
        qCInfo(lcApp) << "Light version";
    }
    registerQmlTypes();
#ifdef Q_OS_ANDROID
    if (nativeVideo)
        cj::AndroidVideo::prepareGraphics();
#endif
    QStringList qmlWarnings;  // declared first: the engine writes to it until it is gone
    QQmlApplicationEngine engine;
#ifdef Q_OS_ANDROID
    // The video's layer under the app window (docs/NATIVE_VIDEO.md).
    std::unique_ptr<cj::AndroidVideo> videoLayer;
    if (nativeVideo) {
        videoLayer = std::make_unique<cj::AndroidVideo>(player.get());
        engine.rootContext()->setContextProperty(QStringLiteral("androidVideo"), videoLayer.get());
    }
#endif
    if (!loadMainWindow(engine, core, qmlWarnings))
        return 1;
#ifdef Q_OS_WIN
    if (nativeVideo) {
        if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first()))
            new cj::NativeVideoWindow(window, player.get());  // owned by the window
    }
#endif
    // Settings' "Restart now" (a new graphics card): a new copy starts, then
    // this one closes its window, the way a person would. Not
    // QCoreApplication::quit: with mpv's own video window, Qt's quit closes
    // that window first, it refuses while the app window is open, and the
    // quit is cancelled (NativeVideoWindow).
    if (auto* window = qobject_cast<QWindow*>(engine.rootObjects().first())) {
        QObject::connect(&core.graphics(), &cj::GraphicsCards::restartRequested, window, [window] {
            if (cj::GraphicsCards::relaunch())
                window->close();
        });
    }
    logFirstFrame(engine, sinceStart);
    logFrameTimes(engine);

    if (smokeTest) {
        // The smoke test does not wait for the first-run answer.
        if (!filesToOpen.isEmpty())
            core.session().openPath(filesToOpen.first());
        startSmokeTest(core, qmlWarnings, !filesToOpen.isEmpty());
    } else {
        core.inbox().listen();
        core.desktop().applyAtStart();
        // Opened once the first-run question is answered (a torrent
        // connects to other people's computers, an add-on link to its server).
        if (!filesToOpen.isEmpty())
            core.inbox().deliver(filesToOpen.first());
    }

    const int code = app.exec();
    qCInfo(lcApp) << "Exiting with code" << code;
    cj::logging::shutdown();
    return code;
}
