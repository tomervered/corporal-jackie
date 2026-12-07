#include "PlayerApplication.h"
#include "KeyedListModel.h"
#include "AppInfo.h"
#include "AppPaths.h"
#include "Caches.h"
#include "CrashHandler.h"
#include "DependencyInfo.h"
#include "Logging.h"
#include "MpvPlayer.h"
#include "MpvVideoItem.h"
#include "Preferences.h"
#include "PlaybackSession.h"
#include "LibraryDatabase.h"
#include "DesktopIntegration.h"
#include "LinkInbox.h"
#include "StremioAdapter.h"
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
#  include <QtGui/qpa/qplatformwindow_p.h>
#  include <QSurfaceFormat>
#  include <QWindow>
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif
#include <algorithm>
#include <clocale>
#include <exception>
#include <functional>
#include <memory>
#include <utility>

namespace {

// The Windows and macOS packages ship a trimmed copy of ICU's data
// (packaging/trim-icu-data.py). This checks the three things Qt uses it for.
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
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/CorporalJackie/images/app-icon.png")));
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

#ifdef Q_OS_WIN
    // A borderless full-screen OpenGL window makes Windows switch it to
    // exclusive full screen, which makes the video flash and stall. Keeping a
    // 1-pixel border in full screen is Qt's documented workaround.
    if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
        if (auto* native = window->nativeInterface<QNativeInterface::Private::QWindowsWindow>())
            native->setHasBorderInFullScreen(true);
    }
#endif
    return true;
}

#ifdef Q_OS_WIN
// --- Native video window spike (docs/NATIVE_VIDEO.md, step 1) ----------------
// CJ_NATIVE_VIDEO=gl or d3d11. Throwaway code to measure one thing: the GPU
// load when mpv draws with Direct3D 11 in a window of its own and the app's
// window sits on top of it, see-through where the video is. "gl" or "d3d11"
// is the API Qt Quick draws the app window with.

// Before the first window: an alpha channel for the app window, and Qt
// Quick's graphics API.
void prepareNativeVideoSpike(const QByteArray& api)
{
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setAlphaBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);
    QQuickWindow::setGraphicsApi(api == "d3d11" ? QSGRendererInterface::Direct3D11
                                                : QSGRendererInterface::OpenGL);
    qCInfo(lcApp).noquote() << "Native video spike: app window drawn with" << api;
}

// A plain window under the app window, the same size, that mpv draws in.
// The app window is made its owned window, so Windows keeps it on top; it
// gets the taskbar button, the video window none.
void attachNativeVideoWindow(QQmlApplicationEngine& engine, cj::MpvPlayer& player)
{
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (!window)
        return;
    auto* video = new QWindow;  // lives as long as the app
    video->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    video->setTitle(window->title());
    video->setGeometry(window->geometry());
    // No alpha channel: the default format asks for one (for the app window),
    // and Qt makes such windows layered, which Windows then never shows.
    QSurfaceFormat opaque = video->format();
    opaque.setAlphaBufferSize(0);
    video->setFormat(opaque);
    video->create();
    const auto videoHwnd = reinterpret_cast<HWND>(video->winId());
    const auto appHwnd = reinterpret_cast<HWND>(window->winId());
    SetWindowLongPtrW(videoHwnd, GWL_EXSTYLE,
                      (GetWindowLongPtrW(videoHwnd, GWL_EXSTYLE) | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)
                          & ~static_cast<LONG_PTR>(WS_EX_LAYERED));
    SetWindowLongPtrW(appHwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(videoHwnd));
    SetWindowLongPtrW(appHwnd, GWL_EXSTYLE, GetWindowLongPtrW(appHwnd, GWL_EXSTYLE) | WS_EX_APPWINDOW);
    player.setNativeWindow(static_cast<int64_t>(video->winId()));

    // Ownership keeps the video window from ever covering the app window,
    // but not from sinking under other programs' windows: put it straight
    // under the app window every time that one moves, changes or is raised.
    //
    // Round 2: while only the video shows (bar hidden, nothing else on the
    // app window), the app window is cut to an empty region, so Windows has
    // nothing to blend over the video. The first mouse move brings it back.
    struct Clip { bool on = false; POINT cursor{}; };
    auto clip = std::make_shared<Clip>();
    auto follow = [window, video, videoHwnd, appHwnd, clip] {
        const bool shown = window->isVisible() && window->visibility() != QWindow::Minimized;
        if (shown)
            video->setGeometry(window->geometry());
        video->setVisible(shown);
        if (shown)
            SetWindowPos(videoHwnd, appHwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

        const bool alone = shown && window->property("nativeVideoAlone").toBool();
        if (alone && !clip->on) {
            GetCursorPos(&clip->cursor);
            SetWindowRgn(appHwnd, CreateRectRgn(0, 0, 0, 0), TRUE);  // Windows owns the region now
            clip->on = true;
        } else if (clip->on) {
            POINT now{};
            GetCursorPos(&now);
            const bool moved = now.x != clip->cursor.x || now.y != clip->cursor.y;
            if (!alone || moved) {
                SetWindowRgn(appHwnd, nullptr, TRUE);
                clip->on = false;
                if (moved)
                    QMetaObject::invokeMethod(window, "showControls");
                window->requestUpdate();
            }
        }
    };
    QObject::connect(window, &QWindow::xChanged, video, follow);
    QObject::connect(window, &QWindow::yChanged, video, follow);
    QObject::connect(window, &QWindow::widthChanged, video, follow);
    QObject::connect(window, &QWindow::heightChanged, video, follow);
    QObject::connect(window, &QWindow::visibilityChanged, video, follow);
    QObject::connect(window, &QWindow::activeChanged, video, follow);
    // Another program raised over the app and then closed: the app window
    // comes back up without an activation Qt reports. A cheap re-check.
    auto* keepUnder = new QTimer(video);
    QObject::connect(keepUnder, &QTimer::timeout, video, follow);
    keepUnder->start(100);  // also how soon a mouse move brings the bar back

    // A close sent to the video window (Alt+F4 can't reach it, but a script's
    // CloseMainWindow can) closes the app window instead.
    struct CloseForwarder : QObject {
        QWindow* app;
        explicit CloseForwarder(QWindow* a, QObject* parent) : QObject(parent), app(a) {}
        bool eventFilter(QObject*, QEvent* e) override
        {
            if (e->type() != QEvent::Close)
                return false;
            e->ignore();
            QMetaObject::invokeMethod(app, &QWindow::close, Qt::QueuedConnection);
            return true;
        }
    };
    video->installEventFilter(new CloseForwarder(window, video));
    // Let go of the app window before the video window goes, or Windows
    // destroys the app window with its owner behind Qt's back.
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, video, [video, appHwnd] {
        SetWindowLongPtrW(appHwnd, GWLP_HWNDPARENT, 0);
        video->hide();
    });
    follow();
    qCInfo(lcApp) << "Native video spike: video window" << video->geometry();
}
#endif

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
    std::unique_ptr<cj::MpvPlayer> player;

    // The database, preferences and everything that is not the window.
    cj::PlayerApplication core(paths.data, paths.cache);

    // Torrents reach mpv through this. Its storage settings are the
    // preferences as they were at start; changes in Settings apply the next
    // time the app opens.
    transport = std::make_unique<cj::TorrentTransport>(core.brokerSettings());

    // Rule 3: one mpv instance for the whole app, reused for every item.
    try {
        player = std::make_unique<cj::MpvPlayer>();
    } catch (const std::exception& e) {
        qCCritical(lcTargets) << "Could not start mpv:" << e.what();
        return 1;
    }
    core.start(player.get(), *transport, transport->registerWith(player->handle()));
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &core, &cj::PlayerApplication::shutDown);
    if (!smokeTest)
        refreshAddonsWhenAllowed(core);

    const QByteArray nativeVideo = cj::MpvPlayer::nativeWindowRequest();
    if (nativeVideo.isEmpty())
        cj::MpvVideoItem::useOpenGL();
#ifdef Q_OS_WIN
    else
        prepareNativeVideoSpike(nativeVideo);
#endif
    registerQmlTypes();
    QStringList qmlWarnings;  // declared first: the engine writes to it until it is gone
    QQmlApplicationEngine engine;
    if (!loadMainWindow(engine, core, qmlWarnings))
        return 1;
#ifdef Q_OS_WIN
    if (!nativeVideo.isEmpty())
        attachNativeVideoWindow(engine, *player);
#endif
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
