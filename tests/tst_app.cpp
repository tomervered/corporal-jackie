// The app as main() builds it, around the fake target: what the user set is
// kept between runs, a fresh install gets its defaults, an import reloads the
// add-ons and folders, and settings from before the database are copied in.
// Also the torrent preferences and the cache sizes shown in Settings.

#include "PlayerApplication.h"
#include "Casting.h"
#include "CatalogBrowser.h"
#include "Caches.h"
#include "DesktopIntegration.h"
#include "LinkInbox.h"
#include "FakeTarget.h"
#include "FileList.h"
#include "FilePicker.h"
#include "InputRouter.h"
#include "KeyedListModel.h"
#include "PlayerRing.h"
#include "LocalLibrary.h"
#include "Preferences.h"
#include "PlaybackSession.h"
#include "LibraryDatabase.h"
#include "StremioAdapter.h"
#include "TorrentTransport.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <future>
#include <memory>

using namespace cj;

namespace {

// One run of the app: the core, a transport with no network, the fake target.
struct Run
{
    explicit Run(const QString& root)
        : owned(std::make_unique<PlayerApplication>(QDir(root).filePath(QStringLiteral("data")),
                                          QDir(root).filePath(QStringLiteral("cache"))))
        , core(*owned)
    {
        BrokerSettings s = core.brokerSettings();
        s.loopbackOnly = true;
        torrents = std::make_unique<TorrentTransport>(s);
        core.start(&target, *torrents, false);
    }
    ~Run()
    {
        core.storage().flush();
        owned.reset();   // before the target and transport it uses
    }

    FakeTarget target;
    std::unique_ptr<TorrentTransport> torrents;
    std::unique_ptr<PlayerApplication> owned;
    PlayerApplication& core;
};

QStringList defaultUrls()
{
    return {QString::fromLatin1(StremioAdapter::kDefaultAddonUrl), QString::fromLatin1(StremioAdapter::kPublicDomainUrl)};
}

QStringList addonUrls(const StremioAdapter& addons)
{
    QStringList urls;
    for (const InstalledAddon& a : addons.addons())
        urls << a.manifestUrl.toString();
    return urls;
}

void writeFile(const QString& path, const QByteArray& bytes)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(bytes);
}

} // namespace

class TestApp : public QObject
{
    Q_OBJECT

private slots:
    // An exported file named without an ending gets one; a document picked
    // on Android keeps its name.
    void savedFilesGetAnEnding()
    {
        const auto named = [](const char* url) { return FilePicker::withSuffix(QUrl(QString::fromLatin1(url)), QStringLiteral("json")).toString(); };
        QCOMPARE(named("file:///home/a.b/my colors"), QStringLiteral("file:///home/a.b/my colors.json"));
        QCOMPARE(named("file:///home/colors.json"), QStringLiteral("file:///home/colors.json"));
        QCOMPARE(named("file:///home/colors.txt"), QStringLiteral("file:///home/colors.txt"));
        QCOMPARE(named("content://docs/document/12"), QStringLiteral("content://docs/document/12"));
    }

    // The player's ring: along the bar, past its end to the corner and back,
    // up to a TV's time bar and down to the same button, over what is hidden,
    // and a press while the bar is hidden waits for it.
    void playerRing()
    {
        QQuickItem page;   // Qt 6.12 never shows an item without a parent again
        QQuickItem bar(&page);
        const auto button = [&bar](const char* name, qreal x, qreal y) {
            auto* b = new QQuickItem(&bar);
            b->setObjectName(QString::fromLatin1(name));
            b->setPosition({x, y});
            b->setSize({40, 40});
            return b;
        };
        QQuickItem* play = button("tvPlayPause", 100, 100);
        QQuickItem* chapters = button("chapters", 150, 100);
        QQuickItem* gear = button("gear", 200, 100);
        QQuickItem* seek = button("seekBar", 0, 60);
        QQuickItem* close = button("close", 400, -300);
        PlayerRing ring;
        QCOMPARE(ring.move(QStringLiteral("right")), false);   // no bar yet
        ring.setBar(&bar);
        const auto list = [](std::initializer_list<QObject*> items) {
            QVariantList out;
            for (QObject* i : items)
                out << QVariant::fromValue(i);
            return out;
        };
        ring.setProperty("buttons", list({chapters, play, gear}));
        ring.setProperty("cornerButtons", list({nullptr, close}));
        ring.setProperty("seekBar", QVariant::fromValue(seek));
        const auto after = [&ring](const char* way) { ring.move(QString::fromLatin1(way)); return ring.item(); };

        QCOMPARE(after("left"), play);   // starts on Play, wherever it is in the row
        QCOMPARE(after("right"), chapters);
        chapters->setVisible(false);
        QCOMPARE(after("left"), play);   // the ringed one went: Play again
        QCOMPARE(after("right"), gear);
        QCOMPARE(after("right"), close);
        QVERIFY(!ring.move(QStringLiteral("right")));
        QCOMPARE(after("left"), gear);
        QCOMPARE(after("up"), close);    // no stop on the time bar here
        QCOMPARE(after("down"), gear);

        ring.setProperty("stopsOnSeekBar", true);
        QCOMPARE(after("up"), seek);
        QCOMPARE(after("down"), gear);
        QCOMPARE(after("up"), seek);
        QCOMPARE(after("up"), close);

        ring.clear();
        QVERIFY(!ring.press());
        bar.setVisible(false);
        QVERIFY(ring.move(QStringLiteral("right")));
        QVERIFY(!ring.item());
        bar.setVisible(true);
        QCOMPARE(ring.item(), play);
        QSignalSpy changed(&ring, &PlayerRing::itemChanged);
        delete play;   // the ring lets go of it
        QCOMPARE(changed.size(), 1);
        QVERIFY(!ring.item());
        QCOMPARE(after("left"), gear);   // no Play: the first button
    }

    // A TV's file window: folders first, only the files asked for, Back a
    // folder up, and the next pick starts where the last one was.
    void tvFileList()
    {
        QTemporaryDir dir;
        QDir root(dir.path());
        QVERIFY(root.mkpath(QStringLiteral("usb/Films")) && root.mkpath(QStringLiteral("inner")));
        writeFile(root.filePath(QStringLiteral("usb/Films/first.srt")), "1");
        writeFile(root.filePath(QStringLiteral("usb/Films/FIRST.SRT.txt")), "1");
        writeFile(root.filePath(QStringLiteral("usb/Films/Second.SRT")), "1");
        FileList list;
        list.setDrives({{QStringLiteral("Box"), root.filePath(QStringLiteral("inner"))}, {QStringLiteral("USB"), root.filePath(QStringLiteral("usb"))}});
        FilePicker::setList(&list);
        const auto restore = qScopeGuard([] { FilePicker::setList(nullptr); });
        const auto shown = [&list] {
            QStringList out;
            for (const QVariant& row : list.rows())
                out << row.toMap().value(QStringLiteral("kind")).toString() + QLatin1Char(':') + row.toMap().value(QStringLiteral("name")).toString();
            return out;
        };

        FilePicker subtitle;
        subtitle.setProperty("title", QStringLiteral("Load a subtitle file"));
        subtitle.setProperty("nameFilters", QStringList{QStringLiteral("Subtitles (*.srt *.ass)"), QStringLiteral("All files (*)")});
        QSignalSpy taken(&subtitle, &FilePicker::accepted);
        subtitle.open();
        QVERIFY(list.isOpen());
        QCOMPARE(shown(), QStringList({QStringLiteral("folder:Box"), QStringLiteral("folder:USB")}));
        list.choose(1);
        QCOMPARE(shown(), QStringList({QStringLiteral("up:Up"), QStringLiteral("folder:Films")}));
        QVERIFY(list.note().isEmpty());   // it has a folder to go into
        list.choose(1);
        QCOMPARE(shown(), QStringList({QStringLiteral("up:Up"), QStringLiteral("file:first.srt"), QStringLiteral("file:Second.SRT")}));
        list.back();
        list.back();
        QCOMPARE(shown().size(), 2);
        list.back();   // from the drives: away, nothing picked
        QVERIFY(!list.isOpen());
        QCOMPARE(taken.count(), 0);
        subtitle.open();
        list.choose(1);
        list.choose(1);
        list.choose(1);
        QVERIFY(!list.isOpen());
        QCOMPARE(taken.count(), 1);
        QCOMPARE(subtitle.selected(), QUrl::fromLocalFile(root.filePath(QStringLiteral("usb/Films/first.srt"))));

        FilePicker folder;
        folder.setProperty("mode", FilePicker::Folder);
        folder.open();
        QCOMPARE(shown().first(), QStringLiteral("take:Use this folder"));
        list.choose(0);
        QCOMPARE(folder.selected(), QUrl::fromLocalFile(root.filePath(QStringLiteral("usb/Films"))));

        // The picker goes away with its page: the list too. A drive taken
        // out: back at the drives.
        QVERIFY(QDir(root.filePath(QStringLiteral("usb"))).removeRecursively());
        {
            FilePicker save;
            save.setProperty("mode", FilePicker::SaveFile);
            save.setProperty("defaultSuffix", QStringLiteral("json"));
            save.open();
            QCOMPARE(list.folder(), QString());
            list.choose(0);
            QCOMPARE(shown().first(), QStringLiteral("take:Save here"));
            QVERIFY(list.rows().first().toMap().value(QStringLiteral("detail")).toString().endsWith(QStringLiteral(".json")));
        }
        QVERIFY(!list.isOpen());
    }

    // The gamepad maps Tomer picked (2026-12-13), held repeats, and the
    // sticks and triggers as buttons.
    void gamepadMaps()
    {
        using R = InputRouter;
        QCOMPARE(R::actionFor(QStringLiteral("browse"), R::A), QStringLiteral("select"));
        QCOMPARE(R::actionFor(QStringLiteral("browse"), R::B), QStringLiteral("back"));
        QCOMPARE(R::actionFor(QStringLiteral("browse"), R::LB), QStringLiteral("prevPage"));
        QCOMPARE(R::actionFor(QStringLiteral("browse"), R::RB), QStringLiteral("nextPage"));
        QCOMPARE(R::actionFor(QStringLiteral("browse"), R::LT), QStringLiteral("pageUp"));
        QCOMPARE(R::actionFor(QStringLiteral("browse"), R::RT), QStringLiteral("pageDown"));
        QCOMPARE(R::actionFor(QStringLiteral("browse"), R::Y), QStringLiteral("search"));
        QCOMPARE(R::actionFor(QStringLiteral("browse"), R::Menu), QStringLiteral("menu"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::A), QStringLiteral("playPause"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::X), QStringLiteral("audioSubtitles"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::Left), QStringLiteral("barLeft"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::Right), QStringLiteral("barRight"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::Up), QStringLiteral("barUp"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::Down), QStringLiteral("barDown"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::RT), QStringLiteral("jumpForward"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::LB), QStringLiteral("prevChapter"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::View), QStringLiteral("volume"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::Menu), QStringLiteral("playerSettings"));
        QCOMPARE(R::actionFor(QStringLiteral("player"), R::RightStick), QStringLiteral("stats"));
        QVERIFY(R::actionFor(QStringLiteral("player"), R::Y).isEmpty());
        QVERIFY(R::repeats(R::Down) && R::repeats(R::LT) && !R::repeats(R::A));

        R router;
        router.setContext(QStringLiteral("player"));
        QSignalSpy actions(&router, &R::action);
        // A press fires once; a held direction repeats until let go.
        router.press(R::A, true);
        router.press(R::A, false);
        QCOMPARE(actions.size(), 1);
        QCOMPARE(actions.at(0).at(0).toString(), QStringLiteral("playPause"));
        actions.clear();
        router.press(R::Right, true);
        QTRY_VERIFY(actions.size() >= 3);
        router.press(R::Right, false);
        const qsizetype held = actions.size();
        QCOMPARE(actions.at(0).at(1).toInt(), 0);
        QVERIFY(actions.last().at(1).toInt() > 0);
        QTest::qWait(300);
        QCOMPARE(actions.size(), held);
        actions.clear();
        // The left stick is the D-pad (Tomer, 2026-12-14): past 0.55 is a
        // press, back under 0.35 a release, nothing in between.
        router.axis(R::LeftX, 0.6);
        QCOMPARE(actions.size(), 1);
        QCOMPARE(actions.at(0).at(0).toString(), QStringLiteral("barRight"));
        router.axis(R::LeftX, 0.45);
        router.axis(R::LeftX, 0.1);
        QCOMPARE(actions.size(), 1);
        router.axis(R::LeftY, -0.7);
        QCOMPARE(actions.last().at(0).toString(), QStringLiteral("barUp"));
        router.axis(R::LeftY, 0);
        actions.clear();
        // The right stick: sideways jumps the time, up and down the volume;
        // one step per push, then on while held, and no flicker at the line.
        router.axis(R::RightX, 0.6);
        QCOMPARE(actions.size(), 1);
        QCOMPARE(actions.at(0).at(0).toString(), QStringLiteral("seekForward"));
        router.axis(R::RightX, 0.45);
        QCOMPARE(actions.size(), 1);
        QTRY_VERIFY(actions.size() >= 2);   // held: on every 300 ms
        QCOMPARE(actions.last().at(0).toString(), QStringLiteral("seekForward"));
        QVERIFY(actions.last().at(1).toInt() > 0);
        router.axis(R::RightX, 0.1);
        const qsizetype afterJumps = actions.size();
        QTest::qWait(400);
        QCOMPARE(actions.size(), afterJumps);
        router.axis(R::RightX, -0.7);
        QCOMPARE(actions.last().at(0).toString(), QStringLiteral("seekBack"));
        router.axis(R::RightX, 0);
        router.axis(R::RightY, -0.8);
        QCOMPARE(actions.last().at(0).toString(), QStringLiteral("volumeUp"));
        router.axis(R::RightY, 0.8);
        QCOMPARE(actions.last().at(0).toString(), QStringLiteral("volumeDown"));
        router.axis(R::RightY, 0);
        actions.clear();
        // In the pages the right stick does nothing.
        router.setContext(QStringLiteral("browse"));
        router.axis(R::RightX, 0.9);
        router.axis(R::RightX, 0);
        QVERIFY(actions.isEmpty());
        router.setContext(QStringLiteral("player"));
        // A trigger past half way: the minute jump.
        router.axis(R::TriggerLeft, 0.8);
        QCOMPARE(actions.last().at(0).toString(), QStringLiteral("jumpBack"));
        router.axis(R::TriggerLeft, 0);
        // A gamepad plugged in shows; the player never turns focus mode on.
        QSignalSpy pads(&router, &R::gamepadsChanged);
        router.setGamepads(1, QStringLiteral("Pad"));
        QVERIFY(router.gamepadConnected());
        QCOMPARE(pads.size(), 1);
        QVERIFY(!router.focusMode());
    }

    void initTestCase()
    {
        QCoreApplication::setApplicationName(QStringLiteral("tst_app"));
        QCoreApplication::setOrganizationDomain(QStringLiteral("example.org"));
        // Old settings are read from QSettings: keep them in a test folder.
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    }

    void init()
    {
        QSettings().clear();
        m_root = std::make_unique<QTemporaryDir>();
        QVERIFY(m_root->isValid());
    }

    // A list that gains a page, or whose row finished loading, changes in
    // place: the views keep their delegates and posters.
    void keyedListChangesInPlace()
    {
        KeyedListModel model;
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserts(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removes(&model, &QAbstractItemModel::rowsRemoved);
        QSignalSpy changes(&model, &QAbstractItemModel::dataChanged);
        const auto entry = [](const char* key, const char* name) {
            return QVariantMap{{"key", QString::fromLatin1(key)}, {"name", QString::fromLatin1(name)}};
        };

        model.setValues({entry("a", "A"), entry("b", "B")});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(inserts.size(), 1);

        model.setValues({entry("a", "A"), entry("b", "B, loaded"), entry("c", "C")});
        QCOMPARE(inserts.size(), 2);
        QCOMPARE(changes.size(), 1);
        QCOMPARE(model.data(model.index(1), KeyedListModel::kEntryRole).toMap().value("name").toString(),
                 QStringLiteral("B, loaded"));

        model.setValues({entry("a", "A")});
        QCOMPARE(removes.size(), 1);
        QCOMPARE(resets.size(), 0);

        // Another list altogether.
        model.setValues({entry("x", "X")});
        QCOMPARE(resets.size(), 1);
        QCOMPARE(model.rowCount(), 1);
    }

    void freshInstallGetsDefaults()
    {
        Run run(m_root->path());
        QVERIFY(run.core.storage().isOpen());
        // WikiMaze and Public Domain Movies come installed.
        QCOMPARE(addonUrls(run.core.addons()), defaultUrls());
        QVERIFY(run.core.localFiles().folders().isEmpty());
        QVERIFY(run.core.session().hardwareDecoding());
        QCOMPARE(run.core.session().subtitleScale(), 1.0);
        QVERIFY(run.core.storage().setting(QString::fromLatin1(PlayerApplication::kImportedOldSettings)).toBool());
        QVERIFY(run.core.storage().addons().has_value());
    }

    // Until the person answers the first-run screen, nothing optional is on.
    void nothingIsContactedBeforeTheAnswer()
    {
        Run run(m_root->path());
        const Preferences& p = run.core.preferences();
        QVERIFY(!p.privacyChosen());
        QVERIFY(!p.useCatalogAddon() && !p.useDht() && !p.usePublicTrackers() && !p.usePortMapping());
        const BrokerSettings s = run.core.brokerSettings();
        QVERIFY(!s.dht && !s.localDiscovery && !s.portMapping && !s.publicTrackers);
        QVERIFY(!s.torrents && !s.upload);
        // Installed, but not asked for anything yet: no refresh, no requests.
        QCOMPARE(addonUrls(run.core.addons()), defaultUrls());
        QCOMPARE(run.core.addons().fetcher().inFlight(), 0);
    }

    // Torrents and uploading are their own answers, off unless given.
    void torrentsAndUploadsAreAskedForAndKept()
    {
        {
            Run run(m_root->path());
            Preferences& p = run.core.preferences();
            p.choosePrivacy(false, false, false, false);
            QVERIFY(!run.core.brokerSettings().torrents && !run.core.brokerSettings().upload);
            p.choosePrivacy(false, false, false, false, true, false);
            QVERIFY(run.core.brokerSettings().torrents && !run.core.brokerSettings().upload);
            p.setAllowUploads(true);
            QVERIFY(run.core.brokerSettings().upload);
        }
        Run run(m_root->path());
        QVERIFY(run.core.preferences().useTorrents() && run.core.preferences().allowUploads());
    }

    // The look (Settings > Appearance) is kept, and only known modes and
    // #rrggbb colours are taken.
    void theLookIsKept()
    {
        {
            Run run(m_root->path());
            Preferences& p = run.core.preferences();
            QCOMPARE(p.colorMode(), QStringLiteral("dark"));
            QSignalSpy changed(&p, &Preferences::themeChanged);
            p.setColorMode(QStringLiteral("bright"));
            p.setColorMode(QStringLiteral("neon"));   // not a mode
            QCOMPARE(p.colorMode(), QStringLiteral("bright"));
            p.setColorEdits({{QStringLiteral("bright"), QVariantMap{{QStringLiteral("accent"), QStringLiteral("#AA3300")},
                                                                     {QStringLiteral("text"), QStringLiteral("red")}}},
                             {QStringLiteral("neon"), QVariantMap{{QStringLiteral("accent"), QStringLiteral("#000000")}}}});
            QCOMPARE(changed.count(), 2);
            QVERIFY(p.showUpscalerBadge());
            p.setShowUpscalerBadge(false);
            QVERIFY(p.screenshots());   // on until switched off in Settings > Misc
            p.setScreenshots(false);
            QVERIFY(p.vibration());   // on until switched off in Settings > Misc (Android)
            p.setVibration(false);
            // Off on a TV box until switched on.
            QVERIFY(!p.tvAnimations() && !p.tvPosterEffects() && !p.tvUpscaling());
            p.setTvUpscaling(true);
        }
        Run run(m_root->path());
        const Preferences& p = run.core.preferences();
        QCOMPARE(p.colorMode(), QStringLiteral("bright"));
        const QVariantMap expected{{QStringLiteral("bright"), QVariantMap{{QStringLiteral("accent"), QStringLiteral("#aa3300")}}}};
        QCOMPARE(p.colorEdits(), expected);
        QVERIFY(!p.showUpscalerBadge());
        QVERIFY(!p.screenshots());
        QVERIFY(!p.vibration());
        QVERIFY(!p.tvAnimations() && !p.tvPosterEffects() && p.tvUpscaling());
    }

    // Subtitle languages: WikiMaze's 11 at first; a choice is kept, none
    // ticked stays none, and unknown codes are dropped. Find streams
    // automatically is off until switched on.
    void subtitleLanguagesAndFindStreamsAreKept()
    {
        {
            Run run(m_root->path());
            Preferences& p = run.core.preferences();
            QCOMPARE(p.subtitleLanguages(), (QStringList{"eng", "ara", "fre", "ger", "heb", "ita", "jpn", "pol", "por", "rus", "spa"}));
            QCOMPARE(p.subtitleLanguageChoices().first().toMap().value("code").toString(), QStringLiteral("eng"));
            p.setSubtitleLanguage(QStringLiteral("eng"), false);
            p.setSubtitleLanguage(QStringLiteral("cze"), true);
            p.setSubtitleLanguage(QStringLiteral("xxx"), true);
            QVERIFY(!p.findStreamsAutomatically());
            p.setFindStreamsAutomatically(true);
            QVERIFY(p.nativeVideo());
            p.setNativeVideo(false);
            QVERIFY(p.nativeVideoRestartNeeded());
        }
        {
            Run run(m_root->path());
            Preferences& p = run.core.preferences();
            QCOMPARE(p.subtitleLanguages(), (QStringList{"ara", "cze", "fre", "ger", "heb", "ita", "jpn", "pol", "por", "rus", "spa"}));
            QVERIFY(p.findStreamsAutomatically());
            QVERIFY(!p.nativeVideo());
            QVERIFY(!p.nativeVideoRestartNeeded());
            p.setSubtitleLanguages({});
        }
        Run run(m_root->path());
        QCOMPARE(run.core.preferences().subtitleLanguages(), QStringList());
    }

    // The Custom colors go to a file and come back; a file that is not one
    // (or lacks a color) changes nothing.
    void colorsFileRoundTrip()
    {
        Run run(m_root->path());
        Preferences& p = run.core.preferences();
        QTemporaryDir dir;
        const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("mine.json")));
        const QVariantMap colors{{QStringLiteral("accent"), QStringLiteral("#7aa2f7")}, {QStringLiteral("canvas"), QStringLiteral("#11151d")},
                                 {QStringLiteral("panel"), QStringLiteral("#1a2030")}, {QStringLiteral("text"), QStringLiteral("#E4E9F2")}};
        QCOMPARE(p.exportColors(file, QStringLiteral("Night owl"), colors), QString());
        QVERIFY(!p.exportColors(file, QString(), {{QStringLiteral("accent"), QStringLiteral("#ffffff")}}).isEmpty());
        QVERIFY(!p.exportColors(QUrl(QStringLiteral("https://example.com/x.json")), QString(), colors).isEmpty());
        p.setColorMode(QStringLiteral("dark"));
        QCOMPARE(p.importColors(file), QString());
        QCOMPARE(p.colorMode(), QStringLiteral("custom"));
        QCOMPARE(p.colorEdits().value(QStringLiteral("custom")).toMap().value(QStringLiteral("text")).toString(), QStringLiteral("#e4e9f2"));
        // The import is saved under the name in the file.
        QCOMPARE(p.savedPalettes().size(), 1);
        QCOMPARE(p.savedPalettes().value(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Night owl"));
        // Saving by the same name replaces it; a blank name is refused.
        QCOMPARE(p.savePalette(QStringLiteral(" night  OWL "), colors), QString());
        QCOMPARE(p.savedPalettes().size(), 1);
        QVERIFY(!p.savePalette(QStringLiteral("   "), colors).isEmpty());
        QCOMPARE(p.savePalette(QStringLiteral("Second"), colors), QString());
        p.removePalette(QStringLiteral("Second"));
        QCOMPARE(p.savedPalettes().size(), 1);
        QCOMPARE(p.playerHalo(), QStringLiteral("full"));
        p.setPlayerHalo(QStringLiteral("half"));
        QCOMPARE(p.playerHalo(), QStringLiteral("half"));
        p.setPlayerHalo(QStringLiteral("loud"));   // not a level
        QCOMPARE(p.playerHalo(), QStringLiteral("half"));
        QCOMPARE(p.interfaceSize(), QStringLiteral("auto"));
        p.setInterfaceSize(QStringLiteral("130"));
        QCOMPARE(p.interfaceSize(), QStringLiteral("130"));
        p.setInterfaceSize(QStringLiteral("999"));   // not a size
        QCOMPARE(p.interfaceSize(), QStringLiteral("130"));
        p.setInterfaceSize(QStringLiteral("tv"));
        QCOMPARE(p.interfaceSize(), QStringLiteral("tv"));
        p.setInterfaceSize(QStringLiteral("250"));
        QCOMPARE(p.interfaceSize(), QStringLiteral("250"));
        p.setInterfaceSize(QStringLiteral("auto"));

        QFile other(dir.filePath(QStringLiteral("other.json")));
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write("{\"accent\": \"#000000\", \"canvas\": \"#000000\", \"panel\": \"#000000\", \"text\": \"#000000\"}");
        other.close();
        QVERIFY(!p.importColors(QUrl::fromLocalFile(other.fileName())).isEmpty());
        QCOMPARE(p.colorEdits().value(QStringLiteral("custom")).toMap().value(QStringLiteral("accent")).toString(), QStringLiteral("#7aa2f7"));
    }

    // A torrent while torrents are off never reaches the player.
    // How each kind of source reaches a Cast device: a plain web link as it
    // is; a link with a login or headers, a local file, an archive through
    // this app; what can't go there says why.
    void castMediaForEachKind()
    {
        Run run(m_root->path());
        Casting& cast = run.core.casting();
        const auto plain = cast.mediaFor(PlayableSource::fromUrl(QUrl("https://cdn.example/a/film.mp4?sig=1"), "Film"));
        QVERIFY(plain.error.isEmpty());
        QCOMPARE(plain.direct, QUrl("https://cdn.example/a/film.mp4?sig=1"));

        PlayableSource withHeaders = PlayableSource::fromUrl(QUrl("https://cdn.example/a/b/index.m3u8"), "Live");
        withHeaders.headers.insert("Referer", "https://site.example/");
        const auto relayed = cast.mediaFor(withHeaders);
        QVERIFY(relayed.error.isEmpty());
        QVERIFY(relayed.direct.isEmpty());  // the header stays here
        QVERIFY(relayed.openTree);
        QCOMPARE(relayed.treeFirst, QStringLiteral("index.m3u8"));
        // Only below the link's own folder.
        QVERIFY(!relayed.openTree("../../secret"));
        QVERIFY(!relayed.openTree("%2e%2e/x"));
        QVERIFY(!relayed.openTree(".."));
        QVERIFY(!relayed.openTree("//elsewhere.example/x"));

        QFile video(m_root->filePath("clip.mkv"));
        QVERIFY(video.open(QIODevice::WriteOnly));
        video.write(QByteArray(1000, 'x'));
        video.close();
        const auto local = cast.mediaFor(PlayableSource::fromUrl(QUrl::fromLocalFile(video.fileName()), "Clip"));
        QVERIFY(local.error.isEmpty());
        QCOMPARE(local.name, QStringLiteral("clip.mkv"));
        QVERIFY(local.first);
        QCOMPARE(local.first->size(), 1000);

        PlayableSource archive;
        archive.kind = PlayableSource::Kind::Archive;
        archive.url = QUrl("cjpack://0123/");
        QVERIFY(!cast.mediaFor(archive).error.isEmpty());  // no archive reader in this run
        QVERIFY(!cast.active());
    }

    void torrentsOffAreRefusedBeforeThePlayer()
    {
        Run run(m_root->path());
        PlaybackSession& session = run.core.session();
        QSignalSpy errors(&session, &PlaybackSession::errorOccurred);
        const QUrl torrent(QStringLiteral("torrent://0123456789abcdef0123456789abcdef01234567"));
        session.open(torrent);
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.first().first().value<PlaybackError>(), PlaybackError::TorrentsOff);
        QVERIFY(!run.target.sent(QStringLiteral("load")));
        QVERIFY(!session.loading());
        // Local files and web links are not affected.
        session.open(QUrl(QStringLiteral("http://127.0.0.1:1/clip.mkv")));
        QVERIFY(run.target.sent(QStringLiteral("load http://127.0.0.1:1/clip.mkv")));
        run.core.preferences().choosePrivacy(false, false, false, false, true, false);
        session.open(torrent);
        QVERIFY(run.target.sent(QStringLiteral("load ") + torrent.toString()));
        QCOMPARE(errors.count(), 1);
    }

    // An answer given before the screen asked about torrents is asked again,
    // starting from the earlier answers; torrents stay off until then.
    void theScreenAsksAgainAfterNewQuestions()
    {
        {
            Run run(m_root->path());
            run.core.preferences().choosePrivacy(true, true, false, false, true, true);
            run.core.storage().setSetting(QStringLiteral("privacy/version"), 1);
        }
        Run run(m_root->path());
        const Preferences& p = run.core.preferences();
        QVERIFY(!p.privacyChosen());
        QVERIFY(!p.useTorrents() && !p.allowUploads() && !p.useDht());
        QCOMPARE(p.earlierChoices().value(QStringLiteral("catalogAddon")).toBool(), true);
        QCOMPARE(p.earlierChoices().value(QStringLiteral("dht")).toBool(), true);
        QCOMPARE(p.earlierChoices().value(QStringLiteral("trackers")).toBool(), false);
    }

    void theAnswerAppliesAtOnceAndIsKept()
    {
        {
            Run run(m_root->path());
            Preferences& p = run.core.preferences();
            QSignalSpy chosen(&p, &Preferences::privacyChanged);
            p.choosePrivacy(true, true, false, true);
            QCOMPARE(chosen.count(), 1);
            QVERIFY(p.privacyChosen());
            QCOMPARE(addonUrls(run.core.addons()), defaultUrls());
            const BrokerSettings s = run.core.brokerSettings();
            QVERIFY(s.dht && s.localDiscovery && s.portMapping);
            QVERIFY(!s.publicTrackers);
            // Both go when the switch goes off, and come back when it is on again.
            p.setUseCatalogAddon(false);
            QVERIFY(run.core.addons().addons().isEmpty());
            p.setUseCatalogAddon(true);
            QCOMPARE(addonUrls(run.core.addons()), defaultUrls());
            p.setUseDht(false);
            QVERIFY(!run.core.brokerSettings().dht && !run.core.brokerSettings().localDiscovery);
            p.setUsePublicTrackers(true);
        }
        // Next run: the answers stand, and nothing asks again.
        Run run(m_root->path());
        const Preferences& p = run.core.preferences();
        QVERIFY(p.privacyChosen());
        QVERIFY(p.useCatalogAddon() && !p.useDht() && p.usePublicTrackers() && p.usePortMapping());
        QCOMPARE(addonUrls(run.core.addons()), defaultUrls());
    }

    void changingOtherChoicesLeavesTheAddonListAlone()
    {
        Run run(m_root->path());
        Preferences& p = run.core.preferences();
        p.choosePrivacy(true, false, false, false);
        run.core.browser().removeAddon(QStringLiteral("community.wikimaze"));
        const QStringList left{QString::fromLatin1(StremioAdapter::kPublicDomainUrl)};
        QCOMPARE(addonUrls(run.core.addons()), left);
        // The person removed WikiMaze on the Add-ons page: no other switch brings it back.
        p.setUseDht(true);
        p.setUsePortMapping(true);
        QCOMPARE(addonUrls(run.core.addons()), left);
    }

    // An install whose earlier answer was no keeps them out while the screen
    // asks again, and after.
    void anEarlierNoKeepsTheDefaultsOut()
    {
        {
            Run run(m_root->path());
            run.core.preferences().choosePrivacy(false, false, false, false);
            QVERIFY(run.core.addons().addons().isEmpty());
            // The screen asks again (it gained a question).
            run.core.storage().setSetting(QStringLiteral("privacy/version"), 1);
        }
        {
            Run run(m_root->path());
            QVERIFY(!run.core.preferences().privacyChosen());
            QVERIFY(run.core.addons().addons().isEmpty());
            run.core.preferences().choosePrivacy(false, false, false, false);
        }
        Run run(m_root->path());
        QVERIFY(run.core.preferences().privacyChosen());
        QVERIFY(run.core.addons().addons().isEmpty());
    }

    // An install that said yes to WikiMaze before 0.3.1 gets Public Domain
    // Movies once. Removed after that, it stays removed, and a removed
    // WikiMaze does not come back with it.
    void publicDomainMoviesJoinsAnEarlierYesOnce()
    {
        const QStringList wikimazeOnly{QString::fromLatin1(StremioAdapter::kDefaultAddonUrl)};
        const QStringList publicDomainOnly{QString::fromLatin1(StremioAdapter::kPublicDomainUrl)};
        {
            Run run(m_root->path());
            run.core.preferences().choosePrivacy(true, false, false, false);
            run.core.browser().removeAddon(QString::fromLatin1(StremioAdapter::kPublicDomainId));
            QCOMPARE(addonUrls(run.core.addons()), wikimazeOnly);
            run.core.storage().setSetting(QStringLiteral("addons/defaultsVersion"), 1);   // as 0.3.0 left it
        }
        {
            Run run(m_root->path());
            QCOMPARE(addonUrls(run.core.addons()), defaultUrls());
            run.core.browser().removeAddon(QString::fromLatin1(StremioAdapter::kPublicDomainId));
        }
        {
            Run run(m_root->path());
            QCOMPARE(addonUrls(run.core.addons()), wikimazeOnly);
            run.core.browser().removeAddon(QString::fromLatin1(StremioAdapter::kDefaultAddonId));
            run.core.addons().installDefaults({QString::fromLatin1(StremioAdapter::kPublicDomainId)});
            run.core.storage().setSetting(QStringLiteral("addons/defaultsVersion"), 1);
        }
        Run run(m_root->path());
        QCOMPARE(addonUrls(run.core.addons()), publicDomainOnly);
    }

    // Cinemeta, the default before WikiMaze, leaves an install once; added
    // again by hand, it stays.
    void cinemetaLeavesOnceOnUpgrade()
    {
        const QJsonObject cinemeta{{"transportUrl", QStringLiteral("https://v3-cinemeta.strem.io/manifest.json")},
                                   {"manifest", QJsonObject{{"id", QString::fromLatin1(StremioAdapter::kCinemetaId)},
                                                            {"version", "3.0.0"},
                                                            {"name", "Cinemeta"},
                                                            {"resources", QJsonArray{"catalog", "meta"}},
                                                            {"types", QJsonArray{"movie", "series"}},
                                                            {"catalogs", QJsonArray{}}}}};
        {
            Run run(m_root->path());
            run.core.preferences().choosePrivacy(true, false, false, false);
            run.core.storage().saveAddons(QJsonArray{cinemeta});
            run.core.storage().setSetting(QStringLiteral("addons/cinemetaRetired"), false);
        }
        {
            Run run(m_root->path());
            // Gone at the first start with WikiMaze as the default.
            QVERIFY(addonUrls(run.core.addons()).isEmpty());
            run.core.addons().restore(QJsonArray{cinemeta});
            run.core.storage().saveAddons(run.core.addons().storedList());
        }
        Run run(m_root->path());
        QCOMPARE(addonUrls(run.core.addons()), QStringList{QStringLiteral("https://v3-cinemeta.strem.io/manifest.json")});
    }

    void playbackSettingsAreKept()
    {
        {
            Run run(m_root->path());
            PlaybackSession& s = run.core.session();
            s.setHardwareDecoding(false);
            SubtitleStyle style;
            style.font = QStringLiteral("Arial");
            style.color = QStringLiteral("#FFFF00");
            style.outline = 1.5;
            style.background = 40;
            style.restyleAll = true;
            s.setSubtitleStyle(style);
            s.setSubtitleScale(1.4);
            s.setScreenFit(QStringLiteral("stretch"));
            QVERIFY(!run.core.preferences().autoNextEpisode());   // off until switched on
            run.core.preferences().setAutoNextEpisode(true);
        }
        Run run(m_root->path());
        const PlaybackSession& s = run.core.session();
        QCOMPARE(s.screenFit(), QStringLiteral("stretch"));
        QVERIFY(run.core.preferences().autoNextEpisode());
        QVERIFY(!s.hardwareDecoding());
        QCOMPARE(s.subtitleStyle().font, QStringLiteral("Arial"));
        QCOMPARE(s.subtitleStyle().color, QStringLiteral("#FFFF00"));
        QCOMPARE(s.subtitleStyle().outline, 1.5);
        QCOMPARE(s.subtitleStyle().background, 40);
        QVERIFY(s.subtitleStyle().restyleAll);
        QCOMPARE(s.subtitleScale(), 1.4);
        // And the target was told at start.
        QVERIFY(run.target.sent(QStringLiteral("subtitleStyle Arial")));
    }

    void addonsAndFoldersAreKept()
    {
        QTemporaryDir videos;
        {
            Run run(m_root->path());
            run.core.preferences().choosePrivacy(true, false, false, false);
            QCOMPARE(run.core.addons().addons().size(), 2);
            run.core.browser().removeAddon(QStringLiteral("community.wikimaze"));
            run.core.browser().removeAddon(QString::fromLatin1(StremioAdapter::kPublicDomainId));
            QVERIFY(run.core.addons().addons().isEmpty());
            QVERIFY(run.core.browser().addFolder(QUrl::fromLocalFile(videos.path())));
        }
        Run run(m_root->path());
        // Removing the last add-on is kept: no default comes back.
        QVERIFY(run.core.addons().addons().isEmpty());
        QCOMPARE(run.core.localFiles().folders().size(), 1);
        QCOMPARE(QDir(run.core.localFiles().folders().first()), QDir(videos.path()));
    }

    void importReloadsAddonsAndFolders()
    {
        QTemporaryDir videos;
        QByteArray exported;
        {
            Run run(m_root->path());
            run.core.preferences().choosePrivacy(true, false, false, false);
            QJsonArray list = run.core.addons().storedList();
            list.append(QJsonObject{{"transportUrl", QStringLiteral("https://extra.example.com/manifest.json")},
                                    {"manifest", QJsonObject{{"id", "org.example.extra"},
                                                             {"version", "1.0.0"},
                                                             {"name", "Extra"},
                                                             {"resources", QJsonArray{"stream"}},
                                                             {"types", QJsonArray{"movie"}},
                                                             {"catalogs", QJsonArray{}}}}});
            run.core.addons().restore(list);
            QVERIFY(run.core.browser().addFolder(QUrl::fromLocalFile(videos.path())));
            exported = run.core.storage().exportJson();
        }
        m_root = std::make_unique<QTemporaryDir>();
        Run run(m_root->path());
        QCOMPARE(addonUrls(run.core.addons()), defaultUrls());
        QSignalSpy addons(&run.core.addons(), &StremioAdapter::addonsChanged);
        QSignalSpy folders(&run.core.localFiles(), &LocalLibrary::foldersChanged);
        QCOMPARE(run.core.storage().importJson(exported, LibraryDatabase::ImportExtras::Include), QString());
        QVERIFY(addons.count() > 0);
        QVERIFY(folders.count() > 0);
        // The export's extra add-on joins the defaults; this install has not
        // answered, so they stay while its switch is on, and go with a no.
        QCOMPARE(addonUrls(run.core.addons()), defaultUrls() << QStringLiteral("https://extra.example.com/manifest.json"));
        QCOMPARE(run.core.localFiles().folders().size(), 1);
        run.core.preferences().choosePrivacy(false, false, false, false);
        QCOMPARE(addonUrls(run.core.addons()), QStringList{QStringLiteral("https://extra.example.com/manifest.json")});
    }

    void oldSettingsAreCopiedOnce()
    {
        {
            QSettings old;
            old.setValue(QStringLiteral("playback/hwdec"), QStringLiteral("false"));
            old.setValue(QStringLiteral("torrents/inMemory"), QStringLiteral("false"));
            old.setValue(QStringLiteral("torrents/diskCacheGB"), QStringLiteral("25"));
        }
        const QString data = QDir(m_root->path()).filePath(QStringLiteral("data"));
        QVERIFY(QDir().mkpath(data));
        const QJsonObject oldAddon{{"transportUrl", QStringLiteral("https://example.com/old/manifest.json")},
                                   {"manifest", QJsonObject{{"id", "org.example.old"},
                                                            {"version", "1.0.0"},
                                                            {"name", "Old"},
                                                            {"resources", QJsonArray{"stream"}},
                                                            {"types", QJsonArray{"movie"}},
                                                            {"catalogs", QJsonArray{}}}}};
        writeFile(QDir(data).filePath(QStringLiteral("addons.json")),
                  QJsonDocument(QJsonObject{{"addons", QJsonArray{oldAddon}}}).toJson());
        writeFile(QDir(data).filePath(QStringLiteral("local-folders.json")),
                  QJsonDocument(QJsonObject{{"folders", QJsonArray{m_root->path()}}}).toJson());

        {
            Run run(m_root->path());
            QVERIFY(!run.core.session().hardwareDecoding());
            QVERIFY(!run.core.preferences().torrentsInMemory());
            QCOMPARE(run.core.preferences().diskCacheGB(), 25);
            QVERIFY(!run.core.brokerSettings().memoryOnly);
            // The old add-on, then the defaults (no answer yet: their switch is on).
            QCOMPARE(run.core.addons().addons().size(), 3);
            QCOMPARE(run.core.addons().addons().first().manifest.id, QStringLiteral("org.example.old"));
            QCOMPARE(run.core.localFiles().folders(), QStringList{m_root->path()});
            run.core.session().setHardwareDecoding(true);
        }
        // Copied once: the old value does not come back over the new one.
        Run run(m_root->path());
        QVERIFY(run.core.session().hardwareDecoding());
    }

    // Intel VSR's compatibility mode is on on a fresh install and a choice to
    // turn it off is kept between runs.
    void intelVsrCompatibilityIsKept()
    {
        {
            Run run(m_root->path());
            QVERIFY(run.core.session().intelVsrCopyback());
            run.core.session().setIntelVsrCopyback(false);
        }
        {
            Run run(m_root->path());
            QVERIFY(!run.core.session().intelVsrCopyback());
            run.core.session().setIntelVsrCopyback(true);
        }
        Run run(m_root->path());
        QVERIFY(run.core.session().intelVsrCopyback());
    }

    void preferencesApplyNextRun()
    {
        {
            Run run(m_root->path());
            Preferences& p = run.core.preferences();
            QVERIFY(!p.torrentsInMemory());  // disk is the default
            QVERIFY(!p.restartNeeded());
            QSignalSpy changed(&p, &Preferences::changed);
            p.setTorrentsInMemory(true);
            p.setDiskCacheGB(3);
            p.setMemoryCapMB(512);
            QVERIFY(changed.count() >= 3);
            QVERIFY(p.restartNeeded());
            // The engine keeps what it started with.
            QVERIFY(!run.core.brokerSettings().memoryOnly);
            p.setCacheFolder(QUrl::fromLocalFile(m_root->path()));
            QVERIFY(p.customCacheFolder());
            // Torrents go in a folder of their own inside the one picked.
            QCOMPARE(QDir(p.cacheFolder()), QDir(m_root->path() + QStringLiteral("/Corporal Jackie torrents")));
        }
        Run run(m_root->path());
        const Preferences& p = run.core.preferences();
        QVERIFY(!p.restartNeeded());
        const BrokerSettings s = run.core.brokerSettings();
        QVERIFY(s.memoryOnly);
        QCOMPARE(s.cacheCapBytes, qint64(3) * 1024 * 1024 * 1024);
        QCOMPARE(s.memoryCapBytes, qint64(512) * 1024 * 1024);
        QCOMPARE(QDir(s.cacheDir), QDir(m_root->path() + QStringLiteral("/Corporal Jackie torrents")));
        run.core.preferences().resetCacheFolder();
        QVERIFY(!run.core.preferences().customCacheFolder());
    }

    void ramOnlyDefaultMovesToDiskOnce()
    {
        // An install from before disk became the default saved RAM only.
        {
            Run run(m_root->path());
            run.core.storage().setSetting(QStringLiteral("torrents/defaultsVersion"), 1);
            run.core.storage().setSetting(QStringLiteral("torrents/inMemory"), true);
        }
        {
            Run run(m_root->path());
            QVERIFY(!run.core.preferences().torrentsInMemory());
            QVERIFY(!run.core.brokerSettings().memoryOnly);
            run.core.preferences().setTorrentsInMemory(true);
        }
        // Moved once: a later choice of RAM only stays.
        Run run(m_root->path());
        QVERIFY(run.core.preferences().torrentsInMemory());
    }

    void preferencesClampValues()
    {
        Run run(m_root->path());
        Preferences& p = run.core.preferences();
        p.setMemoryCapMB(1);
        QCOMPARE(p.memoryCapMB(), 256);
        p.setDiskCacheGB(-5);
        QCOMPARE(p.diskCacheGB(), 1);
        p.setDiskCacheGB(5000);
        QCOMPARE(p.diskCacheGB(), 1000);
    }

    void cachesMeasureAndClear()
    {
        Run run(m_root->path());
        Caches& caches = run.core.caches();
        QCOMPARE(caches.imageCacheMB(), Caches::kDefaultImageCacheMB);
        caches.setImageCacheMB(100);
        QCOMPARE(caches.imageCacheMB(), 100);

        // Something in the image cache folder, as the HTTP cache would leave it.
        const QString images = QDir(m_root->path()).filePath(QStringLiteral("cache/images/data8"));
        QVERIFY(QDir().mkpath(images));
        writeFile(QDir(images).filePath(QStringLiteral("x.d")), QByteArray(3 * 1024 * 1024, 'x'));

        QSignalSpy usage(&caches, &Caches::usageChanged);
        caches.measure();
        QTRY_VERIFY(!caches.busy());
        QCOMPARE(caches.imageCacheUsed(), QStringLiteral("3 MB"));

        caches.clearImages();
        QTRY_VERIFY(!caches.busy());
        QTRY_VERIFY(!QFile::exists(QDir(images).filePath(QStringLiteral("x.d"))));
        caches.measure();
        QTRY_VERIFY(!caches.busy());
        QCOMPARE(caches.imageCacheUsed(), QStringLiteral("under 1 MB"));
    }

    void cacheSizeIsKept()
    {
        {
            Run run(m_root->path());
            run.core.caches().setImageCacheMB(80);
        }
        Run run(m_root->path());
        QCOMPARE(run.core.caches().imageCacheMB(), 80);
    }

    void describeSizes()
    {
        QCOMPARE(Caches::describe(0), QStringLiteral("under 1 MB"));
        QCOMPARE(Caches::describe(5LL * 1024 * 1024), QStringLiteral("5 MB"));
        QCOMPARE(Caches::describe(5LL * 1024 * 1024 * 1024), QStringLiteral("5.0 GB"));
    }

    // A second copy of the app hands its link to the one running, which
    // opens it once the first-run question is answered.
    // The other copy is another process; here it is another thread, so this
    // one keeps answering (a Windows pipe write waits for the reader).
    static bool handOffWhileListening(const QString& name, const QStringList& links)
    {
        auto sent = std::async(std::launch::async, [name, links] { return LinkInbox::handOff(name, links); });
        while (sent.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
            QTest::qWait(10);
        return sent.get();
    }

    void linksFromAnotherCopyArrive()
    {
        Run run(m_root->path());
        LinkInbox& inbox = run.core.inbox();
        const QString name = LinkInbox::serverName(QDir(m_root->path()).filePath(QStringLiteral("data")));
        QVERIFY(!LinkInbox::handOff(name, {QStringLiteral("magnet:?xt=urn:btih:abc")}, 300));  // none running yet
        QVERIFY(inbox.listen());
        QSignalSpy arrived(&inbox, &LinkInbox::linkArrived);
        QSignalSpy raised(&inbox, &LinkInbox::raiseRequested);

        QVERIFY(handOffWhileListening(name, {QStringLiteral("magnet:?xt=urn:btih:abc")}));
        QTRY_COMPARE(raised.size(), 1);
        QCOMPARE(arrived.size(), 0);  // held: no first-run answer yet

        run.core.preferences().choosePrivacy(false, false, false, false);
        QCOMPARE(arrived.size(), 1);
        QCOMPARE(arrived.at(0).at(0).toString(), QStringLiteral("magnet:?xt=urn:btih:abc"));

        // Starting the app again with nothing to open only brings it forward.
        QVERIFY(handOffWhileListening(name, {}));
        QTRY_COMPARE(raised.size(), 2);
        QVERIFY(handOffWhileListening(name, {QStringLiteral("stremio://example.org/manifest.json"), QStringLiteral(" ")}));
        QTRY_COMPARE(arrived.size(), 2);
        QCOMPARE(arrived.at(1).at(0).toString(), QStringLiteral("stremio://example.org/manifest.json"));
    }

    // Two data folders (a test, a second profile) never share a socket.
    void linkInboxNamesFollowTheDataFolder()
    {
        QVERIFY(LinkInbox::serverName(QStringLiteral("/a")) != LinkInbox::serverName(QStringLiteral("/b")));
        QCOMPARE(LinkInbox::serverName(QStringLiteral("/a")), LinkInbox::serverName(QStringLiteral("/a")));
        QVERIFY(LinkInbox::serverName(QStringLiteral("/a")).startsWith(QStringLiteral("CorporalJackie-")));
    }

    // Start menu shortcut on by default, link handler off; both remembered.
    // On Windows the entries are made in a test folder and a test registry
    // key, and taken away again.
    void desktopEntriesFollowTheSettings()
    {
        QTemporaryDir menu;
        DesktopIntegration::Places places;
        places.startMenuFolder = menu.path();
        places.registryRoot = QStringLiteral("HKEY_CURRENT_USER\\Software\\CorporalJackieTests");
        places.userChoiceRoot = QStringLiteral("HKEY_CURRENT_USER\\Software\\CorporalJackieTests\\UrlAssociations");
        places.target = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        {
            Run run(m_root->path());
            DesktopIntegration desktop(run.core.storage(), places);
            QVERIFY(desktop.startMenuShortcut());
            QVERIFY(!desktop.openLinks());
            desktop.applyAtStart();
#ifdef Q_OS_WIN
            QVERIFY(desktop.available());
            QVERIFY(QFileInfo(desktop.shortcutPath()).isShortcut());
            QCOMPARE(QDir::toNativeSeparators(QFileInfo(desktop.shortcutPath()).symLinkTarget()), places.target);
            QVERIFY(!desktop.linksRegistered());

            desktop.setOpenLinks(true);
            QVERIFY(desktop.linksRegistered());
            QSettings magnet(places.registryRoot + QStringLiteral("\\Classes\\magnet"), QSettings::NativeFormat);
            QVERIFY(magnet.value(QStringLiteral("shell/open/command/Default")).toString().contains(places.target));
            QVERIFY(!desktop.linksNeedWindowsChoice());
            QSettings choice(places.userChoiceRoot + QStringLiteral("\\magnet\\UserChoice"), QSettings::NativeFormat);
            choice.setValue(QStringLiteral("ProgId"), QStringLiteral("qBittorrent.magnet"));
            choice.sync();
            QVERIFY(desktop.linksNeedWindowsChoice());

            desktop.setStartMenuShortcut(false);
            QVERIFY(!QFile::exists(desktop.shortcutPath()));
#else
            QVERIFY(!desktop.available());
            QVERIFY(!QFile::exists(desktop.shortcutPath()));  // nothing outside Windows
            desktop.setStartMenuShortcut(false);
            desktop.setOpenLinks(true);
#endif
            run.core.storage().flush();
        }
        Run run(m_root->path());
        DesktopIntegration desktop(run.core.storage(), places);
        QVERIFY(!desktop.startMenuShortcut());
        QVERIFY(desktop.openLinks());
        desktop.setOpenLinks(false);
#ifdef Q_OS_WIN
        QVERIFY(!desktop.linksRegistered());
        QSettings magnet(places.registryRoot + QStringLiteral("\\Classes\\magnet"), QSettings::NativeFormat);
        QVERIFY(magnet.value(QStringLiteral("shell/open/command/Default")).toString().isEmpty());
        QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\CorporalJackieTests"), QSettings::NativeFormat).remove(QString());
#endif
    }

private:
    QTemporaryDir m_settingsDir;
    std::unique_ptr<QTemporaryDir> m_root;
};

QTEST_GUILESS_MAIN(TestApp)
#include "tst_app.moc"
