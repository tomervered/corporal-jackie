// The window as the app shows it, against the fake player and a fake add-on:
// every page opens, the keys do what the shortcut list says, and nothing in
// QML warns along the way (a warning is a broken binding or a missing name).
// Over the video, playback keys go to the player's own bindings.
//
// Set CJ_UI_SHOTS to a folder to save a picture of each page there.

#include "PlayerApplication.h"
#include "LinkInbox.h"
#include "CatalogBrowser.h"
#include "ExternalPlayer.h"
#include "Downloads.h"
#include "FakeHttpServer.h"
#include "FakeTarget.h"
#include "InputRouter.h"
#include "MirrorCheck.h"
#include "AddonStore.h"
#include "ReleaseCalendar.h"
#include "FileList.h"
#include "FilePicker.h"
#include "KeyedListModel.h"
#include "Library.h"
#include "Preferences.h"
#include "PlaybackSession.h"
#include "LibraryDatabase.h"
#include "StremioAdapter.h"
#include "TorrentTransport.h"

#include <algorithm>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QDateTime>
#include <QClipboard>
#include <QGuiApplication>
#include <QImageReader>
#include <QLocale>
#include <QColor>
#include <QDir>
#include <QJSValue>
#include <QPointer>
#include <QSet>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QPainter>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace cj;
using test::FakeHttpServer;

namespace {

// Stands in for the mpv video item.
class FakeVideoSurface : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(cj::PlaybackSession* playbackSession MEMBER m_session NOTIFY sessionChanged)
    Q_PROPERTY(bool covered MEMBER m_covered)
signals:
    void sessionChanged();

private:
    PlaybackSession* m_session = nullptr;
    bool m_covered = false;
};

QByteArray manifest()
{
    return R"({"id":"org.example.films","version":"1.0.0","name":"Films","types":["movie","series"],"idPrefixes":["tt"],
               "resources":["catalog","meta","stream"],"behaviorHints":{"configurable":true},
               "catalogs":[{"type":"movie","id":"top","name":"Top",
                            "extra":[{"name":"search"},{"name":"skip"},{"name":"genre","options":["Drama","Comedy"]}]}]})";
}

} // namespace

class TestUi : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // No real gamepads here: the tests press the buttons themselves.
        qputenv("CJ_NO_GAMEPAD", "1");
        // As on a Windows set to Hebrew: the app must still read left to right.
        QLocale::setDefault(QLocale(QLocale::Hebrew, QLocale::Israel));
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        PlayerApplication::useLeftToRight();

        // No GPU needed, and pictures can be taken of the window.
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
        qmlRegisterType<FakeVideoSurface>("CorporalJackie.Player", 1, 0, "VideoSurface");
        qmlRegisterType<KeyedListModel>("CorporalJackie.Player", 1, 0, "KeyedList");
        qmlRegisterType<FilePicker>("CorporalJackie.Player", 1, 0, "FilePicker");
        qmlRegisterUncreatableType<PlaybackSession>("CorporalJackie.Player", 1, 0, "Session", QStringLiteral("Use the app's session"));
        qmlRegisterUncreatableMetaObject(cj::staticMetaObject, "CorporalJackie.Player", 1, 0, "Playback",
                                         QStringLiteral("Enums only"));

        m_server.setJson("/films/manifest.json", manifest());
        m_server.setJson("/films/catalog/movie/top.json",
                         R"({"metas":[{"id":"tt1","type":"movie","name":"First Film","releaseInfo":"2001"},
                                      {"id":"tt2","type":"movie","name":"Second Film"}]})");
        m_server.setJson("/films/catalog/movie/top/search=second.json",
                         R"({"metas":[{"id":"tt2","type":"movie","name":"Second Film"}]})");
        m_server.setJson("/films/catalog/movie/top/genre=Drama.json",
                         R"({"metas":[{"id":"tt1","type":"movie","name":"First Film"}]})");
        m_server.setJson("/films/meta/movie/tt1.json",
                         R"({"meta":{"id":"tt1","type":"movie","name":"First Film","description":"A film.",
                                     "releaseInfo":"2001","genres":["Drama"],
                                     "cast":["Ann Actor","Bo Actor"],"director":["Dee Rector"],"imdbRating":"7.4"}})");
        m_server.setJson("/films/meta/series/tt9.json",
                         R"({"meta":{"id":"tt9","type":"series","name":"A Show","videos":[
                               {"id":"tt9:1:1","season":1,"episode":1,"title":"Pilot"},
                               {"id":"tt9:1:2","season":1,"episode":2,"title":"Second"}]}})");
        m_server.setJson("/films/stream/series/tt9%3A1%3A1.json",
                         R"({"streams":[{"name":"Films\n1080p","title":"ep1.mkv","url":"http:\/\/127.0.0.1:1\/ep1.mkv","behaviorHints":{"bingeGroup":"films-1080p"}}]})");
        m_server.setJson("/films/stream/series/tt9%3A1%3A2.json",
                         R"({"streams":[{"name":"Films\n1080p","title":"ep2.mkv","url":"http:\/\/127.0.0.1:1\/ep2.mkv","behaviorHints":{"bingeGroup":"films-1080p"}}]})");
        m_server.setJson("/films/stream/movie/tt1.json",
                         R"({"streams":[{"name":"Films\n1080p","title":"first.mkv","url":"http:\/\/127.0.0.1:1\/first.mkv"},
                                        {"name":"Films\n720p","title":"small.mkv\n💾 2 GB","url":"http:\/\/127.0.0.1:1\/small.mkv"}]})");
        // Second Film: more ways to play than a screen holds.
        m_server.setJson("/films/meta/movie/tt2.json",
                         R"({"meta":{"id":"tt2","type":"movie","name":"Second Film","description":"Another film."}})");
        QJsonArray many;
        for (int i = 0; i < 30; ++i)
            many.append(QJsonObject{{"name", i < 15 ? "Films\n1080p" : "Films\n720p"},
                                    {"title", QStringLiteral("second-%1.mkv\n💾 %2 GB").arg(i).arg(40 - i)},
                                    {"url", QStringLiteral("http://127.0.0.1:1/second-%1.mkv").arg(i)}});
        m_server.setJson("/films/stream/movie/tt2.json",
                         QJsonDocument(QJsonObject{{"streams", many}}).toJson(QJsonDocument::Compact));

        // A series with an episode today and a trailer.
        const QString today = QDate::currentDate().toString(Qt::ISODate);
        m_server.setJson("/films/meta/series/tt8.json",
                         QStringLiteral(R"({"meta":{"id":"tt8","type":"series","name":"Weekly","trailers":[{"source":"bbbbbbbbbbb","type":"Trailer"}],
                               "videos":[{"id":"tt8:1:1","season":1,"episode":1,"title":"Tonight","released":"%1"}]}})").arg(today).toUtf8());
        m_server.setJson("/store.json", R"({"addons":[
            {"transportUrl":"https:\/\/films.example\/manifest.json","manifest":{"id":"org.store.films","version":"1.0.0","name":"Open Films",
             "description":"Shorts","types":["movie"],"resources":["catalog","stream"],"catalogs":[]}},
            {"transportUrl":"https:\/\/words.example\/manifest.json","manifest":{"id":"org.store.words","version":"1.0.0","name":"Words",
             "types":["movie"],"resources":["subtitles"],"catalogs":[]}}]})");

        QVERIFY(m_root.isValid());
        m_core = std::make_unique<PlayerApplication>(m_root.filePath(QStringLiteral("data")), m_root.filePath(QStringLiteral("cache")));
        BrokerSettings s = m_core->brokerSettings();
        s.loopbackOnly = true;
        m_torrents = std::make_unique<TorrentTransport>(s);
        m_core->start(&m_target, *m_torrents, false);
        m_core->preferences().setLanguage(QStringLiteral("en"));   // whatever this computer's is

        // Only the fake add-on: the built-in ones would go to the internet.
        QCOMPARE(m_core->addons().addons().size(), 2);
        m_core->addons().uninstallDefaults();
        CatalogBrowser& browser = m_core->browser();
        browser.installAddon(m_server.base() + QStringLiteral("/films/manifest.json"));
        QTRY_COMPARE(browser.addons().size(), 1);

        m_engine = std::make_unique<QQmlApplicationEngine>();
        connect(m_engine.get(), &QQmlEngine::warnings, this, [this](const QList<QQmlError>& errors) {
            for (const QQmlError& e : errors)
                m_warnings << e.toString();
        });
        m_core->exposeTo(m_engine->rootContext());
        m_engine->load(QUrl(QStringLiteral("qrc:/CorporalJackie/Main.qml")));
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_window = qobject_cast<QQuickWindow*>(m_engine->rootObjects().first());
        QVERIFY(m_window);
        // The window fits itself to the screen's free area when made; the
        // offscreen screen is 800 x 600. The tests below expect 1280 x 720,
        // the size the interface is drawn at (Theme.scale 1).
        m_window->resize(1280, 720);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        m_window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_window));
        m_pages = m_window->findChild<QQuickItem*>(QStringLiteral("pages"));
        QVERIFY(m_pages);
        noWarnings();
    }

    void cleanup()
    {
        noWarnings();
        allTextIsPlain();
    }

    // The first run: a screen over everything, switches off, keys and clicks
    // kept from the window below, until the person answers.
    void firstRunAsksBeforeAnything()
    {
        QQuickItem* screen = m_window->findChild<QQuickItem*>(QStringLiteral("privacyScreen"));
        QVERIFY(screen);
        QVERIFY(screen->isVisible());
        QVERIFY(!m_core->preferences().privacyChosen());
        const QList<QQuickItem*> options = screen->findChildren<QQuickItem*>(QStringLiteral("privacyOption"));
        QCOMPARE(options.size(), 4);
        shot("privacy");

        // Keys go nowhere: B would open the pages, P the settings.
        QTest::keyClick(m_window, Qt::Key_P);
        QVERIFY(!m_window->property("settingsVisible").toBool());

        // Nothing was asked of the add-ons while the screen is up.
        QCOMPARE(m_core->addons().fetcher().inFlight(), 0);
        QVERIFY(m_core->browser().homeRows().isEmpty());

        // Play torrents comes first and starts off; uploading is not asked
        // here (Settings only). Finding streams on its own is offered, off.
        QVERIFY(screen->findChild<QQuickItem*>(QStringLiteral("copyrightNotice")));
        QVERIFY(!screen->findChild<QQuickItem*>(QStringLiteral("privacyUploads")));
        QQuickItem* torrents = screen->findChild<QQuickItem*>(QStringLiteral("privacyTorrents"));
        QQuickItem* findStreams = screen->findChild<QQuickItem*>(QStringLiteral("privacyFindStreams"));
        QVERIFY(torrents && findStreams);
        QVERIFY(torrents->y() < options.at(0)->y());
        QVERIFY(screen->property("catalogAddon").toBool());
        QVERIFY(!screen->property("torrents").toBool() && !screen->property("dht").toBool()
                && !screen->property("trackers").toBool() && !screen->property("portMapping").toBool()
                && !screen->property("findStreams").toBool());

        // "Turn all on" turns every switch on and does not continue.
        QQuickItem* allOn = screen->findChild<QQuickItem*>(QStringLiteral("privacyTurnAllOn"));
        QVERIFY(allOn);
        QQuickItem* flick = allOn->parentItem()->parentItem()->parentItem()->parentItem();
        QVERIFY(flick->inherits("QQuickFlickable"));
        flick->setProperty("contentY", qMax(0.0, flick->property("contentHeight").toDouble() - flick->height()));
        QTest::qWait(50);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, allOn->mapToScene(QPointF(allOn->width() / 2, allOn->height() / 2)).toPoint());
        QTRY_VERIFY(screen->property("torrents").toBool());
        QVERIFY(screen->isVisible());
        QVERIFY(screen->property("catalogAddon").toBool() && screen->property("dht").toBool()
                && screen->property("trackers").toBool() && screen->property("portMapping").toBool()
                && screen->property("findStreams").toBool());
        QVERIFY(!m_core->preferences().privacyChosen());

        // A click on a card flips its switch: turn the built-in add-ons, the
        // trackers, port forwarding and finding streams off again; DHT and
        // torrents stay on.
        flick->setProperty("contentY", 0.0);
        QTest::qWait(50);
        const auto flip = [this](QQuickItem* card) {
            QTest::mouseClick(m_window, Qt::LeftButton, {}, card->mapToScene(QPointF(card->width() - 30, card->height() / 2)).toPoint());
        };
        flip(options.at(0));
        QTRY_VERIFY(!screen->property("catalogAddon").toBool());
        flip(options.at(2));
        QTRY_VERIFY(!screen->property("trackers").toBool());
        flip(options.at(3));
        QTRY_VERIFY(!screen->property("portMapping").toBool());
        flick->setProperty("contentY", qMax(0.0, flick->property("contentHeight").toDouble() - flick->height()));
        QTest::qWait(50);
        flip(findStreams);
        QTRY_VERIFY(!screen->property("findStreams").toBool());
        QVERIFY(screen->property("dht").toBool() && screen->property("torrents").toBool());
        // Turning all on again after a click still reaches every switch.
        QTest::mouseClick(m_window, Qt::LeftButton, {}, allOn->mapToScene(QPointF(allOn->width() / 2, allOn->height() / 2)).toPoint());
        QTRY_VERIFY(screen->property("catalogAddon").toBool());
        QTRY_VERIFY(options.at(0)->property("checked").toBool());
        flick->setProperty("contentY", 0.0);
        QTest::qWait(50);
        flip(options.at(0));
        flip(options.at(2));
        flip(options.at(3));
        flick->setProperty("contentY", qMax(0.0, flick->property("contentHeight").toDouble() - flick->height()));
        QTest::qWait(50);
        flip(findStreams);
        QTRY_VERIFY(!screen->property("findStreams").toBool());
        QVERIFY(!screen->property("catalogAddon").toBool() && !screen->property("trackers").toBool()
                && !screen->property("portMapping").toBool());
        QQuickItem* go = screen->findChild<QQuickItem*>(QStringLiteral("privacyContinue"));
        QVERIFY(go);
        // The screen scrolls; bring the button into view.
        flick->setProperty("contentY", qMax(0.0, flick->property("contentHeight").toDouble() - flick->height()));
        QTest::qWait(50);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, go->mapToScene(QPointF(go->width() / 2, go->height() / 2)).toPoint());
        QTRY_VERIFY(!screen->isVisible());
        const Preferences& p = m_core->preferences();
        QVERIFY(p.privacyChosen());
        QVERIFY(p.useDht());
        QVERIFY(!p.useCatalogAddon() && !p.usePublicTrackers() && !p.usePortMapping());
        QVERIFY(p.useTorrents() && !p.allowUploads());
        // The built-in add-ons stayed out; only the fake add-on is here.
        QCOMPARE(m_core->browser().addons().size(), 1);
        noWarnings();
    }

    // Every icon, drawn with its stroke, stays inside its 24 x 24 square:
    // the full-volume speaker's outer wave ran past the right edge and was
    // cut off (Tomer, 2026-12-13). Each icon is drawn ten times its size on
    // black; nothing may light up outside the square (a pixel's slack for
    // the smoothing).
    void iconsStayInsideTheirSquare()
    {
        QQmlComponent component(m_engine.get());
        component.setData(R"(
            import QtQuick
            import QtQuick.Window
            import "Icons.js" as Icons
            Window {
                id: probe
                width: 400; height: 400; color: "black"; visible: true
                readonly property var names: Object.keys(Icons.paths)
                property string name
                Icon { x: 80; y: 80; size: 240; color: "white"; name: probe.name }
            }
        )", QUrl(QStringLiteral("qrc:/CorporalJackie/IconProbe.qml")));
        std::unique_ptr<QObject> made(component.create());
        QVERIFY2(made, qPrintable(component.errorString()));
        auto* probe = qobject_cast<QQuickWindow*>(made.get());
        QVERIFY(probe);
        QVERIFY(QTest::qWaitForWindowExposed(probe));
        const QStringList names = probe->property("names").toStringList();
        QVERIFY(names.size() > 40);
        QStringList spill;
        for (const QString& name : names) {
            probe->setProperty("name", name);
            QTest::qWait(20);
            const QImage image = probe->grabWindow().convertToFormat(QImage::Format_RGB32);
            QVERIFY(!image.isNull());
            const qreal ratio = image.width() / 400.0;
            const QRect inside = QRectF(QPointF(78, 78) * ratio, QSizeF(244, 244) * ratio).toAlignedRect();
            bool lit = false, out = false;
            for (int y = 0; y < image.height(); ++y) {
                const QRgb* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
                for (int x = 0; x < image.width(); ++x) {
                    if (qGray(line[x]) < 96)
                        continue;
                    lit = true;
                    if (!inside.contains(x, y))
                        out = true;
                }
            }
            QVERIFY2(lit, qPrintable(name + QStringLiteral(" drew nothing")));
            if (out)
                spill << name;
        }
        QVERIFY2(spill.isEmpty(), qPrintable(QStringLiteral("past the 24 grid: ") + spill.join(u", ")));
    }

    // Nothing in the window is mirrored, whatever the system language.
    void leftToRightUnderAHebrewSystem()
    {
        QCOMPARE(QGuiApplication::layoutDirection(), Qt::LeftToRight);
        int controls = 0;
        // By what is in what on screen: what a Loader made is not among a
        // window's QObject children.
        QList<QQuickItem*> items{m_window->contentItem()};
        for (qsizetype i = 0; i < items.size(); ++i) {
            QQuickItem* item = items[i];
            items += item->childItems();
            const QVariant mirrored = item->property("mirrored");
            if (!mirrored.isValid())
                continue;
            ++controls;
            QVERIFY2(!mirrored.toBool(), item->metaObject()->className());
        }
        QVERIFY2(controls > 10, qPrintable(QString::number(controls)));
    }

    // Many add-ons' poster servers send WebP: without the
    // decoder, those posters show as plain tiles with only the name.
    void postersInWebPCanBeDecoded()
    {
        QVERIFY(QImageReader::supportedImageFormats().contains("webp"));
        QVERIFY(QImageReader::supportedImageFormats().contains("jpeg"));
    }

    void homeShowsTheAddonsLists()
    {
        QVERIFY(m_pages->isVisible());   // nothing plays: the pages fill the window
        QCOMPARE(page(), QStringLiteral("home"));
        QTRY_VERIFY(!rows("homeRows").isEmpty());
        QTRY_COMPARE(rows("homeRows").first().toMap().value("items").toList().size(), 2);
        shot("home");
    }

    void searchFindsInEveryAddon()
    {
        call("goTop", "home");
        m_core->browser().searchAll(QStringLiteral("second"), QString());
        call("go", "search");
        QCOMPARE(page(), QStringLiteral("search"));
        QTRY_COMPARE(rows("searchRows").value(0).toMap().value("items").toList().size(), 1);
        shot("search");
    }

    void discoverShowsAListByGenre()
    {
        call("goTop", "discover");
        CatalogBrowser& browser = m_core->browser();
        browser.openCatalog(0);
        QTRY_COMPARE(browser.items().size(), 2);
        QCOMPARE(browser.genres(), (QStringList{"Drama", "Comedy"}));
        browser.openCatalog(0, QString(), QStringLiteral("Drama"));
        QTRY_COMPARE(browser.items().size(), 1);
        shot("discover");
    }

    void detailAndWaysToPlay()
    {
        call("goTop", "home");
        QTRY_COMPARE(rows("homeRows").value(0).toMap().value("items").toList().size(), 2);
        // The movie page is built ahead, so the first open shows it at once.
        QTRY_VERIFY(m_window->findChild<QQuickItem*>(QStringLiteral("findStreams")));
        QVERIFY(QMetaObject::invokeMethod(&m_core->browser(), "openRowItem", Q_ARG(bool, false), Q_ARG(int, 0), Q_ARG(int, 0)));
        call("go", "detail");
        QTRY_VERIFY(!m_core->browser().detailLoading());
        QCOMPARE(m_core->browser().detail().value("name").toString(), QStringLiteral("First Film"));
        // Who made it and the rating, from the add-on's details.
        QCOMPARE(m_core->browser().detail().value("rating").toString(), QStringLiteral("7.4"));
        QQuickItem* people = m_window->findChild<QQuickItem*>(QStringLiteral("detailPeople"));
        QVERIFY(people);
        QTRY_COMPARE(people->property("text").toString(), QStringLiteral("Director: Dee Rector\nCast: Ann Actor, Bo Actor"));
        QQuickItem* imdb = m_window->findChild<QQuickItem*>(QStringLiteral("imdbButton"));
        QVERIFY(imdb && imdb->isVisible());
        QCOMPARE(m_core->browser().detail().value("imdbPage").toString(), QStringLiteral("https://www.imdb.com/title/tt1/"));
        // Opening a movie asks the add-ons nothing; Find streams does.
        QQuickItem* find = m_window->findChild<QQuickItem*>(QStringLiteral("findStreams"));
        QQuickItem* list = m_window->findChild<QQuickItem*>(QStringLiteral("movieStreams"));
        QVERIFY(find && list);
        QTRY_VERIFY(find->isVisible());
        QVERIFY(!list->isVisible());
        QTest::qWait(300);
        QVERIFY(m_core->browser().streams().isEmpty());
        QVERIFY(!m_core->browser().streamsLoading());
        shot("detail-before-search");
        QTest::mouseClick(m_window, Qt::LeftButton, {}, find->mapToScene(QPointF(find->width() / 2, find->height() / 2)).toPoint());
        QTRY_COMPARE(m_core->browser().streams().size(), 2);
        QCOMPARE(page(), QStringLiteral("detail"));
        QTRY_VERIFY(list->isVisible());
        QVERIFY(!find->isVisible());
        const auto shownFiles = [list] {
            QStringList out;
            QVariant shown = list->property("shown");   // a JS array
            if (shown.metaType() == QMetaType::fromType<QJSValue>())
                shown = shown.value<QJSValue>().toVariant();
            for (const QVariant& v : shown.toList())
                out << v.toMap().value("description").toString().section(QLatin1Char('\n'), 0, 0);
            return out;
        };
        QCOMPARE(shownFiles(), (QStringList{"first.mkv", "small.mkv"}));   // best first: 1080p
        shot("detail");
        // Each way to play that can be saved has a download button.
        QTRY_VERIFY(countItems(list, "downloadButton") == 2);

        // Sorted by size, the one with a known size comes first.
        m_pages->setProperty("streamSort", QStringLiteral("largest"));
        QCOMPARE(shownFiles(), (QStringList{"small.mkv", "first.mkv"}));
        // Hiding the add-on hides its ways to play.
        m_pages->setProperty("hiddenProviders", QVariantList{QStringLiteral("Films")});
        QCOMPARE(shownFiles(), QStringList{});
        QCOMPARE(list->property("hiddenCount").toInt(), 2);
        shot("detail-filtered");
        m_pages->setProperty("streamSort", QStringLiteral("best"));
        m_pages->setProperty("hiddenProviders", QVariantList{});

        // Escape goes back.
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(page() != QStringLiteral("detail"));

        // Opening the same movie again does not search: the ask ended when
        // the page was left, and the setting is off.
        QVERIFY(QMetaObject::invokeMethod(&m_core->browser(), "openRowItem", Q_ARG(bool, false), Q_ARG(int, 0), Q_ARG(int, 0)));
        call("go", "detail");
        QTRY_VERIFY(!m_core->browser().detailLoading());
        QTRY_VERIFY(find->isVisible());
        QTest::qWait(300);
        QVERIFY(m_core->browser().streams().isEmpty());
        QVERIFY(!m_core->browser().streamsLoading());
        QVERIFY(!list->isVisible());
        QTest::keyClick(m_window, Qt::Key_Escape);
    }

    void libraryAndContinueWatching()
    {
        m_core->library().add(m_core->browser().detail());
        QCOMPARE(m_core->library().items().size(), 1);
        HistoryEntry e;
        e.adapter = QStringLiteral("stremio");
        e.itemId = QStringLiteral("tt1");
        e.itemType = QStringLiteral("movie");
        e.itemName = QStringLiteral("First Film");
        e.videoId = QStringLiteral("tt1");
        e.key = QStringLiteral("stremio:tt1:tt1");
        e.position = 600;
        e.duration = 6000;
        e.updatedAt = QDateTime::currentMSecsSinceEpoch();
        e.source = PlayableSource::fromUrl(QUrl(QStringLiteral("http://127.0.0.1:1/first.mkv")), QStringLiteral("First Film"));
        // A poster with no wide art: Home blurs it behind the whole poster.
        QImage art(200, 300, QImage::Format_RGB32);
        {
            QPainter paint(&art);
            QLinearGradient g(0, 0, 200, 300);
            g.setColorAt(0, QColor(QStringLiteral("#d9822b")));
            g.setColorAt(1, QColor(QStringLiteral("#2b4f8a")));
            paint.fillRect(art.rect(), g);
            paint.setBrush(QColor(QStringLiteral("#f2e6c9")));
            paint.drawEllipse(QPoint(100, 120), 50, 50);
        }
        const QString posterFile = m_root.filePath(QStringLiteral("poster.png"));
        QVERIFY(art.save(posterFile));
        e.poster = QUrl::fromLocalFile(posterFile).toString();
        m_core->storage().record(e);
        QTRY_COMPARE(m_core->library().continueWatching().size(), 1);
        call("goTop", "library");
        shot("library");
        call("goTop", "home");
        QQuickItem* heroPoster = m_window->findChild<QQuickItem*>(QStringLiteral("heroPoster"));
        QVERIFY(heroPoster);
        QTRY_COMPARE(heroPoster->property("status").toInt(), 1);   // Image.Ready
        QVERIFY(m_window->findChild<QQuickItem*>(QStringLiteral("heroBlur"))->isVisible());
        shot("home-continue");
    }

    // Episodes and seasons, and a movie, marked watched by hand, and back.
    void markWatchedByHand()
    {
        CatalogBrowser& browser = m_core->browser();
        Library& library = m_core->library();
        const QVariantMap first = rows("homeRows").value(0).toMap().value("items").toList().value(0).toMap();
        const QString adapter = first.value("adapter").toString();
        browser.openPreview(MetaPreview{adapter, first.value("provider").toString(),
                                        QStringLiteral("tt9"), QStringLiteral("series"), QStringLiteral("A Show"), {}, {}, {}, {}});
        call("go", "detail");
        QTRY_VERIFY(!browser.detailLoading());
        const QString ep1 = adapter + QStringLiteral(":tt9:tt9:1:1");
        const QString ep2 = adapter + QStringLiteral(":tt9:tt9:1:2");
        QCOMPARE(library.progress(ep1), -1.0);

        QTRY_VERIFY(countItems(m_pages, "episodeWatched") == 2);
        QQuickItem* toggle = visibleItem(m_pages, "episodeWatched");
        QVERIFY(toggle);
        QVERIFY(QMetaObject::invokeMethod(toggle, "clicked"));
        QTRY_COMPARE(library.progress(ep1), 1.0);
        QCOMPARE(library.progress(ep2), -1.0);
        QVERIFY(!library.seasonWatched(QStringLiteral("Season 1")));
        shot("episode-watched");

        // The series stays in Continue Watching with its next episode, and
        // that row opens the details page at it.
        const auto nextRow = [&]() -> QVariantMap {
            for (const QVariant& v : library.continueWatching())
                if (v.toMap().value("itemKey").toString() == adapter + QStringLiteral(":tt9"))
                    return v.toMap();
            return {};
        };
        QTRY_VERIFY(nextRow().value("upNext").toBool());
        QCOMPARE(nextRow().value("videoId").toString(), QStringLiteral("tt9:1:2"));
        QVERIFY(nextRow().value("subtitle").toString().startsWith(QStringLiteral("Next: S1 E2")));
        QQuickItem* episodeList = m_window->findChild<QQuickItem*>(QStringLiteral("episodeList"));
        QVERIFY(episodeList);
        episodeList->setProperty("currentIndex", 0);
        library.openNext(adapter + QStringLiteral(":tt9"), QStringLiteral("tt9:1:2"));
        QTRY_VERIFY(!browser.detailLoading());
        QTRY_COMPARE(episodeList->property("currentIndex").toInt(), 1);

        QQuickItem* season = visibleItem(m_pages, "seasonWatched");
        QVERIFY(season);
        QVERIFY(QMetaObject::invokeMethod(season, "clicked"));
        QTRY_COMPARE(library.progress(ep2), 1.0);
        QVERIFY(library.seasonWatched(QStringLiteral("Season 1")));
        QVERIFY(nextRow().isEmpty());  // the whole series is watched
        // Clicked again: the whole season is unwatched, gone from the history.
        QVERIFY(QMetaObject::invokeMethod(season, "clicked"));
        QTRY_COMPARE(library.progress(ep1), -1.0);
        QCOMPARE(library.progress(ep2), -1.0);
        QVERIFY(!m_core->storage().series(adapter + QStringLiteral(":tt9")));  // no history, no record

        // A movie: the button next to Add to library. It is in Continue
        // Watching (libraryAndContinueWatching): put back afterwards.
        const std::optional<HistoryEntry> inProgress = m_core->storage().find(adapter + QStringLiteral(":tt1:tt1"));
        QVERIFY(QMetaObject::invokeMethod(&browser, "openRowItem", Q_ARG(bool, false), Q_ARG(int, 0), Q_ARG(int, 0)));
        QTRY_VERIFY(!browser.detailLoading());
        const QString movie = adapter + QStringLiteral(":tt1:tt1");
        QQuickItem* movieButton = m_window->findChild<QQuickItem*>(QStringLiteral("movieWatched"));
        QVERIFY(movieButton);
        QTRY_VERIFY(movieButton->isVisible());
        QVERIFY(QMetaObject::invokeMethod(movieButton, "clicked"));
        QTRY_COMPARE(library.progress(movie), 1.0);
        QCOMPARE(movieButton->property("text").toString(), QStringLiteral("Watched"));
        QVERIFY(QMetaObject::invokeMethod(movieButton, "clicked"));
        QTRY_COMPARE(library.progress(movie), -1.0);
        if (inProgress)
            m_core->storage().record(*inProgress);
        QTest::keyClick(m_window, Qt::Key_Escape);
    }

    // The Library's saved row by type and in three orders; the choice is kept.
    void librarySortAndFilter()
    {
        Library& library = m_core->library();
        Preferences& p = m_core->preferences();
        const QVariantMap film = library.items().value(0).toMap();
        QCOMPARE(film.value("name").toString(), QStringLiteral("First Film"));
        library.add(QVariantMap{{"adapter", film.value("adapter")}, {"provider", film.value("provider")},
                                {"id", QStringLiteral("tt9")}, {"type", QStringLiteral("series")},
                                {"name", QStringLiteral("A Show")}});
        QTRY_COMPARE(library.items().size(), 2);
        call("goTop", "library");
        QQuickItem* row = m_window->findChild<QQuickItem*>(QStringLiteral("savedRow"));
        QQuickItem* filters = m_window->findChild<QQuickItem*>(QStringLiteral("libraryFilters"));
        QVERIFY(row && filters);
        QTRY_VERIFY(filters->isVisible());
        const auto names = [row] {
            QStringList out;
            const QVariantList shown = row->parentItem()->parentItem()->property("shownItems").toList();
            for (const QVariant& v : shown)
                out << v.toMap().value("name").toString();
            return out;
        };
        QTRY_COMPARE(row->property("count").toInt(), 2);
        QCOMPARE(names(), (QStringList{"A Show", "First Film"}));   // newest first
        p.setLibrarySort(QStringLiteral("name"));
        QCOMPARE(names(), (QStringList{"A Show", "First Film"}));
        // First Film played (Continue Watching), A Show never did.
        p.setLibrarySort(QStringLiteral("watched"));
        QCOMPARE(names(), (QStringList{"First Film", "A Show"}));
        p.setLibraryType(QStringLiteral("movie"));
        QTRY_COMPARE(row->property("count").toInt(), 1);
        QCOMPARE(names(), QStringList{"First Film"});
        shot("library-filtered");
        p.setLibraryType(QStringLiteral("nonsense"));   // ignored
        QCOMPARE(p.libraryType(), QStringLiteral("movie"));
        p.setLibraryType(QString());
        p.setLibrarySort(QStringLiteral("added"));
        QTRY_COMPARE(row->property("count").toInt(), 2);
        library.remove(film.value("adapter").toString() + QStringLiteral(":tt9"));
        QTRY_COMPARE(library.items().size(), 1);
    }

    void addonsAndFolders()
    {
        call("goTop", "addons");

        // Installing asks first; the add-on is contacted only after Install.
        // The page is built when first shown; a slow runner (macOS CI) may
        // not have it after one event loop turn, so wait for it.
        QQuickItem* addons = nullptr;
        QQuickItem* consent = nullptr;
        QQuickItem* cancel = nullptr;
        QQuickItem* install = nullptr;
        QTRY_VERIFY((addons = m_window->findChild<QQuickItem*>(QStringLiteral("addonsPage")))
                    && (consent = m_window->findChild<QQuickItem*>(QStringLiteral("addonConsent")))
                    && (cancel = m_window->findChild<QQuickItem*>(QStringLiteral("addonConsentCancel")))
                    && (install = m_window->findChild<QQuickItem*>(QStringLiteral("addonConsentInstall"))));
        shot("addons");
        QVERIFY(!consent->isVisible());
        const QString link = m_server.base() + QStringLiteral("/films/manifest.json");
        const auto click = [](QQuickItem* b) { QVERIFY(QMetaObject::invokeMethod(b, "clicked")); };
        m_server.requests.clear();
        addons->setProperty("pendingLink", link);
        QTRY_VERIFY(consent->isVisible());
        shot("addon-consent");
        click(cancel);
        QTRY_VERIFY(!consent->isVisible());
        QTest::qWait(200);
        QVERIFY(m_server.requests.isEmpty());
        addons->setProperty("pendingLink", link);
        QTRY_VERIFY(consent->isVisible());
        click(install);
        QTRY_VERIFY(!m_server.requests.isEmpty());
        QTRY_VERIFY(!m_core->browser().installing());
        // Its manifest says it can be configured: a Configure button, to the
        // add-on's /configure page.
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "addonConfigure-org.example.films"));
        const QVariantList list = m_core->browser().addons();
        const auto films = std::find_if(list.begin(), list.end(), [](const QVariant& a) {
            return a.toMap().value("id") == QStringLiteral("org.example.films");
        });
        QVERIFY(films != list.end());
        QCOMPARE(films->toMap().value("configureUrl").toString(), m_server.base() + QStringLiteral("/films/configure"));

        // A stremio:// link clicked in the browser lands here with the same
        // question, from any page; nothing is contacted before Install.
        call("goTop", "library");
        m_server.requests.clear();
        m_core->inbox().deliver(QStringLiteral("stremio://example.org/x/manifest.json"));
        QTRY_COMPARE(m_pages->property("page").toString(), QStringLiteral("addons"));
        QTRY_VERIFY(consent->isVisible());
        QCOMPARE(addons->property("pendingLink").toString(), QStringLiteral("stremio://example.org/x/manifest.json"));
        click(cancel);
        QTRY_VERIFY(!consent->isVisible());
        QVERIFY(m_server.requests.isEmpty());
        call("goTop", "folders");
        shot("folders");
    }

    // The add-on store: nothing is asked before it opens, a search narrows
    // it, and Install asks the same question as a pasted link.
    void addonStore()
    {
        auto* store = qobject_cast<AddonStore*>(m_core->browser().store());
        QVERIFY(store);
        store->setDirectory(QUrl(m_server.base() + QStringLiteral("/store.json")));
        m_server.requests.clear();
        call("goTop", "addons");
        QQuickItem* page = nullptr;
        QTRY_VERIFY((page = visibleItem(m_window->contentItem(), "addonsPage")));
        QVERIFY(!m_server.paths().contains(QStringLiteral("/store.json")));
        page->setProperty("storeShown", true);
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "storeInstall-org.store.films"));
        QVERIFY(visibleItem(m_window->contentItem(), "storeInstall-org.store.words"));
        shot("addon-store");
        store->setSearch(QStringLiteral("short"));
        QTRY_VERIFY(!visibleItem(m_window->contentItem(), "storeInstall-org.store.words"));
        QQuickItem* install = visibleItem(m_window->contentItem(), "storeInstall-org.store.films");
        QVERIFY(install);
        QVERIFY(QMetaObject::invokeMethod(install, "clicked"));
        QQuickItem* consent = m_window->findChild<QQuickItem*>(QStringLiteral("addonConsent"));
        QTRY_VERIFY(consent->isVisible());
        QCOMPARE(page->property("pendingLink").toString(), QStringLiteral("https://films.example/manifest.json"));
        QVERIFY(QMetaObject::invokeMethod(m_window->findChild<QQuickItem*>(QStringLiteral("addonConsentCancel")), "clicked"));
        QTRY_VERIFY(!consent->isVisible());
        QCOMPARE(m_core->browser().addons().size(), 1);
        store->setSearch({});
        page->setProperty("storeShown", false);
    }

    // A series in the library: its episode stands on today in the calendar,
    // and a click there opens the series, which has its trailer.
    void calendarAndTrailer()
    {
        LibraryItem weekly;
        weekly.adapter = QStringLiteral("stremio");
        weekly.itemId = QStringLiteral("tt8");
        weekly.type = QStringLiteral("series");
        weekly.name = QStringLiteral("Weekly");
        m_core->storage().addToLibrary(weekly);
        const auto out = qScopeGuard([&] { m_core->storage().removeFromLibrary(weekly.key()); });
        call("goTop", "library");
        QQuickItem* button = nullptr;
        QTRY_VERIFY((button = visibleItem(m_window->contentItem(), "calendarButton")));
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_COMPARE(m_pages->property("page").toString(), QStringLiteral("calendar"));
        QTRY_VERIFY(!m_core->calendar().loading());
        QCOMPARE(m_core->calendar().failed(), 0);
        QQuickItem* row = nullptr;
        QTRY_VERIFY((row = visibleItem(m_window->contentItem(), "calendarEpisode")));
        shot("calendar");
        QQuickItem* month = visibleItem(m_window->contentItem(), "calendarMonth");
        QVERIFY(month);
        const QString now = month->property("text").toString();
        QVERIFY(QMetaObject::invokeMethod(visibleItem(m_window->contentItem(), "calendarNext"), "clicked"));
        QTRY_VERIFY(month->property("text").toString() != now);
        QVERIFY(QMetaObject::invokeMethod(visibleItem(m_window->contentItem(), "calendarToday"), "clicked"));
        QTRY_COMPARE(month->property("text").toString(), now);

        QTRY_VERIFY((row = visibleItem(m_window->contentItem(), "calendarEpisode")));
        QTest::mouseClick(m_window, Qt::LeftButton, {}, row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        QTRY_COMPARE(m_pages->property("page").toString(), QStringLiteral("detail"));
        QTRY_COMPARE(m_core->browser().detail().value("name").toString(), QStringLiteral("Weekly"));
        QTRY_VERIFY(!m_core->browser().detailLoading());
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "trailerButton"));
        // Only the app's own opener goes to the browser: caught here.
        disconnect(&m_core->browser(), &CatalogBrowser::openPageRequested, nullptr, nullptr);
        QSignalSpy page(&m_core->browser(), &CatalogBrowser::openPageRequested);
        QVERIFY(QMetaObject::invokeMethod(visibleItem(m_window->contentItem(), "trailerButton"), "clicked"));
        QCOMPARE(page.size(), 1);
        QCOMPARE(page.first().first().toString(), QStringLiteral("https://www.youtube.com/watch?v=bbbbbbbbbbb"));
    }

    // Another language shows at once, everywhere, with no restart.
    void languageChangesLive()
    {
        const auto english = qScopeGuard([&] { m_core->preferences().setLanguage(QStringLiteral("en")); });
        call("goTop", "settings");
        QTest::qWait(100);
        const auto texts = [&] {
            QStringList out;
            QList<QQuickItem*> todo{m_window->contentItem()};
            while (!todo.isEmpty()) {
                QQuickItem* item = todo.takeLast();
                if (!item->isVisible())
                    continue;
                if (item->inherits("QQuickText"))
                    out << item->property("text").toString();
                todo += item->childItems();
            }
            return out;
        };
        QTRY_VERIFY(texts().contains(QStringLiteral("Appearance")));
        for (const auto& [code, appearance, home] : {std::tuple{"he", "מראה", "בית"}, {"es", "Apariencia", "Inicio"}, {"fr", "Apparence", "Accueil"},
                                                     {"de", "Aussehen", "Start"}, {"ru", "Внешний вид", "Главная"}}) {
            m_core->preferences().setLanguage(QString::fromLatin1(code));
            QTest::qWait(150);
            const QStringList now = texts();
            QVERIFY2(now.contains(QString::fromUtf8(appearance)), code);
            QVERIFY2(now.contains(QString::fromUtf8(home)), code);
            QVERIFY2(!now.contains(QStringLiteral("Appearance")), code);
            shot(QStringLiteral("settings-") + QString::fromLatin1(code));
        }
    }

    // Discover's preview comes after a rest on one poster, is as wide as the
    // poster, and holds its buttons in every language, with a trailer too.
    void discoverPreviewFits()
    {
        const auto english = qScopeGuard([&] { m_core->preferences().setLanguage(QStringLiteral("en")); });
        QVERIFY(QMetaObject::invokeMethod(m_pages, "openDiscover"));
        QQuickItem* grid = nullptr;
        QTRY_VERIFY((grid = visibleItem(m_window->contentItem(), "discoverGrid")) && grid->property("count").toInt() > 0);
        QQuickItem* tile = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(grid, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, tile), Q_ARG(int, 0)) && tile);
        QQuickItem* card = m_window->findChild<QQuickItem*>(QStringLiteral("discoverPreview"));
        QVERIFY(card);
        QVERIFY(QMetaObject::invokeMethod(card, "offer", Q_ARG(QVariant, QVariant::fromValue(tile)), Q_ARG(QVariant, 0)));
        QTest::qWait(1000);
        QVERIFY(!card->property("shown").toBool());
        QTRY_VERIFY(card->property("shown").toBool());
        QCOMPARE(card->width(), tile->width());
        QQuickItem* trailer = card->findChild<QQuickItem*>(QStringLiteral("previewTrailer"));
        QVERIFY(trailer);
        trailer->setVisible(true);   // this title has none
        for (const char* code : {"en", "he", "es", "fr", "de", "ru"}) {
            m_core->preferences().setLanguage(QString::fromLatin1(code));
            QTest::qWait(100);
            for (const char* name : {"previewOpen", "previewTrailer", "previewSave"}) {
                QQuickItem* button = card->findChild<QQuickItem*>(QString::fromLatin1(name));
                QVERIFY(button);
                const QRectF at = button->mapRectToItem(card, QRectF(0, 0, button->width(), button->height()));
                QVERIFY2(QRectF(0, 0, card->width(), card->height()).contains(at), qPrintable(QLatin1String(code) + QLatin1Char(' ') + QLatin1String(name)));
            }
        }
        QVERIFY(QMetaObject::invokeMethod(card, "close"));
        noWarnings();
    }

    // Hebrew reads from the right: each page is its own mirror image, on a
    // computer, a phone and a TV.
    void pagesMirrorForHebrew()
    {
        const std::unique_ptr<QObject> holder(test::themeOf(*m_engine));
        QObject* theme = holder->property("theme").value<QObject*>();
        const QSize usual = m_window->size(), smallest = m_window->minimumSize();
        const auto back = qScopeGuard([&] {
            m_core->input().setTvDevice(false);
            m_window->setProperty("phoneLayout", false);
            m_window->setMinimumSize(smallest);
            m_window->resize(usual);
            QMetaObject::invokeMethod(m_window, "settleScale");
            call("goTop", "home");
        });
        QStringList wrong;
        for (const QString& screen : {QStringLiteral("computer"), QStringLiteral("phone"), QStringLiteral("tv")}) {
            m_window->setMinimumSize({320, 320});
            m_window->setProperty("phoneLayout", screen == QLatin1String("phone"));
            m_core->input().setTvDevice(screen == QLatin1String("tv"));
            m_window->resize(screen == QLatin1String("phone") ? QSize(412, 892) : screen == QLatin1String("tv") ? QSize(960, 540) : usual);
            QMetaObject::invokeMethod(m_window, "settleScale");
            QTest::qWait(800);   // the page changes its layout
            for (const char* page : {"library", "discover", "search", "downloads", "addons", "folders", "settings", "calendar", "liveTv"}) {
                call("goTop", page);
                QTest::qWait(250);
                for (const QString& line : test::notMirrored(m_window, m_pages, theme))
                    wrong << screen + QLatin1Char(' ') + QLatin1String(page) + QStringLiteral(": ") + line;
            }
        }
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(QLatin1Char('\n'))));
    }

    // Downloads in the side bar, and its settings group.
    void downloadsPage()
    {
        QQuickItem* nav = visibleItem(m_window->contentItem(), "downloadsNav");
        QVERIFY(nav);
        QVERIFY(QMetaObject::invokeMethod(nav, "clicked"));
        QCOMPARE(page(), QStringLiteral("downloads"));
        const auto downloadList = [this] { return m_window->findChild<QQuickItem*>(QStringLiteral("downloadList")); };
        QTRY_VERIFY(downloadList() && downloadList()->isVisible());
        QQuickItem* list = downloadList();
        QCOMPARE(list->property("count").toInt(), 0);
        shot("downloads-empty");

        // One web download, slow enough to show its progress.
        Downloads& downloads = m_core->downloads();
        downloads.setFolder(QUrl::fromLocalFile(m_root.filePath(QStringLiteral("saved"))));
        FakeHttpServer::Answer slow;
        slow.body = QByteArray(600, 'x');
        slow.contentType = "video/mp4";
        slow.trickleMs = 1;
        m_server.set(QStringLiteral("/slow.mp4"), slow);
        QCOMPARE(downloads.start(PlayableSource::fromUrl(QUrl(m_server.base() + QStringLiteral("/slow.mp4")), "Slow")), QString());
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QTRY_VERIFY(downloads.items().value(0).toMap().value("percent").toInt() > 20);
        QTest::qWait(600);   // the page updates twice a second
        shot("downloads");
        // Running: Pause and Cancel. Paused: Resume, Restart and Cancel.
        const auto shown = [this](const char* name) { return countItems(m_window->contentItem(), name); };
        QCOMPARE(shown("pauseDownload"), 1);
        QCOMPARE(shown("cancelDownload"), 1);
        QCOMPARE(shown("playDownload"), 0);
        downloads.pause(downloads.items().value(0).toMap().value("id").toInt());
        QTRY_COMPARE(shown("resumeDownload"), 1);
        QCOMPARE(shown("restartDownload"), 1);
        QCOMPARE(shown("pauseDownload"), 0);
        shot("downloads-paused");
        QCOMPARE(downloads.resume(downloads.items().value(0).toMap().value("id").toInt()), QString());
        QTRY_COMPARE_WITH_TIMEOUT(downloads.items().value(0).toMap().value("state").toString(), QStringLiteral("done"), 20000);
        // Done: Play and Delete, which asks in the row first.
        QTRY_COMPARE(shown("playDownload"), 1);
        QCOMPARE(shown("deleteDownload"), 1);
        shot("downloads-done");
        // The rows at a 10 inch screen and on a TV.
        Preferences& p = m_core->preferences();
        for (const auto& [w, h, setting, name] : {std::tuple{853, 454, "auto", "10in"}, std::tuple{1920, 1001, "tv", "tv"}}) {
            p.setInterfaceSize(QString::fromLatin1(setting));
            m_window->resize(w, h);
            QTRY_COMPARE(m_window->width(), w);
            QTest::qWait(300);   // the size settles after a resize
            shot(QStringLiteral("downloads-done-") + QString::fromLatin1(name));
        }
        p.setInterfaceSize(QStringLiteral("auto"));
        m_window->resize(1280, 720);
        QTRY_COMPARE(m_window->findChild<QQuickItem*>(QStringLiteral("sideBar"))->width(), 184.0);
        // The side bar's button folds it to its icons and back, and the
        // choice is kept.
        {
            QQuickItem* toggle = m_window->findChild<QQuickItem*>(QStringLiteral("sideBarToggle"));
            QVERIFY(toggle && toggle->isVisible());
            QVERIFY(QMetaObject::invokeMethod(toggle, "clicked"));
            QTRY_COMPARE(m_window->findChild<QQuickItem*>(QStringLiteral("sideBar"))->width(), 64.0);
            QVERIFY(p.sideBarCollapsed());
            QVERIFY(toggle->isVisible());
            // Folded, it sits above the logo, clear of it.
            QQuickItem* logo = m_window->findChild<QQuickItem*>(QStringLiteral("sideLogo"));
            QVERIFY(logo);
            QTRY_VERIFY(toggle->mapToScene(QPointF(0, toggle->height())).y() + 4 <= logo->mapToScene(QPointF(0, 0)).y());
            QVERIFY(toggle->mapToScene(QPointF(0, 0)).y() >= 0);
            shot("side-bar-collapsed");
            QVERIFY(QMetaObject::invokeMethod(toggle, "clicked"));
            QTRY_COMPARE(m_window->findChild<QQuickItem*>(QStringLiteral("sideBar"))->width(), 184.0);
            QVERIFY(!p.sideBarCollapsed());
        }
        QQuickItem* del = visibleItem(m_window->contentItem(), "deleteDownload");
        QVERIFY(del);
        QVERIFY(QMetaObject::invokeMethod(del, "clicked"));
        QTRY_COMPARE(shown("confirmDelete"), 1);
        shot("downloads-delete");
        qputenv("XDG_DATA_HOME", m_root.filePath(QStringLiteral("xdg")).toUtf8());   // a trash of the test's own
        QQuickItem* confirm = visibleItem(m_window->contentItem(), "confirmDelete");
        QVERIFY(confirm);
        QVERIFY(QMetaObject::invokeMethod(confirm, "clicked"));
        QTRY_COMPARE(list->property("count").toInt(), 0);
        QVERIFY(QDir(m_root.filePath(QStringLiteral("saved"))).entryList(QDir::Files).isEmpty());
        noWarnings();
        downloads.clearFinished();
        call("openSettingsAt", "Downloads");
        QTRY_VERIFY(m_window->findChild<QQuickItem*>(QStringLiteral("downloadsGroup")));
        QQuickItem* group = m_window->findChild<QQuickItem*>(QStringLiteral("downloadsGroup"));
        QTRY_VERIFY(group->property("expanded").toBool());
        QVERIFY(m_window->findChild<QQuickItem*>(QStringLiteral("normalTorrentsToggle")));
        shot("settings-downloads");
        QTest::keyClick(m_window, Qt::Key_Escape);
        call("goTop", "home");
    }

    // Settings > Subtitles > Languages: a drop-down list with a tick each.
    void subtitleLanguagePicker()
    {
        call("openSettingsAt", "Subtitles");
        // Settings gives the focus to its category a moment later
        // (callLater); a list opened before that lost it to the category.
        QTest::qWait(50);
        QQuickItem* button = nullptr;
        QTRY_VERIFY((button = m_window->findChild<QQuickItem*>(QStringLiteral("subtitleLanguagesButton"))) && button->isVisible());
        QCOMPARE(button->property("text").toString(), QStringLiteral("English, Arabic and 9 more"));
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QQuickItem* list = nullptr;
        QTRY_VERIFY((list = m_window->findChild<QQuickItem*>(QStringLiteral("subtitleLanguageList"))) && list->isVisible());
        QCOMPARE(list->property("count").toInt(), int(m_core->preferences().subtitleLanguageChoices().size()));
        shot("settings-subtitle-languages");
        // Space ticks and unticks the language under the keyboard.
        Preferences& p = m_core->preferences();
        const QStringList before = p.subtitleLanguages();
        list->setProperty("currentIndex", 0);   // English
        QTRY_VERIFY(list->hasActiveFocus());   // the list takes the keys once it has opened
        QTest::keyClick(m_window, Qt::Key_Space);
        QVERIFY(!p.subtitleLanguages().contains(QStringLiteral("eng")));
        QTest::keyClick(m_window, Qt::Key_Space);
        QCOMPARE(p.subtitleLanguages(), before);
        QTest::keyClick(m_window, Qt::Key_Escape);   // closes the list
        QTRY_VERIFY(!list->isVisible());
        // The ticked languages are on top when the list opens, wherever they
        // are in the whole list: Czech ticked and Italian not.
        p.setSubtitleLanguage(QStringLiteral("cze"), true);
        p.setSubtitleLanguage(QStringLiteral("ita"), false);
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(list->isVisible());
        const QVariantList shown = list->property("model").toList();
        const QStringList ticked = p.subtitleLanguages();
        QCOMPARE(shown.size(), int(p.subtitleLanguageChoices().size()));
        for (int i = 0; i < shown.size(); ++i)
            QVERIFY2(ticked.contains(shown[i].toMap().value("code").toString()) == (i < ticked.size()),
                     qPrintable(QStringLiteral("row %1: %2").arg(i).arg(shown[i].toMap().value("name").toString())));
        shot("settings-subtitle-languages-ticked-first");
        p.setSubtitleLanguage(QStringLiteral("cze"), false);
        p.setSubtitleLanguage(QStringLiteral("ita"), true);
        QCOMPARE(p.subtitleLanguages(), before);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!list->isVisible());
        QTest::keyClick(m_window, Qt::Key_Escape);
        call("goTop", "home");
        noWarnings();
    }

    void settingsAndShortcuts()
    {
        // From a page whose keyboard is not in a text field (there, P is a letter).
        call("goTop", "library");
        QTest::keyClick(m_window, Qt::Key_P);
        QVERIFY(m_window->property("settingsVisible").toBool());
        shot("settings");
        // A ready-made palette switches to Custom.
        // (Repeater delegates are not QObject children: walk the items.)
        QQuickItem* plum = nullptr;
        QList<QQuickItem*> todo{m_window->contentItem()};
        while (!todo.isEmpty() && !plum) {
            QQuickItem* i = todo.takeLast();
            if (i->objectName() == QLatin1String("palette-Plum"))
                plum = i;
            todo += i->childItems();
        }
        QVERIFY(plum);
        const QPointer<QQuickItem> paletteTile(plum);
        QVERIFY(QMetaObject::invokeMethod(plum, "clicked"));
        QCOMPARE(m_core->preferences().colorMode(), QStringLiteral("custom"));
        QTest::qWait(200);
        shot("settings-custom");
        // Customize: a swatch opens named colors; a chosen one is shown by name, not hex.
        {
            auto find = [this](const char* name) {
                QQuickItem* hit = nullptr;
                QList<QQuickItem*> todo2{m_window->contentItem()};
                while (!todo2.isEmpty() && !hit) {
                    QQuickItem* i = todo2.takeLast();
                    if (i->objectName() == QLatin1String(name))
                        hit = i;
                    todo2 += i->childItems();
                }
                return hit;
            };
            QQuickItem* swatch = find("swatch-accent");
            QVERIFY(swatch);
            QVERIFY(QMetaObject::invokeMethod(swatch, "clicked"));
            QTest::qWait(200);
            shot("settings-colors");
            QQuickItem* gold = find("colorPreset-Gold");
            QVERIFY(gold);
            QVERIFY(QMetaObject::invokeMethod(gold, "clicked"));
            QTest::qWait(100);
            QCOMPARE(m_core->preferences().colorEdits().value(QStringLiteral("custom")).toMap().value(QStringLiteral("accent")).toString().toLower(), QStringLiteral("#e5b95c"));
            // "Other color…": the app's own picker, by hex code, by the arrow
            // keys and by the mouse, and not taken on Cancel.
            auto accent = [this] { return m_core->preferences().colorEdits().value(QStringLiteral("custom")).toMap().value(QStringLiteral("accent")).toString().toLower(); };
            QObject* picker = m_window->findChild<QObject*>(QStringLiteral("colorDialog"));
            QVERIFY(picker);
            picker->setProperty("key", QStringLiteral("accent"));
            auto show = [&] { return QMetaObject::invokeMethod(picker, "show", Q_ARG(QVariant, QColor(QStringLiteral("#e5b95c")))); };
            QVERIFY(show());
            QTRY_VERIFY(find("colorHex"));
            QTRY_COMPARE(find("colorHex")->property("text").toString(), QStringLiteral("#e5b95c"));
            QTest::keyClick(m_window, Qt::Key_Down);
            QTRY_VERIFY(find("colorHex")->property("text").toString() != QStringLiteral("#e5b95c"));
            shot("settings-color-picker");
            QTest::keyClick(m_window, Qt::Key_Escape);
            QTRY_VERIFY(!picker->property("visible").toBool());
            QCOMPARE(accent(), QStringLiteral("#e5b95c"));
            QVERIFY(show());
            QTRY_VERIFY(find("colorHex"));
            QQuickItem* hex = find("colorHex");
            hex->forceActiveFocus();
            QVERIFY(QMetaObject::invokeMethod(hex, "selectAll"));
            for (char c : {'f', 'f', '0', '0', '0', '0'})
                QTest::keyClick(m_window, c);
            QQuickItem* square = find("colorSquare");
            QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier,
                              square->mapToScene(QPointF(square->width() - 1, square->height() - 1)).toPoint());
            QTRY_VERIFY(picker->property("value").toDouble() < 0.02);
            QVERIFY(picker->property("saturation").toDouble() > 0.98);
            QTest::keyClick(m_window, Qt::Key_Up);
            QVERIFY(QMetaObject::invokeMethod(find("colorOk"), "clicked"));
            QTRY_VERIFY(!picker->property("visible").toBool());
            const QColor taken(accent());
            QVERIFY2(taken.red() > 0 && taken.red() < 20 && taken.green() == 0 && taken.blue() == 0, qPrintable(accent()));
            QCOMPARE(find("palette-Plum"), paletteTile.data());
            QVERIFY(paletteTile);
        }
        m_core->preferences().setColorMode(QStringLiteral("dark"));
        QQuickItem* panel = m_window->findChild<QQuickItem*>(QStringLiteral("settingsPanel"));
        QVERIFY(panel);
        for (const char* group : {"Picture", "Subtitles"}) {
            QVERIFY(QMetaObject::invokeMethod(panel, "openGroup", Q_ARG(QVariant, QString::fromLatin1(group))));
            QTest::qWait(300);
            shot(QStringLiteral("settings-") + QString::fromLatin1(group).toLower());
            // One category shows at a time (Gallery look): check each while it shows.
            if (QLatin1String(group) == QLatin1String("Picture")) {
                QQuickItem* badge = m_window->findChild<QQuickItem*>(QStringLiteral("upscalerBadgeToggle"));
                QVERIFY(badge && badge->isVisible());
            }
        }
        QQuickItem* sample = m_window->findChild<QQuickItem*>(QStringLiteral("subtitleSample"));
        QVERIFY(sample && sample->isVisible());
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(!m_window->property("settingsVisible").toBool());
        // A right click in a text field: Cut, Copy, Paste, Select all.
        QObject* link = m_window->findChild<QObject*>(QStringLiteral("linkPopup"));
        QVERIFY(link && QMetaObject::invokeMethod(link, "open"));
        QTRY_VERIFY(link->property("opened").toBool());
        QQuickItem* field = visibleItem(m_window->contentItem(), "linkField");
        QVERIFY(field);
        field->setProperty("text", QStringLiteral("dusk"));
        QTest::mouseClick(m_window, Qt::RightButton, Qt::NoModifier, field->mapToScene(QPointF(field->width() / 2, field->height() / 2)).toPoint());
        QObject* menu = nullptr;
        QTRY_VERIFY((menu = field->findChild<QObject*>(QStringLiteral("editMenu"))) && menu->property("opened").toBool());
        shot("edit-menu");
        QQuickItem* all = nullptr;
        QVERIFY(QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem*, all), Q_ARG(int, 3)));
        QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, all->mapToScene(QPointF(8, 8)).toPoint());
        QTRY_COMPARE(field->property("selectedText").toString(), QStringLiteral("dusk"));
        QTRY_VERIFY(!menu->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(link, "close"));
        QTRY_VERIFY(!link->property("visible").toBool());
    }

    // Settings opens over any page and Escape closes it from any of its
    // controls (the audit found Tab, then Escape, left it open). The other
    // looks restyle the pages.
    void settingsEscapeAndLooks()
    {
        call("goTop", "home");
        QVERIFY(QMetaObject::invokeMethod(m_window, "toggleSettings"));
        QTRY_VERIFY(m_window->property("settingsVisible").toBool());
        QCOMPARE(m_pages->property("shownPage").toString(), QStringLiteral("settings"));
        for (int i = 0; i < 6; ++i)
            QTest::keyClick(m_window, Qt::Key_Tab);
        QQuickItem* focused = m_window->activeFocusItem();
        QVERIFY(focused);
        QQuickItem* panel = m_window->findChild<QQuickItem*>(QStringLiteral("settingsPanel"));
        QVERIFY(panel);
        QVERIFY2(panel->isAncestorOf(focused) || m_pages->isAncestorOf(focused), focused->metaObject()->className());
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!m_window->property("settingsVisible").toBool());
        QCOMPARE(page(), QStringLiteral("home"));

        Preferences& p = m_core->preferences();
        for (const char* mode : {"bright", "oled", "dark"}) {
            p.setColorMode(QString::fromLatin1(mode));
            QCOMPARE(m_pages->property("color").value<QColor>().name(),
                     QString::fromLatin1(qstrcmp(mode, "bright") == 0 ? "#f7f8f3" : qstrcmp(mode, "oled") == 0 ? "#000000" : "#171b16"));
            shot(QStringLiteral("home-") + QString::fromLatin1(mode));
            // Words on the accent stay readable: white on bright's dark olive.
            QQuickItem* resume = m_window->findChild<QQuickItem*>(QStringLiteral("resumeButton"));
            QVERIFY(resume);
            QColor words;
            for (QQuickItem* c : resume->property("contentItem").value<QQuickItem*>()->childItems())
                if (c->inherits("QQuickText"))
                    words = c->property("color").value<QColor>();
            QCOMPARE(words.name(), QString::fromLatin1(qstrcmp(mode, "bright") == 0 ? "#ffffff" : "#000000"));
        }
    }

    // The interface follows the window's size (Auto) or the Settings
    // choice, and every page lays out without a QML warning at the sizes
    // of a 10 inch tablet up to a 27 inch monitor (docs/GUI_SCALING.md).
    void interfaceFollowsTheWindow()
    {
        Preferences& p = m_core->preferences();
        QQuickItem* side = m_window->findChild<QQuickItem*>(QStringLiteral("sideBar"));
        QVERIFY(side);
        QCOMPARE(p.interfaceSize(), QStringLiteral("auto"));
        QCOMPARE(side->width(), 184.0);   // 1280 x 720: the sizes as drawn

        // Window (logical px) -> expected scale -> side bar width.
        struct Size { const char* name; int w, h; double scale; const char* setting; };
        // A maximized window: the screen at its display scaling, less the
        // taskbar (48) and the title bar (31). The offscreen screen reports
        // no TV size, so the TVs use the "tv" setting.
        const Size sizes[] = {
            {"10in-1280x800-at-150pc", 853, 454, 0.85, "auto"},   // 0.63, held at 0.85
            {"11in-1366x768-at-100pc", 1366, 689, 0.95, "auto"},
            {"13in-1920x1200-at-150pc", 1280, 721, 1.0, "auto"},
            {"14in-1920x1080-at-150pc", 1280, 641, 0.9, "auto"},
            {"15in-1920x1080-at-125pc", 1536, 785, 1.05, "auto"},
            {"24in-1920x1080-at-100pc", 1920, 1001, 1.25, "auto"},
            {"27in-2560x1440-at-100pc", 2560, 1361, 1.55, "auto"},
            {"32in-3840x2160-at-100pc", 3840, 2081, 2.0, "auto"},
            {"tv-3840x2160-at-300pc", 1280, 641, 0.9, "tv"},     // 641 / 720, undamped
            {"tv-1920x1080-at-100pc", 1920, 1001, 1.4, "tv"},    // 1001 / 720
            {"tv-3840x2160-at-150pc", 2560, 1361, 1.9, "tv"},    // 1361 / 720
        };
        for (const Size& size : sizes) {
            p.setInterfaceSize(QString::fromLatin1(size.setting));
            m_window->resize(size.w, size.h);
            QTRY_COMPARE(m_window->width(), size.w);
            // Under 1100 x scale the side bar keeps only its icons.
            const double wide = size.w < qRound(1100 * size.scale) ? 64 : 184;
            QTRY_COMPARE(side->width(), double(qRound(wide * size.scale)));
            for (const char* top : {"home", "discover", "library", "addons", "downloads"}) {
                call("goTop", top);
                shot(QStringLiteral("scale-") + QString::fromLatin1(size.name) + QLatin1Char('-') + QString::fromLatin1(top));
                // Discover's filters stay on one row that fits the page.
                if (qstrcmp(top, "discover") == 0) {
                    QQuickItem* row = m_window->findChild<QQuickItem*>(QStringLiteral("filterRow"));
                    QVERIFY(row);
                    QTRY_VERIFY2(row->implicitWidth() <= row->width() + 1,
                                 qPrintable(QStringLiteral("%1 wide in %2").arg(row->implicitWidth()).arg(row->width())));
                }
            }
            QVERIFY(QMetaObject::invokeMethod(m_window, "toggleSettings"));
            shot(QStringLiteral("scale-") + QString::fromLatin1(size.name) + QStringLiteral("-settings"));
            // The ready-made palettes sit four to a row at every size.
            QCOMPARE(paletteColumns(), 4);
            QVERIFY(QMetaObject::invokeMethod(m_window, "toggleSettings"));
            noWarnings();
        }

        // Between icons-only and full, every side bar name fits whole (a
        // window just over the switch used to show "Disco…", "Setti…").
        p.setInterfaceSize(QStringLiteral("auto"));
        for (int w = 853; w <= 1600; w += 16) {
            m_window->resize(w, qMax(454, w * 9 / 16));
            QTRY_COMPARE(m_window->width(), w);
            QTest::qWait(10);
            const auto labels = m_window->findChildren<QQuickItem*>(QStringLiteral("navLabel"));
            QVERIFY(!labels.isEmpty());
            for (QQuickItem* label : labels) {
                if (label->isVisible())
                    QVERIFY2(!label->property("truncated").toBool(),
                             qPrintable(QStringLiteral("\"%1\" cut at window width %2")
                                            .arg(label->property("text").toString()).arg(w)));
            }
        }

        // A fixed size wins over the window's.
        p.setInterfaceSize(QStringLiteral("130"));
        QTRY_COMPARE(side->width(), double(qRound(184 * 1.3)));
        p.setInterfaceSize(QStringLiteral("100"));
        QTRY_COMPARE(side->width(), 184.0);
        p.setInterfaceSize(QStringLiteral("auto"));
        m_window->resize(1280, 720);
        QTRY_COMPARE(side->width(), 184.0);
        call("goTop", "home");
    }

    // A gamepad and a TV remote walk the pages without a mouse
    // (docs/CONTROLLERS.md): the D-pad moves between controls and on into
    // the side bar, A opens, B goes back, LB/RB step through the pages, Y
    // searches. Button hints show only with a gamepad connected. The side
    // bar is the same on Settings, and an Android TV gets tabs instead.
    void gamepadWalksThePages()
    {
        InputRouter& input = m_core->input();
        using R = InputRouter;
        auto tap = [&](R::Button b) { input.press(b, true); input.press(b, false); QCoreApplication::processEvents(); };
        auto focused = [&]() { return m_window->activeFocusItem(); };
        auto inside = [](QQuickItem* item, const char* name) {
            for (QQuickItem* p = item; p; p = p->parentItem())
                if (p->objectName() == QLatin1String(name))
                    return true;
            return false;
        };
        call("goTop", "home");
        // goTop gives the focus to the page a moment later (callLater); on a
        // loaded CI machine that lands in the middle of the walk. Wait for it.
        QTest::qWait(50);
        QTRY_VERIFY(focused() && inside(focused(), "pages"));
        QCOMPARE(input.context(), QStringLiteral("browse"));
        // No button pictures on the screens (a manual in Settings instead).
        input.setGamepads(1, QStringLiteral("Test pad"));
        QVERIFY(!visibleItem(m_window->contentItem(), "pageHints"));

        // The D-pad: focus mode on, and every press lands on a control of
        // the pages that shows.
        input.setFocusMode(false);
        tap(R::Down);
        QVERIFY(input.focusMode());
        QVERIFY(focused() && inside(focused(), "pages"));
        for (R::Button b : {R::Down, R::Down, R::Right, R::Right, R::Up, R::Down}) {
            tap(b);
            QVERIFY(focused() && focused()->isVisible() && inside(focused(), "pages"));
        }
        shot("gamepad-home");
        // Left, again and again: on into the side bar. (On a short window
        // the walk above can have gone up into it already.)
        const bool fromThePage = !inside(focused(), "sideBar");
        for (int i = 0; i < 12 && !inside(focused(), "sideBar"); ++i)
            tap(R::Left);
        QVERIFY2(inside(focused(), "sideBar"), qPrintable(focused()->objectName()));
        // It comes in at the page shown, not at the button nearest.
        if (fromThePage)
            QCOMPARE(focused()->property("text").toString(), QStringLiteral("Home"));
        // Down the side bar to Library, and A opens it.
        for (int i = 0; i < 6 && focused()->property("text").toString() != QLatin1String("Library"); ++i) {
            tap(R::Down);
            QTest::qWait(5);
        }
        QCOMPARE(focused()->property("text").toString(), QStringLiteral("Library"));
        tap(R::A);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("library"));
        // B goes back.
        tap(R::B);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("home"));
        // RB / LB: the next and the previous page, in the side bar's order.
        tap(R::RB);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("discover"));
        tap(R::RB);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("library"));
        tap(R::LB);
        tap(R::LB);
        tap(R::LB);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("folders"));
        tap(R::RB);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("home"));
        // Y: the side bar's search field.
        tap(R::Y);
        QTRY_COMPARE(focused()->objectName(), QStringLiteral("sideSearch"));
        // The mouse ends focus mode.
        QTest::mouseMove(m_window, QPoint(600, 400));
        QTest::mouseMove(m_window, QPoint(640, 420));
        QTRY_VERIFY(!input.focusMode());

        // The gear opens Settings; the side bar stays as it was.
        QQuickItem* side = visibleItem(m_window->contentItem(), "sideBar");
        QVERIFY(side);
        const double sideWidth = side->width();
        QQuickItem* gear = visibleItem(m_window->contentItem(), "settingsButton");
        QVERIFY(gear);
        QVERIFY(QMetaObject::invokeMethod(gear, "clicked"));
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("settings"));
        QVERIFY(visibleItem(m_window->contentItem(), "sideBar"));
        QCOMPARE(side->width(), sideWidth);
        shot("gamepad-settings");
        // A drop-down opens on A and stays open (it opened on the press and
        // the release closed it again: Tomer's TV video, 2026-12-14).
        {
            QQuickItem* combo = nullptr;
            const auto all = m_window->findChildren<QQuickItem*>();
            for (QQuickItem* item : all)
                if (item->inherits("QQuickComboBox") && item->isVisible() && item->opacity() > 0) { combo = item; break; }
            QVERIFY(combo);
            combo->forceActiveFocus(Qt::TabFocusReason);
            QObject* popup = combo->property("popup").value<QObject*>();
            QVERIFY(popup && !popup->property("visible").toBool());
            // A closed one keeps its value: Down moves on (Tomer, PC,
            // 2026-12-15), the keyboard's arrow as the pad's.
            const int index = combo->property("currentIndex").toInt();
            QTest::keyClick(m_window, Qt::Key_Down);
            QCOMPARE(combo->property("currentIndex").toInt(), index);
            QVERIFY(!combo->hasActiveFocus());
            combo->forceActiveFocus(Qt::TabFocusReason);
            tap(R::Down);
            QCOMPARE(combo->property("currentIndex").toInt(), index);
            QVERIFY(!combo->hasActiveFocus());
            combo->forceActiveFocus(Qt::TabFocusReason);
            tap(R::A);
            QTRY_VERIFY(popup->property("visible").toBool());
            QTest::qWait(100);
            QVERIFY(popup->property("visible").toBool());
            tap(R::B);
            QTRY_VERIFY(!popup->property("visible").toBool());
        }
        QVERIFY(QMetaObject::invokeMethod(gear, "clicked"));
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("home"));

        // An Android TV: tabs at the top, no side bar, the gear among the
        // tabs; RB steps on to Settings after Local.
        input.setTvDevice(true);
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "tvBar"));
        QVERIFY(!visibleItem(m_window->contentItem(), "sideBar"));
        QVERIFY(visibleItem(m_window->contentItem(), "tvSettings"));
        QVERIFY(!visibleItem(m_window->contentItem(), "settingsButton"));
        shot("tv-tabs-home");
        call("goTop", "folders");
        tap(R::RB);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("settings"));
        // Down into a category's rows and up again: back on that category's
        // tab, not the one above the rows (Tomer, 2026-12-14: up from
        // Picture opened Torrents).
        {
            QQuickItem* cats = nullptr;
            QTRY_VERIFY((cats = visibleItem(m_window->contentItem(), "settingsCategories")));
            QObject* settings = cats->parentItem();
            QVERIFY(QMetaObject::invokeMethod(settings, "pick", Q_ARG(QVariant, 0)));
            QVERIFY(QMetaObject::invokeMethod(settings, "takeFocus"));
            QTRY_VERIFY(inside(focused(), "settingsCategories"));
            for (int i = 0; i < 4 && (inside(focused(), "settingsCategories") || inside(focused(), "tvBar")); ++i)
                tap(R::Down);
            QVERIFY(!inside(focused(), "settingsCategories"));
            tap(R::Down);
            for (int i = 0; i < 6 && !inside(focused(), "settingsCategories"); ++i)
                tap(R::Up);
            QVERIFY(inside(focused(), "settingsCategories"));
            QCOMPARE(settings->property("current").toInt(), 0);
            // On up to the tabs: the gear, the page shown.
            tap(R::Up);
            QTRY_COMPARE(focused()->objectName(), QStringLiteral("tvSettings"));
        }
        tap(R::RB);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("home"));
        // The D-pad reaches the tabs from the page.
        input.setFocusMode(false);
        tap(R::Down);
        for (int i = 0; i < 12 && !inside(focused(), "tvBar"); ++i)
            tap(R::Up);
        QVERIFY(inside(focused(), "tvBar"));
        QCOMPARE(focused()->objectName(), QStringLiteral("tvHome"));   // the page shown
        shot("tv-tabs-focus");
        input.setTvDevice(false);
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "sideBar"));

        input.setGamepads(0, QString());
        QVERIFY(!visibleItem(m_window->contentItem(), "pageHints"));
        call("goTop", "home");
        noWarnings();
    }

    // A TV's remote in the player (Tomer, 2026-12-25): "Load a subtitle file"
    // opens the app's own list, worked with the D-pad, Back in it goes a
    // folder up and never leaves the video; Back out of the player ends the
    // video, and Back on Home leaves the app.
    void tvBackAndFileList()
    {
        PlaybackSession& session = m_core->session();
        InputRouter& input = m_core->input();
        input.setTvDevice(true);
        const auto restore = qScopeGuard([&] { input.setTvDevice(false); m_target.setState(PlaybackState::Idle); call("goTop", "home"); });
        call("goTop", "home");
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("Films")));
        {
            QFile f(dir.filePath(QStringLiteral("Films/first.srt")));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        auto* list = qobject_cast<FileList*>(m_engine->rootContext()->contextProperty(QStringLiteral("fileList")).value<QObject*>());
        QVERIFY(list);
        list->setDrives({{QStringLiteral("Box"), dir.path()}});
        session.open(QUrl(QStringLiteral("http://127.0.0.1:1/film.mkv")));
        m_target.setState(PlaybackState::Playing);
        QTRY_VERIFY(!m_pages->isVisible());

        FilePicker* picker = nullptr;
        for (FilePicker* p : m_window->findChildren<FilePicker*>())
            if (p->title().contains(QLatin1String("subtitle")))
                picker = p;
        QVERIFY(picker);
        picker->open();
        QQuickItem* rows = nullptr;
        QTRY_VERIFY((rows = visibleItem(m_window->contentItem(), "fileRows")));
        QTRY_VERIFY(rows->hasActiveFocus());
        shot("tv-file-list");
        QTest::keyClick(m_window, Qt::Key_Return);   // into Films, onto the file after Up
        QTRY_COMPARE(list->folder(), dir.filePath(QStringLiteral("Films")));
        QTRY_COMPARE(rows->property("currentIndex").toInt(), 1);
        shot("tv-file-list-files");
        QTest::keyClick(m_window, Qt::Key_Back);
        QTRY_COMPARE(list->folder(), dir.path());
        QVERIFY(session.hasMedia());
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_COMPARE(rows->property("currentIndex").toInt(), 1);
        m_target.commands.clear();
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(!list->isOpen());
        QVERIFY2(m_target.commands.join(QLatin1Char(' ')).contains(QLatin1String("first.srt")), qPrintable(m_target.commands.join(QLatin1Char('|'))));
        QTRY_VERIFY(!visibleItem(m_window->contentItem(), "fileRows"));

        // Back: the bar, then the video, which stops.
        m_window->setProperty("controlsVisible", true);
        m_target.commands.clear();
        QTest::keyClick(m_window, Qt::Key_Back);
        QTRY_VERIFY(!m_window->property("controlsVisible").toBool());
        QVERIFY(!m_target.commands.contains(QStringLiteral("stop")));
        QTest::keyClick(m_window, Qt::Key_Back);
        QTRY_VERIFY(m_target.commands.contains(QStringLiteral("stop")));
        m_target.setState(PlaybackState::Idle);
        QTRY_VERIFY(m_pages->isVisible());
        QSignalSpy leave(m_pages, SIGNAL(leaveRequested()));
        call("goTop", "home");
        QTest::keyClick(m_window, Qt::Key_Back);
        QTRY_COMPARE(leave.count(), 1);
        noWarnings();
    }

    // An Android TV's Settings walked with the D-pad (Tomer, 2026-12-15:
    // rows past the palette were out of reach, the page did not scroll, Up
    // went straight to the tabs): OK on the gear and Down land on the first
    // category; in every category Down reaches each row in turn and the page
    // shows it whole, and Up goes back the same way to that category's tab.
    void tvSettingsWalk()
    {
        InputRouter& input = m_core->input();
        using R = InputRouter;
        auto tap = [&](R::Button b) { input.press(b, true); input.press(b, false); QCoreApplication::processEvents(); QTest::qWait(30); };
        input.setTvDevice(true);
        const auto back = qScopeGuard([&] { input.setTvDevice(false); call("goTop", "home"); });
        call("goTop", "home");
        QTest::qWait(50);
        QQuickItem* gear = nullptr;
        QTRY_VERIFY((gear = visibleItem(m_window->contentItem(), "tvSettings")));
        gear->forceActiveFocus(Qt::TabFocusReason);
        input.setFocusMode(true);
        tap(R::A);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("settings"));
        QTest::qWait(150);
        QQuickItem* panel = visibleItem(m_window->contentItem(), "settingsCategories")->parentItem();
        QVERIFY(panel);
        // Where the focus is: a category tab (by index) or a row (by title).
        auto rowOf = [&]() -> QQuickItem* {
            for (QQuickItem* f = m_window->activeFocusItem(); f; f = f->parentItem())
                if (f->property("revealWhole").toBool())
                    return f;
            return nullptr;
        };
        auto onTab = [&]() { QQuickItem* f = m_window->activeFocusItem(); return f && f->inherits("QQuickItemDelegate") && f->property("picked").isValid(); };
        if (!onTab())
            tap(R::Down);
        QVERIFY2(onTab(), "Down from the gear lands on a category tab");
        QCOMPARE(panel->property("current").toInt(), 0);
        // A remote's Right (as a key, the way Android TV sends it) moves one
        // tab, then Left comes back (Tomer, 2026-12-15: one press went from
        // Appearance to Storage).
        for (int i = 0; i < 3; ++i) {
            QTest::keyClick(m_window, Qt::Key_Right);
            QTest::qWait(30);
            QCOMPARE(panel->property("current").toInt(), i + 1);
        }
        for (int i = 3; i > 0; --i) {
            QTest::keyClick(m_window, Qt::Key_Left);
            QTest::qWait(30);
            QCOMPARE(panel->property("current").toInt(), i - 1);
        }
        QVERIFY(onTab());
        // Settings reopened (it starts again at the first tab) after a walk
        // to the sixth: Right still goes to the second, not on from the sixth.
        for (int i = 0; i < 6; ++i)
            tap(R::Right);
        QCOMPARE(panel->property("current").toInt(), 6);
        QVERIFY(QMetaObject::invokeMethod(panel, "pick", Q_ARG(QVariant, 0)));
        QVERIFY(QMetaObject::invokeMethod(panel, "takeFocus"));
        QTest::qWait(30);
        QTest::keyClick(m_window, Qt::Key_Right);
        QTest::qWait(30);
        QCOMPARE(panel->property("current").toInt(), 1);
        QTest::keyClick(m_window, Qt::Key_Left);
        QTest::qWait(30);
        QCOMPARE(panel->property("current").toInt(), 0);
        const int count = panel->property("groups").toList().size();
        QVERIFY(count >= 6);
        QQuickItem* flick = nullptr;
        for (int category = 0; category < count; ++category) {
            QCOMPARE(panel->property("current").toInt(), category);
            QStringList walked;
            for (int step = 0; step < 40; ++step) {
                tap(R::Down);
                QQuickItem* row = rowOf();
                if (!row)
                    break;
                const QString title = row->property("title").toString();
                if (!walked.isEmpty() && walked.last() == title)
                    break;   // the last row: Down stays
                walked << title;
                QTest::qWait(150);
                if (!flick)
                    for (QQuickItem* p = row; p; p = p->parentItem())
                        if (p->inherits("QQuickFlickable")) { flick = p; break; }
                QVERIFY(flick);
                const QRectF view = flick->mapRectToScene(QRectF(0, 0, flick->width(), flick->height()));
                const QRectF card = row->mapRectToScene(QRectF(0, 0, row->width(), row->height()));
                QVERIFY2(view.contains(card), qPrintable(QStringLiteral("row shows whole: ") + title));
            }
            qInfo() << "category" << category << walked;
            QVERIFY2(!walked.isEmpty(), "Down from the tab reaches the rows");
            // Up goes back row by row to the tab.
            for (int k = walked.size() - 2; k >= 0; --k) {
                tap(R::Up);
                QVERIFY(rowOf());
                QCOMPARE(rowOf()->property("title").toString(), walked.at(k));
            }
            // Back on the first row the page is all the way up: what sits
            // above it (the subtitle sample) shows again (Tomer, 2026-12-15).
            QTest::qWait(50);
            QCOMPARE(flick->property("contentY").toDouble(), flick->property("originY").toDouble());
            tap(R::Up);
            QVERIFY2(onTab(), "Up from the first row reaches the tabs");
            QCOMPARE(panel->property("current").toInt(), category);
            tap(R::Right);
        }
    }

    // An Android TV's palette row (Tomer, 2026-12-15): OK opens the tiles,
    // Down reaches them, OK on one keeps the focus there, and leaving folds
    // the row again.
    // A TV's Left and Right stay in their row: from Discover's first box,
    // Left goes to the type chips beside it, not up to the Discover tab
    // (Tomer, 2026-12-15).
    void tvLeftStaysInTheRow()
    {
        InputRouter& input = m_core->input();
        using R = InputRouter;
        auto tap = [&](R::Button b) { input.press(b, true); input.press(b, false); QCoreApplication::processEvents(); QTest::qWait(40); };
        input.setTvDevice(true);
        const auto back = qScopeGuard([&] { input.setTvDevice(false); call("goTop", "home"); });
        QVERIFY(QMetaObject::invokeMethod(m_pages, "openDiscover"));
        QTest::qWait(150);
        QQuickItem* box = visibleItem(m_window->contentItem(), "addonFilter");
        if (!box)
            box = visibleItem(m_window->contentItem(), "catalogPicker");
        QVERIFY(box);
        box->forceActiveFocus(Qt::TabFocusReason);
        input.setFocusMode(true);
        const double row = box->mapToScene(QPointF(0, box->height() / 2)).y();
        tap(R::Left);
        QQuickItem* now = m_window->activeFocusItem();
        QVERIFY(now && now != box);
        const QPointF at = now->mapToScene(QPointF(now->width() / 2, now->height() / 2));
        QVERIFY2(std::abs(at.y() - row) < box->height(), qPrintable(QStringLiteral("Left left the row, to %1").arg(now->objectName())));
        QVERIFY(at.x() < box->mapToScene(QPointF(0, 0)).x());
        // The top tabs end at the gear: Right there stays on it, and Left
        // at the first tab stays there.
        QQuickItem* gear = visibleItem(m_window->contentItem(), "tvSettings");
        QVERIFY(gear);
        gear->forceActiveFocus(Qt::TabFocusReason);
        tap(R::Right);
        QCOMPARE(m_window->activeFocusItem(), gear);
        QQuickItem* search = visibleItem(m_window->contentItem(), "tvSearch");
        QVERIFY(search);
        search->forceActiveFocus(Qt::TabFocusReason);
        tap(R::Left);
        QCOMPARE(m_window->activeFocusItem(), search);
    }

    // A TV's Home row ends in a See all tile: Right past the last poster
    // lights it, OK opens the whole list (Tomer, 2026-12-15).
    void tvSeeAllTile()
    {
        InputRouter& input = m_core->input();
        using R = InputRouter;
        auto tap = [&](R::Button b) { input.press(b, true); input.press(b, false); QCoreApplication::processEvents(); QTest::qWait(40); };
        input.setTvDevice(true);
        const auto back = qScopeGuard([&] { input.setTvDevice(false); call("goTop", "home"); });
        call("goTop", "home");
        QTest::qWait(150);
        QQuickItem* list = nullptr;
        QTRY_VERIFY((list = visibleItem(m_window->contentItem(), "posterRowList")) && list->property("count").toInt() > 0);
        QVERIFY(list->property("seeAllTile").toBool());
        list->forceActiveFocus(Qt::TabFocusReason);
        input.setFocusMode(true);
        const int count = list->property("count").toInt();
        for (int i = 0; i < count + 2; ++i)
            tap(R::Right);
        QVERIFY(list->property("onSeeAll").toBool());
        QVERIFY(list->hasActiveFocus());
        tap(R::Left);
        QVERIFY(!list->property("onSeeAll").toBool());
        tap(R::Right);
        QVERIFY(list->property("onSeeAll").toBool());
        tap(R::A);
        QTRY_COMPARE(m_pages->property("shownPage").toString(), QStringLiteral("discover"));
    }

    void tvPaletteTilesKeepFocus()
    {
        InputRouter& input = m_core->input();
        using R = InputRouter;
        auto tap = [&](R::Button b) { input.press(b, true); input.press(b, false); QCoreApplication::processEvents(); QTest::qWait(40); };
        const QString theme = m_core->preferences().colorMode();
        const QVariantMap edits = m_core->preferences().colorEdits();
        input.setTvDevice(true);
        const auto back = qScopeGuard([&] { input.setTvDevice(false); m_core->preferences().setTheme(theme, edits); call("goTop", "home"); });
        call("openSettingsAt", "Appearance");
        QTest::qWait(100);
        QQuickItem* row = visibleItem(m_window->contentItem(), "colorPalettes");
        QVERIFY(row);
        QQuickItem* opener = nullptr;   // the row's own button (its name)
        for (QQuickItem* c : row->childItems())
            if (c->inherits("QQuickAbstractButton")) opener = c;
        QVERIFY(opener);
        opener->forceActiveFocus(Qt::TabFocusReason);
        input.setFocusMode(true);
        tap(R::A);
        QTRY_VERIFY(row->property("tvOpen").toBool());
        tap(R::Down);
        auto onTile = [&]() { QQuickItem* f = m_window->activeFocusItem(); return f && f->objectName().startsWith(QLatin1String("palette-")); };
        QVERIFY2(onTile(), "Down from the open row's name reaches a tile");
        tap(R::Right);
        QVERIFY(onTile());
        const QString picked = m_window->activeFocusItem()->objectName();
        tap(R::A);
        QTest::qWait(100);
        QVERIFY2(onTile(), "OK on a tile keeps the focus on the tiles");
        QCOMPARE(m_window->activeFocusItem()->objectName(), picked);
        QVERIFY(row->property("tvOpen").toBool());
        for (int i = 0; i < 4 && onTile(); ++i)
            tap(R::Down);
        QVERIFY(!onTile());
        QTRY_VERIFY(!row->property("tvOpen").toBool());
    }

    // An Android TV (Tomer, 2026-12-14): the Continue Watching cards have
    // no X; OK held opens their options (Remove, Cancel).
    void tvHoldOkOpensCardOptions()
    {
        InputRouter& input = m_core->input();
        using R = InputRouter;
        input.setTvDevice(true);
        const auto back = qScopeGuard([&] { input.setTvDevice(false); call("goTop", "home"); });
        call("goTop", "home");
        QTest::qWait(50);
        const qsizetype before = m_core->library().continueWatching().size();
        if (before == 0)
            QSKIP("nothing to go on with here");
        QQuickItem* card = nullptr;
        QTRY_VERIFY((card = visibleItem(m_window->contentItem(), "continueCard")));
        // The row of cards has the focus (a TV's Home starts there).
        QQuickItem* row = card->parentItem();
        while (row && !row->inherits("QQuickListView"))
            row = row->parentItem();
        QVERIFY(row);
        row->forceActiveFocus();
        QObject* options = m_window->findChild<QObject*>(QStringLiteral("continueOptions"));
        QVERIFY(options);
        input.press(R::A, true);
        QTRY_VERIFY(options->property("visible").toBool());
        input.press(R::A, false);
        QVERIFY(options->property("visible").toBool());
        // Remove has the focus; the arrows reach Cancel, and A on it closes
        // the options with the card kept (later tests use it).
        QTRY_COMPARE(m_window->activeFocusItem()->objectName(), QStringLiteral("continueRemove"));
        input.press(R::Down, true);
        input.press(R::Down, false);
        input.press(R::A, true);
        input.press(R::A, false);
        QTRY_VERIFY(!options->property("visible").toBool());
        QCOMPARE(m_core->library().continueWatching().size(), before);
        noWarnings();
    }

    // A movie's streams are never a small list stuck under the details
    // (Tomer, 2026-12-21): a panel at the side on a PC and a TV, the
    // details and the streams on one long page on a phone held upright.
    void streamsHaveRoom()
    {
        InputRouter& input = m_core->input();
        using R = InputRouter;
        auto tap = [&](R::Button b) { input.press(b, true); input.press(b, false); QCoreApplication::processEvents(); QTest::qWait(20); };
        auto inside = [&](const char* name) {
            for (QQuickItem* p = m_window->activeFocusItem(); p; p = p->parentItem())
                if (p->objectName() == QLatin1String(name))
                    return true;
            return false;
        };
        const QSize usual = m_window->size();
        const QSize smallest = m_window->minimumSize();
        const auto back = qScopeGuard([&] {
            input.setTvDevice(false);
            m_window->setProperty("phoneLayout", false);
            m_window->setMinimumSize(smallest);
            m_window->resize(usual);
            QMetaObject::invokeMethod(m_window, "settleScale");
            m_pages->setProperty("streamSort", QStringLiteral("best"));
            call("goTop", "home");
        });
        QQuickItem* detail = nullptr;
        QQuickItem* streams = nullptr;
        QQuickItem* list = nullptr;
        auto open = [&] {
            call("goTop", "home");
            QTRY_COMPARE(rows("homeRows").value(0).toMap().value("items").toList().size(), 2);
            QVERIFY(QMetaObject::invokeMethod(&m_core->browser(), "openRowItem", Q_ARG(bool, false), Q_ARG(int, 0), Q_ARG(int, 1)));
            call("go", "detail");
            QTRY_VERIFY(!m_core->browser().detailLoading());
            QTRY_VERIFY((detail = visibleItem(m_window->contentItem(), "detailPage")));
            QVERIFY(QMetaObject::invokeMethod(detail, "askForStreams"));
            QTRY_COMPARE(m_core->browser().streams().size(), 30);
            QTRY_VERIFY((streams = visibleItem(m_window->contentItem(), "movieStreams")));
            QTRY_VERIFY((list = visibleItem(streams, "streamRows")));
            QTRY_COMPARE(list->property("count").toInt(), 30);
            QTest::qWait(50);
        };
        auto edges = [&](QQuickItem* item) { return item->mapRectToScene(QRectF(0, 0, item->width(), item->height())); };
        auto row = [&] { return list->property("currentItem").value<QQuickItem*>(); };

        for (const bool tv : {false, true}) {
            input.setTvDevice(tv);
            QTest::qWait(50);
            open();
            if (QTest::currentTestFailed()) return;
            shot(tv ? QStringLiteral("streams-tv") : QStringLiteral("streams-pc"));
            QVERIFY(visibleItem(detail, "streamPanel"));
            QQuickItem* play = visibleItem(detail, "playBest");
            QVERIFY(play);
            QVERIFY(edges(streams).left() > edges(play).right());
            QVERIFY(edges(list).height() > m_window->height() * 0.6);
            // The rows, then the details at their left, and back.
            input.setFocusMode(true);
            list->forceActiveFocus(Qt::TabFocusReason);
            tap(R::Left);
            QVERIFY2(inside("detailWords"), qPrintable(m_window->activeFocusItem()->objectName()));
            for (int i = 0; i < 5 && !inside("movieStreams"); ++i)
                tap(R::Right);
            QVERIFY(inside("movieStreams"));
            // Down to the last row, whole on the screen.
            list->forceActiveFocus(Qt::TabFocusReason);
            for (int i = 0; i < 30; ++i)
                tap(R::Down);
            QCOMPARE(list->property("currentIndex").toInt(), 29);
            QTRY_VERIFY(row() && edges(row()).bottom() <= m_window->height() + 1);
            // Up past the first row: the sort.
            for (int i = 0; i < 29; ++i)
                tap(R::Up);
            QCOMPARE(list->property("currentIndex").toInt(), 0);
            QTRY_VERIFY(row() && edges(row()).top() >= edges(list).top());   // the list glides there
            tap(R::Up);
            QVERIFY2(inside("streamSort"), qPrintable(m_window->activeFocusItem()->objectName()));
        }
        input.setTvDevice(false);

        m_window->setMinimumSize(QSize(0, 0));
        m_window->setProperty("phoneLayout", true);
        m_window->resize(412, 915);
        QTRY_COMPARE(m_window->width(), 412);
        QVERIFY(QMetaObject::invokeMethod(m_window, "settleScale"));
        open();
        if (QTest::currentTestFailed()) return;
        input.setFocusMode(false);
        shot(QStringLiteral("streams-phone"));
        QVERIFY(!visibleItem(detail, "streamPanel"));
        QVERIFY(detail->property("longPage").toBool());
        QCOMPARE(streams->property("scroll").toDouble(), 0.0);
        // A swipe that starts on the movie's words moves the whole page.
        QQuickItem* play = visibleItem(detail, "playBest");
        QVERIFY(play);
        const double playAt = edges(play).top();
        const QPoint from(300, int(playAt) - 20);
        QTest::mousePress(m_window, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 10; ++i)
            QTest::mouseMove(m_window, from - QPoint(0, i * 10), 16);
        QTest::qWait(150);   // held still: no throw
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, from - QPoint(0, 100));
        QTRY_VERIFY(!list->property("moving").toBool());
        QVERIFY2(edges(play).top() < playAt - 40, "the page did not move with the swipe");
        // Further down the sort stays at the page's top.
        auto down = [&](double y) { QVERIFY(QMetaObject::invokeMethod(streams, "scrollTo", Q_ARG(QVariant, y))); };
        down(streams->property("topRoom").toDouble() + 400);
        QQuickItem* sort = visibleItem(streams, "streamSort");
        QVERIFY(sort);
        QVERIFY(edges(sort).top() >= edges(streams).top() - 1 && edges(sort).top() < edges(streams).top() + 20);
        shot(QStringLiteral("streams-phone-down"));
        // Another add-on's answer does not throw the page back up.
        const double at = streams->property("scroll").toDouble();
        QVERIFY(at > 400);
        QVERIFY(QMetaObject::invokeMethod(streams, "refresh"));
        QTest::qWait(50);
        QVERIFY2(std::abs(streams->property("scroll").toDouble() - at) < 2, qPrintable(QString::number(streams->property("scroll").toDouble())));
        // Another order starts at its first row, the bar still at the top.
        m_pages->setProperty("streamSort", QStringLiteral("smallest"));
        QTest::qWait(50);
        QVERIFY(std::abs(streams->property("scroll").toDouble() - streams->property("topRoom").toDouble()) < 2);
        // The last row clears the tab bar.
        for (int i = 0; i < 12; ++i)
            down(1e6);
        QQuickItem* last = nullptr;
        QVERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, last), Q_ARG(int, 29)));
        QVERIFY(last);
        QVERIFY(edges(last).bottom() <= edges(visibleItem(m_window->contentItem(), "tabBar")).top() + 1);
        shot(QStringLiteral("streams-phone-end"));
        // A gamepad on a phone: down the rows, each one clear of the bar and
        // the tabs, and back up to Play, the page at its top again.
        input.setFocusMode(true);
        list->setProperty("currentIndex", 0);
        list->forceActiveFocus(Qt::TabFocusReason);
        for (int i = 0; i < 12; ++i) {
            tap(R::Down);
            QVERIFY(row() && edges(row()).bottom() <= edges(visibleItem(m_window->contentItem(), "tabBar")).top() + 1);
        }
        for (int i = 0; i < 12; ++i) {
            tap(R::Up);
            QVERIFY(row() && edges(row()).top() >= edges(sort).bottom() - 1);
        }
        for (int i = 0; i < 4 && !inside("detailHeader"); ++i)
            tap(R::Up);
        QVERIFY2(inside("detailHeader"), qPrintable(m_window->activeFocusItem()->objectName()));
        QTRY_COMPARE(streams->property("scroll").toDouble(), 0.0);
        noWarnings();
    }

    // Android phones, portrait and landscape (logical px of a typical
    // 6.7 inch phone). The window is narrower than the desktop's 640 minimum
    // there; on 2026-12-07 the page header, Settings' palettes and its rows
    // ran off the right edge of a phone.
    void phoneSizesFitTheScreen()
    {
        Preferences& p = m_core->preferences();
        p.setInterfaceSize(QStringLiteral("auto"));
        m_window->setMinimumSize(QSize(0, 0));   // Main.qml drops the minimum on Android
        m_window->setProperty("phoneLayout", true);   // as on an Android phone
        struct Size { const char* name; int w, h; bool upright; };
        for (const Size& size : {Size{"phone-portrait-412x915", 412, 915, true}, Size{"phone-landscape-915x412", 915, 412, false}}) {
            m_window->resize(size.w, size.h);
            QTRY_COMPARE(m_window->width(), size.w);
            // The scale and the pages' size settle 200 ms after the last
            // step of a resize; on macOS a resize can come in several steps,
            // so settle now (0.4.3 made the pages wait too).
            QVERIFY(QMetaObject::invokeMethod(m_window, "settleScale"));
            QTest::qWait(50);
            // Upright: the tab bar at the foot, no side bar. Sideways: the
            // side bar's icons only.
            QCOMPARE(visibleItem(m_window->contentItem(), "tabBar") != nullptr, size.upright);
            QQuickItem* side = visibleItem(m_window->contentItem(), "sideBar");
            QCOMPARE(side != nullptr, !size.upright);
            if (side)
                QVERIFY(side->width() <= 64);
            for (const char* top : {"home", "discover", "library", "addons", "downloads", "more"}) {
                call("goTop", top);
                shot(QString::fromLatin1(size.name) + QLatin1Char('-') + QString::fromLatin1(top));
                QQuickItem* header = visibleItem(m_window->contentItem(), "pageHeader");
                QVERIFY(header);
                QVERIFY2(rightEdge(header) <= size.w + 1, qPrintable(QStringLiteral("header to %1 on %2").arg(rightEdge(header)).arg(size.name)));
                // The gear at the top right of every page, the search button
                // beside it on Home, Discover and Library (upright, as the
                // phone mock-ups) or on every page (sideways), inside the
                // screen.
                const bool searchHere = !size.upright || QByteArray(top) == "home" || QByteArray(top) == "discover" || QByteArray(top) == "library";
                for (const char* name : {"headerSearch", "settingsButton"}) {
                    QQuickItem* button = visibleItem(m_window->contentItem(), name);
                    if (!searchHere && QByteArray(name) == "headerSearch") {
                        QVERIFY2(!button, name);
                        continue;
                    }
                    QVERIFY2(button, name);
                    QVERIFY2(rightEdge(button) <= size.w + 1, qPrintable(QStringLiteral("%1 to %2 on %3").arg(QString::fromLatin1(name)).arg(rightEdge(button)).arg(size.name)));
                }
            }
            // The search page: its field inside the screen.
            QVERIFY(QMetaObject::invokeMethod(m_pages, "openSearch"));
            QQuickItem* search = nullptr;
            QTRY_VERIFY((search = visibleItem(m_window->contentItem(), "globalSearch")));
            QVERIFY2(rightEdge(search) <= size.w + 1, qPrintable(QStringLiteral("search to %1 on %2").arg(rightEdge(search)).arg(size.name)));
            shot(QString::fromLatin1(size.name) + QStringLiteral("-search"));
            // A film's details: both buttons inside the screen; upright,
            // Library is a round icon button beside Find Streams (phone
            // mock-up, 2026-12-13).
            call("goTop", "home");
            QVERIFY(QMetaObject::invokeMethod(&m_core->browser(), "openRowItem", Q_ARG(bool, false), Q_ARG(int, 0), Q_ARG(int, 0)));
            call("go", "detail");
            QTRY_VERIFY(!m_core->browser().detailLoading());
            QTest::qWait(100);
            shot(QString::fromLatin1(size.name) + QStringLiteral("-detail"));
            QQuickItem* find = visibleItem(m_window->contentItem(), "findStreams");
            QQuickItem* save = visibleItem(m_window->contentItem(), "libraryButton");
            QVERIFY(find && save);
            QVERIFY2(rightEdge(find) <= size.w + 1 && rightEdge(save) <= size.w + 1, qPrintable(QStringLiteral("detail buttons to %1 on %2").arg(rightEdge(save)).arg(size.name)));
            // Library says its words everywhere (Tomer, 2026-12-15); Watched
            // stays a round eye on a phone.
            if (size.upright) {
                QVERIFY(save->width() > save->height());
                if (QQuickItem* watched = visibleItem(m_window->contentItem(), "movieWatched"))
                    QCOMPARE(watched->width(), watched->height());
            }
            // Upright, Discover's filters wait behind a Filters button.
            call("goTop", "discover");
            QCOMPARE(visibleItem(m_window->contentItem(), "filtersButton") != nullptr, size.upright);
            QCOMPARE(visibleItem(m_window->contentItem(), "filterRow") != nullptr, !size.upright);
            QVERIFY(QMetaObject::invokeMethod(m_window, "toggleSettings"));
            shot(QString::fromLatin1(size.name) + QStringLiteral("-settings"));
            QVERIFY2(paletteRightEdge() <= size.w + 1, qPrintable(QStringLiteral("palettes to %1 on %2").arg(paletteRightEdge()).arg(size.name)));
            QVERIFY(QMetaObject::invokeMethod(m_window, "toggleSettings"));
            noWarnings();
        }

        // The phone player: no speaker or full screen button, Rotate
        // instead, and big buttons in the middle.
        m_window->resize(915, 412);   // a phone held sideways, as videos usually are
        QTRY_COMPARE(m_window->width(), 915);
        QVERIFY(QMetaObject::invokeMethod(m_window, "settleScale"));
        PlaybackSession& session = m_core->session();
        session.openPath(QStringLiteral("http://127.0.0.1:1/clip.mkv"));
        m_target.startPlaying(600);
        QTRY_VERIFY(session.hasMedia());
        QTRY_VERIFY(!m_pages->isVisible());
        m_window->setProperty("controlsVisible", true);
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "phoneCenterControls"));
        QVERIFY(visibleItem(m_window->contentItem(), "rotateButton"));
        QVERIFY(!visibleItem(m_window->contentItem(), "volumeButton"));
        QVERIFY(!visibleItem(m_window->contentItem(), "playPause"));
        shot(QStringLiteral("phone-player"));
        // The volume button: muted, 100% and 150% in turn (mock-up 13c).
        QQuickItem* phoneVolume = visibleItem(m_window->contentItem(), "phoneVolume");
        QVERIFY(phoneVolume);
        session.setVolume(100);
        QVERIFY(QMetaObject::invokeMethod(phoneVolume, "clicked"));
        QTRY_COMPARE(session.volume(), 150.0);
        QVERIFY(QMetaObject::invokeMethod(phoneVolume, "clicked"));
        QTRY_VERIFY(session.muted());
        QVERIFY(QMetaObject::invokeMethod(phoneVolume, "clicked"));
        QTRY_VERIFY(!session.muted());
        QCOMPARE(session.volume(), 100.0);
        // Rotate: turns with the phone, then fixed sideways, then fixed
        // upright, and round again (Tomer, 2026-12-13).
        QCOMPARE(m_window->property("playWay").toString(), QStringLiteral("auto"));
        QQuickItem* rotate = visibleItem(m_window->contentItem(), "rotateButton");
        QVERIFY(QMetaObject::invokeMethod(rotate, "clicked"));
        QCOMPARE(m_window->property("playWay").toString(), QStringLiteral("landscape"));
        QVERIFY(QMetaObject::invokeMethod(rotate, "clicked"));
        QCOMPARE(m_window->property("playWay").toString(), QStringLiteral("portrait"));
        QVERIFY(QMetaObject::invokeMethod(rotate, "clicked"));
        QCOMPARE(m_window->property("playWay").toString(), QStringLiteral("auto"));
        // The top row's gear opens the player settings as a sheet inside
        // the screen: Speed and Picture each on one line, then More picture
        // settings, which swaps it for the picture's sheet, and back.
        QVERIFY(visibleItem(m_window->contentItem(), "phoneTopBar"));
        QVERIFY(QMetaObject::invokeMethod(visibleItem(m_window->contentItem(), "phoneSettingsButton"), "clicked"));
        QQuickItem* sheet = nullptr;
        QTRY_VERIFY((sheet = visibleItem(m_window->contentItem(), "settingsPopup")));
        const QRectF onScreen = sheet->mapRectToScene(QRectF(0, 0, sheet->width(), sheet->height()));
        QVERIFY2(onScreen.left() >= -1 && onScreen.right() <= m_window->width() + 1 && onScreen.top() >= -1
                 && onScreen.bottom() <= m_window->height() + 1, "settings sheet off the screen");
        for (const char* chip : {"speedChip", "fitChip"}) {
            const QList<QQuickItem*> line = visibleItems(sheet, chip);
            QVERIFY2(line.size() >= 3, chip);
            for (QQuickItem* item : line) {
                QCOMPARE(item->mapToScene(QPointF(0, 0)).y(), line.first()->mapToScene(QPointF(0, 0)).y());
                QVERIFY(rightEdge(item) <= onScreen.right() + 1);
            }
        }
        QVERIFY(!visibleItem(m_window->contentItem(), "shortcutsItem"));
        shot(QStringLiteral("phone-player-settings"));
        QVERIFY(QMetaObject::invokeMethod(visibleItem(m_window->contentItem(), "pictureItem"), "clicked"));
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "picturePanel"));
        shot(QStringLiteral("phone-player-picture"));
        QVERIFY(QMetaObject::invokeMethod(visibleItem(m_window->contentItem(), "picturePanel"), "backRequested"));
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "settingsPopup"));
        QVERIFY(QMetaObject::invokeMethod(visibleItem(m_window->contentItem(), "controlBar"), "closePanel"));
        // A double tap's cue counts the seconds.
        QVERIFY(QMetaObject::invokeMethod(m_window, "seekTap", Q_ARG(QVariant, 1), Q_ARG(QVariant, QPointF(700, 200))));
        QVERIFY(QMetaObject::invokeMethod(m_window, "seekTap", Q_ARG(QVariant, 1), Q_ARG(QVariant, QPointF(700, 200))));
        QCOMPARE(m_window->property("tapTotal").toInt(), 20);
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "tapTotal"));
        // Netflix style: while the taps seek only the mark shows; the rest
        // of the controls step aside and come back as they were.
        m_window->setProperty("controlsVisible", true);
        // The mark is the Forward button itself: it stays, Play goes.
        QTRY_VERIFY(!visibleItem(m_window->contentItem(), "phoneTopBar"));
        QTRY_COMPARE(m_window->findChild<QQuickItem*>(QStringLiteral("phonePlayPause"))->opacity(), 0.0);
        QCOMPARE(visibleItem(m_window->contentItem(), "tapTotal")->property("text").toString(), QStringLiteral("20"));
        shot(QStringLiteral("phone-player-double-tap"));
        QTRY_VERIFY_WITH_TIMEOUT(visibleItem(m_window->contentItem(), "phoneTopBar"), 3000);
        // Back to the pages sideways: no logo and no play button in the
        // side bar (it ran into Downloads); the way back is in the header.
        QVERIFY(QMetaObject::invokeMethod(m_window, "toggleBrowse"));
        QTRY_VERIFY(m_pages->isVisible());
        QVERIFY(!visibleItem(m_window->contentItem(), "sideLogo"));
        QVERIFY(!visibleItem(m_window->contentItem(), "backToVideoCompact"));
        QVERIFY(visibleItem(m_window->contentItem(), "tabBackToVideo"));
        shot(QStringLiteral("phone-pages-while-playing"));
        QVERIFY(QMetaObject::invokeMethod(m_window, "toggleBrowse"));
        QTRY_VERIFY(!m_pages->isVisible());
        // The X beside Back closes the video.
        m_window->setProperty("controlsVisible", true);
        QQuickItem* closeButton = nullptr;
        QTRY_VERIFY((closeButton = visibleItem(m_window->contentItem(), "phoneClose")));
        QVERIFY(QMetaObject::invokeMethod(closeButton, "clicked"));
        m_target.setState(PlaybackState::Idle);   // as the player answers a stop
        QTRY_VERIFY(!session.hasMedia());
        QCOMPARE(m_window->property("playWay").toString(), QStringLiteral("auto"));
        session.setFullScreen(false);
        noWarnings();

        m_window->setProperty("phoneLayout", false);
        m_window->setMinimumSize(QSize(640, 360));
        m_window->resize(1280, 720);
        QTRY_COMPARE(m_window->width(), 1280);
        call("goTop", "home");
    }

    // While the window is dragged bigger, the interface scale and the poster
    // sizes change many times a second. A poster keeps showing its picture
    // through that, and gets a sharper decode once the size settles (it used
    // to go blank on every step, showing only its name).
    void postersStayDuringAResize()
    {
        call("goTop", "home");
        QQuickItem* heroPoster = m_window->findChild<QQuickItem*>(QStringLiteral("heroPoster"));
        QVERIFY(heroPoster);
        QTRY_COMPARE(heroPoster->property("status").toInt(), 1);   // Image.Ready
        const int before = heroPoster->property("neededWidth").toInt();
        auto decoded = [&] {
            return heroPoster->property("image").value<QQuickItem*>()->property("sourceSize").toSize().width();
        };
        const int firstDecode = decoded();
        QQuickItem* pages = m_window->findChild<QQuickItem*>(QStringLiteral("pages"));
        QVERIFY(pages);
        const qreal pagesWidth = pages->width();
        for (int w = 1280, h = 720; w <= 2560; w += 64, h += 36) {
            m_window->resize(w, h);
            QTest::qWait(30);
            QCOMPARE(heroPoster->property("status").toInt(), 1);
            // The pages keep their size while the edge moves (laid out once at the end).
            QCOMPARE(pages->width(), pagesWidth);
        }
        QTRY_COMPARE(pages->width(), qreal(m_window->width()));
        QCOMPARE(pages->height(), qreal(m_window->height()));
        QTRY_VERIFY(heroPoster->property("neededWidth").toInt() > before);
        // Settled: the decode fits the shown width (no more than a quarter
        // under it, no more than twice over), and the old one let go.
        const int needed = heroPoster->property("neededWidth").toInt();
        QTRY_VERIFY2(decoded() * 1.25 >= needed && decoded() <= needed * 2,
                     qPrintable(QStringLiteral("decoded %1, shown %2, first %3").arg(decoded()).arg(needed).arg(firstDecode)));
        QCOMPARE(heroPoster->property("status").toInt(), 1);
        QVERIFY(heroPoster->property("widthA").toInt() == 0 || heroPoster->property("widthB").toInt() == 0);
        m_window->resize(1280, 720);
        QTRY_COMPARE(m_window->findChild<QQuickItem*>(QStringLiteral("sideBar"))->width(), 184.0);
        noWarnings();
    }

    // A stream stuck on "Looking for peers…" has a way out: Close (and
    // Back) show while it opens, and Close stops it.
    void closeWhileLookingForPeers()
    {
        PlaybackSession& session = m_core->session();
        m_window->setProperty("browseVisible", false);
        session.openPath(QStringLiteral("http://127.0.0.1:1/peers.mkv"));   // the fake player keeps it opening
        QTRY_VERIFY(session.loading());
        QVERIFY(!session.hasMedia());
        StreamStatus status;
        status.phase = StreamPhase::FindingPeers;
        status.source = session.source();
        session.setStreamStatus(status);
        QQuickItem* close = m_window->findChild<QQuickItem*>(QStringLiteral("closeVideo"));
        QQuickItem* back = m_window->findChild<QQuickItem*>(QStringLiteral("backToPages"));
        QVERIFY(close && back);
        QTRY_VERIFY(close->isVisible() && close->isEnabled());
        QVERIFY(back->isVisible() && back->isEnabled());
        shot("looking-for-peers");
        // A phone: Back and X in the player's top row, under the status
        // bar, not the desktop's corner pill.
        m_window->setProperty("phoneLayout", true);
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "phoneClose"));
        QVERIFY(visibleItem(m_window->contentItem(), "phoneBack"));
        QVERIFY(!close->isVisible());
        QVERIFY(!visibleItem(m_window->contentItem(), "phoneSettingsButton"));
        shot("phone-looking-for-peers");
        m_window->setProperty("phoneLayout", false);
        QTRY_VERIFY(close->isVisible());
        m_target.commands.clear();
        QVERIFY(QMetaObject::invokeMethod(close, "clicked"));
        QVERIFY(m_target.sent(QStringLiteral("stop")));
        m_target.setState(PlaybackState::Idle);   // as the player answers a stop
        QTRY_VERIFY(!session.loading() && !session.hasMedia());
        QTRY_VERIFY(!close->isVisible());
        call("goTop", "home");
        noWarnings();
    }

    void playerKeys()
    {
        PlaybackSession& session = m_core->session();
        QQuickItem* video = m_window->findChild<QQuickItem*>(QStringLiteral("videoSurface"));
        QVERIFY(video);
        session.openPath(QStringLiteral("http://127.0.0.1:1/clip.mkv"));
        m_target.startPlaying(600);
        QTRY_VERIFY(session.hasMedia());
        QTRY_VERIFY(!m_pages->isVisible());   // the video shows
        m_target.commands.clear();

        // Space: a tap pauses; held, the video plays at 2x until let go
        // (and the toast says so), then at the speed it had.
        QTest::keyClick(m_window, Qt::Key_Space);
        QVERIFY(!m_target.sent(QStringLiteral("keydown %1").arg(int(Qt::Key_Space))));
        QTRY_VERIFY(m_target.sent(QStringLiteral("pause")));
        m_target.setState(PlaybackState::Playing);
        m_target.commands.clear();
        QTest::keyPress(m_window, Qt::Key_Space);
        QTRY_VERIFY(m_target.sent(QStringLiteral("speed 2")));
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "osdToast"));
        QTest::keyRelease(m_window, Qt::Key_Space);
        QTRY_COMPARE(m_target.last(), QStringLiteral("speed 1"));
        QVERIFY(!m_target.sent(QStringLiteral("pause")));
        // A: Original, Crop to screen, Fit to screen, Original; the next
        // video starts with the last one.
        m_target.commands.clear();
        QTest::keyClick(m_window, Qt::Key_A);
        QCOMPARE(session.screenFit(), QStringLiteral("crop"));
        QTest::keyClick(m_window, Qt::Key_A);
        QCOMPARE(session.screenFit(), QStringLiteral("stretch"));
        QVERIFY(m_target.sent(QStringLiteral("screenFit stretch")));
        QVERIFY(!m_target.sent(QStringLiteral("keydown %1").arg(int(Qt::Key_A))));
        QTest::keyClick(m_window, Qt::Key_A);
        QCOMPARE(session.screenFit(), QString());
        // Copy Link puts the address on the clipboard; VLC gets the link,
        // the time and the title (no VLC on this machine: no button).
        ExternalPlayer& elsewhere = m_core->externalPlayer();
        QCOMPARE(elsewhere.link(), QStringLiteral("http://127.0.0.1:1/clip.mkv"));
        QVERIFY(elsewhere.copyLink());
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("http://127.0.0.1:1/clip.mkv"));
        QCOMPARE(ExternalPlayer::vlcArguments(QStringLiteral("http://x/a.mkv"), 75.6, QStringLiteral("A")),
                 (QStringList{QStringLiteral("--start-time=75"), QStringLiteral("--meta-title=A"), QStringLiteral("http://x/a.mkv")}));
        QCOMPARE(elsewhere.canOpen(), !ExternalPlayer::findVlc().isEmpty());
        // Every other key goes to the player's own bindings; the window acts on none.
        for (int key : {Qt::Key_B, Qt::Key_P, Qt::Key_BracketRight, Qt::Key_I}) {
            QTest::keyClick(m_window, Qt::Key(key));
            QVERIFY(m_target.sent(QStringLiteral("keydown %1").arg(key)));
        }
        QVERIFY(!m_pages->isVisible());
        QVERIFY(!m_window->property("settingsVisible").toBool());
        QCOMPARE(session.speed(), 1.0);

        // What the player's keys change shows in the window.
        m_target.requestAppAction(QStringLiteral("stats"));
        QVERIFY(m_window->property("statsVisible").toBool());
        // B over the video shows the pages; B on the pages goes back.
        m_target.requestAppAction(QStringLiteral("browse"));
        QTRY_VERIFY(m_pages->isVisible());
        QTest::keyClick(m_window, Qt::Key_B);
        QTRY_VERIFY(!m_pages->isVisible());
        m_target.changeSetting(QStringLiteral("speed"), 1.5);
        QCOMPARE(session.speed(), 1.5);

        // A video with chapters gets the next-track button and the list.
        emit m_target.chaptersChanged({{0, QStringLiteral("Intro")}, {30, QStringLiteral("Song")}, {60, QString()}});
        QQuickItem* next = m_window->findChild<QQuickItem*>(QStringLiteral("nextTrack"));
        QQuickItem* list = m_window->findChild<QQuickItem*>(QStringLiteral("trackList"));
        QVERIFY(next && list);
        QTRY_VERIFY(next->isVisible() && list->isVisible());
        m_window->setProperty("controlsVisible", true);
        QTest::qWait(250);  // the bar fades in
        m_target.commands.clear();
        QTest::mouseClick(m_window, Qt::LeftButton, {}, next->mapToScene(QPointF(next->width() / 2, next->height() / 2)).toPoint());
        QTRY_COMPARE(m_target.last(), QStringLiteral("chapter 1"));
        shot("player");
        auto click = [this](const char* name) {
            QQuickItem* item = visibleItem(m_window->contentItem(), name);
            QVERIFY2(item, name);
            QTest::mouseClick(m_window, Qt::LeftButton, {}, item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
        };
        auto visible = [this](const char* name) {
            return visibleItem(m_window->contentItem(), name) != nullptr;
        };

        m_window->setProperty("controlsVisible", true);
        QTest::qWait(250);  // the bar fades in
        // Each button opens its panel above the bar; the same button closes
        // it, another switches. Esc and a click on the picture close it too,
        // without reaching the player.
        click("trackList");
        QTRY_VERIFY(visible("chaptersPanel"));
        shot("player-chapters");
        click("trackList");
        QTRY_VERIFY(!visible("chaptersPanel"));

        // A gamepad on the bar: D-pad left and right walk its buttons (a
        // ring, no keyboard focus), A presses the one with the ring, a panel
        // opened that way is walked with the D-pad, B closes it.
        {
            InputRouter& input = m_core->input();
            using R = InputRouter;
            auto tap = [&](R::Button b) { input.press(b, true); input.press(b, false); QCoreApplication::processEvents(); };
            QObject* bar = m_window->findChild<QQuickItem*>(QStringLiteral("controlBar"));
            // The ringed control's name ("row" for a panel row, which has none).
            auto ring = [bar] {
                auto* item = bar->property("padItem").value<QQuickItem*>();
                return !item ? QString() : item->objectName().isEmpty() ? QStringLiteral("row") : item->objectName();
            };
            QCOMPARE(input.context(), QStringLiteral("player"));
            m_target.commands.clear();
            // The bar may have hidden itself by now (a slow machine): the
            // press shows it, and the ring comes once it has faded in.
            // (The macOS runner's pointer can sit over the bar and keep it up.)
            m_window->setProperty("controlsVisible", false);
            QTest::qWait(300);
            tap(R::Right);
            QTRY_COMPARE(ring(), QStringLiteral("playPause"));
            QVERIFY(!m_target.sent(QStringLiteral("seek")));
            tap(R::Right);
            QCOMPARE(ring(), QStringLiteral("nextTrack"));
            tap(R::Right);
            QCOMPARE(ring(), QStringLiteral("trackList"));
            tap(R::Left);
            QCOMPARE(ring(), QStringLiteral("nextTrack"));
            tap(R::Right);
            tap(R::A);
            QTRY_VERIFY(visible("chaptersPanel"));
            QVERIFY(ring().isEmpty());
            tap(R::Down);
            QCOMPARE(ring(), QStringLiteral("row"));
            // The ring sits on the row itself, so it follows it when the
            // card moves, and takes its shape (Tomer, 2026-12-15).
            {
                QQuickItem* padRing = m_window->findChild<QQuickItem*>(QStringLiteral("padRing"));
                QVERIFY(padRing && padRing->isVisible());
                QCOMPARE(padRing->parentItem(), bar->property("padItem").value<QQuickItem*>());
            }
            const double volume = session.volume();
            QCOMPARE(session.volume(), volume);   // in a panel, Down walks it
            tap(R::B);
            QTRY_VERIFY(!visible("chaptersPanel"));
            QCOMPARE(ring(), QStringLiteral("trackList"));   // back on the button that opened it
            tap(R::B);   // the ring goes, then the bar
            QVERIFY(ring().isEmpty());
            // Right past the bar's last button: the corner's Back, then
            // Close; Left comes back to the bar (Tomer, 2026-12-14).
            m_window->setProperty("controlsVisible", true);
            QTest::qWait(250);
            tap(R::Right);
            QTRY_COMPARE(ring(), QStringLiteral("playPause"));
            for (int i = 0; i < 15 && ring() != QLatin1String("backToPages"); ++i)
                tap(R::Right);
            QCOMPARE(ring(), QStringLiteral("backToPages"));
            tap(R::Right);
            QCOMPARE(ring(), QStringLiteral("closeVideo"));
            tap(R::Left);
            tap(R::Left);
            QVERIFY(!ring().isEmpty() && ring() != QLatin1String("backToPages") && ring() != QLatin1String("closeVideo"));
            // Up goes there too, down comes back to the bar.
            tap(R::Up);
            QVERIFY(ring() == QLatin1String("backToPages") || ring() == QLatin1String("closeVideo"));
            tap(R::Down);
            QVERIFY(!ring().isEmpty() && ring() != QLatin1String("backToPages") && ring() != QLatin1String("closeVideo"));
            tap(R::B);
            QVERIFY(ring().isEmpty());
            // An Android TV's remote does the same with its arrows and OK.
            input.setTvDevice(true);
            m_window->setProperty("controlsVisible", true);
            QTest::qWait(250);
            m_target.commands.clear();
            // A TV's own row (mock-up 13): back 10, play, forward 10, then
            // the labelled buttons.
            QTest::keyClick(m_window, Qt::Key_Right);
            QTRY_COMPARE(ring(), QStringLiteral("tvPlayPause"));
            QVERIFY(!m_target.sent(QStringLiteral("keydown %1").arg(int(Qt::Key_Right))));
            QVERIFY(visible("tvPlayerTitle"));
            QTest::keyClick(m_window, Qt::Key_Right);
            QCOMPARE(ring(), QStringLiteral("tvForward10"));
            QTest::keyClick(m_window, Qt::Key_Right);
            QCOMPARE(ring(), QStringLiteral("tvTracksButton"));
            // A TV's corner holds X alone (Tomer, 2026-12-15), and a ringed
            // control lights up itself: no accent ring anywhere.
            QVERIFY(!visible("backToPages") && visible("closeVideo"));
            QVERIFY(!m_window->findChild<QQuickItem*>(QStringLiteral("padRing"))->isVisible());
            shot("player-tv");
            tap(R::B);
            QVERIFY(ring().isEmpty());
            // With the bar hidden, the remote's left and right jump 10 s
            // (Tomer, 2026-12-14), and go on jumping while the bar shows the
            // time jumped.
            m_target.commands.clear();
            m_window->setProperty("controlsVisible", false);
            QTest::keyClick(m_window, Qt::Key_Left);
            QTRY_VERIFY(m_target.sent(QStringLiteral("seek")));
            m_target.commands.clear();
            QTest::keyClick(m_window, Qt::Key_Right);
            QTRY_VERIFY(m_target.sent(QStringLiteral("seek")));
            QVERIFY(ring().isEmpty());
            // Down ends that: the arrows move the ring again.
            QTest::keyClick(m_window, Qt::Key_Down);
            QTRY_VERIFY(!ring().isEmpty());
            tap(R::B);
            input.setTvDevice(false);
            m_window->setProperty("controlsVisible", true);
            QTest::qWait(250);
        }

        Track english{Track::Type::Subtitle, 3, QStringLiteral("SDH"), QStringLiteral("en"), QStringLiteral("subrip")};
        Track audio{Track::Type::Audio, 1, QString(), QStringLiteral("en"), QStringLiteral("eac3")};
        audio.selected = true;
        emit m_target.tracksChanged({english, audio});
        click("captionsButton");
        QTRY_VERIFY(visible("tracksPanel"));
        QTRY_VERIFY(visible("subtitleDelayValue"));
        shot("player-tracks");
        // A remote going down from the left tab stops on every row. The rows
        // are as wide as the card, and it used to fly past them to Earlier,
        // so "Load subtitle file" could not be reached.
        {
            QQuickItem* bar = m_window->findChild<QQuickItem*>(QStringLiteral("controlBar"));
            QQuickItem* tab = visibleItem(m_window->contentItem(), "subtitlesTab");
            QVERIFY(bar && tab);
            const auto go = [bar](const char* way) {
                QVariant moved;
                QMetaObject::invokeMethod(bar, "padMove", Q_RETURN_ARG(QVariant, moved), Q_ARG(QVariant, QString::fromLatin1(way)));
            };
            const auto at = [bar] {
                auto* item = bar->property("padItem").value<QQuickItem*>();
                return !item ? QString() : item->objectName().isEmpty() ? item->property("label").toString() : item->objectName();
            };
            QMetaObject::invokeMethod(bar, "padSet", Q_ARG(QVariant, QVariant::fromValue(tab)));
            go("right");
            QCOMPARE(at(), QStringLiteral("styleTab"));
            go("left");
            QCOMPARE(at(), QStringLiteral("subtitlesTab"));
            go("down");
            QCOMPARE(at(), QStringLiteral("Off"));
            go("down");
            go("down");
            QCOMPARE(at(), QStringLiteral("loadSubtitle"));
            go("down");
            QVERIFY(at().startsWith(QLatin1String("timing")));
            go("up");
            QCOMPARE(at(), QStringLiteral("loadSubtitle"));
            QMetaObject::invokeMethod(bar, "padClear");
        }
        // Style: how subtitles look, changed from the player.
        click("styleTab");
        QTRY_VERIFY(visible("choice-subOutline"));
        QVERIFY(!visible("loadSubtitle") && !visible("subtitleDelayValue"));
        // The panel grows and moves up first, and its rows are placed a
        // frame or two later: until then they lie on top of each other and
        // the click lands on the last one, Font (the macOS and Windows
        // runners). Click once the row is the one under its own middle.
        QQuickItem* outlineRow = m_window->findChild<QQuickItem*>(QStringLiteral("choice-subOutline"));
        const auto middle = [outlineRow] { return outlineRow->mapToScene(QPointF(outlineRow->width() / 2, outlineRow->height() / 2)); };
        QTRY_VERIFY(topItemAt(m_window->contentItem(), middle()) == outlineRow);
        QPointF lastPlace(-1, -1);
        QTRY_VERIFY([&] {
            const QPointF place = middle();
            const bool still = place == lastPlace;
            lastPlace = place;
            return still && topItemAt(m_window->contentItem(), place) == outlineRow;
        }());
        click("choice-subOutline");
        QCOMPARE(m_window->findChild<QQuickItem*>(QStringLiteral("controlBar"))->property("openChoice").toString(), QStringLiteral("subOutline"));
        QTest::qWait(150);
        shot("player-tracks-style");
        click("choice-subOutline");
        click("audioTab");
        QTRY_VERIFY(visible("loadAudio"));
        QVERIFY(!visible("subtitleDelayValue"));
        shot("player-tracks-audio");

        click("optionsButton");
        QTRY_VERIFY(visible("settingsPopup"));
        QVERIFY(!visible("tracksPanel"));
        // Speed and Picture: each one line of choices (mock-up 15).
        {
            QQuickItem* gear = m_window->findChild<QQuickItem*>(QStringLiteral("settingsPopup"));
            for (const char* chip : {"speedChip", "fitChip"}) {
                const QList<QQuickItem*> line = visibleItems(gear, chip);
                QVERIFY2(line.size() >= 3, chip);
                for (QQuickItem* item : line)
                    QCOMPARE(item->mapToScene(QPointF(0, 0)).y(), line.first()->mapToScene(QPointF(0, 0)).y());
            }
            QQuickItem* faster = visibleItems(gear, "speedChip").value(4);   // 1.5x
            QVERIFY(faster);
            QTest::mouseClick(m_window, Qt::LeftButton, {}, faster->mapToScene(QPointF(faster->width() / 2, faster->height() / 2)).toPoint());
            QTRY_COMPARE(session.speed(), 1.5);
            QVERIFY(faster->property("selected").toBool());
            session.setSpeed(1);
        }
        QTest::qWait(50);
        shot("player-settings");
        // White panels: the player's controls turn charcoal (the pages keep white).
        {
            Preferences& prefs = m_core->preferences();
            prefs.setColorEdits({{QStringLiteral("custom"), QVariantMap{{QStringLiteral("accent"), QStringLiteral("#8a5a2b")}, {QStringLiteral("canvas"), QStringLiteral("#f6f4ef")},
                                                                         {QStringLiteral("panel"), QStringLiteral("#ffffff")}, {QStringLiteral("text"), QStringLiteral("#2a2723")}}}});
            prefs.setColorMode(QStringLiteral("custom"));
            QQuickItem* gearPanel = m_window->findChild<QQuickItem*>(QStringLiteral("settingsPopup"));
            QVERIFY(gearPanel);
            QTRY_COMPARE(gearPanel->property("color").value<QColor>().name(), QStringLiteral("#24262a"));
            shot("player-settings-charcoal");
            prefs.setPlayerHalo(QStringLiteral("off"));
            QTRY_COMPARE(gearPanel->property("color").value<QColor>().name(), QStringLiteral("#24262a"));   // charcoal stays; only the fade goes
            prefs.setPlayerHalo(QStringLiteral("full"));
            prefs.setColorEdits({});
            prefs.setColorMode(QStringLiteral("dark"));
        }
        session.setCrop(QStringLiteral("21:9"));
        QCOMPARE(m_target.last(), QStringLiteral("crop 21:9"));
        session.setCrop(QStringLiteral("5:4"));   // not offered
        QCOMPARE(session.crop(), QStringLiteral("21:9"));
        m_target.commands.clear();
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!visible("settingsPopup"));
        QVERIFY(!m_target.sent(QStringLiteral("keydown %1").arg(int(Qt::Key_Escape))));
        click("optionsButton");
        QTRY_VERIFY(visible("settingsPopup"));
        QTest::mouseClick(m_window, Qt::LeftButton, {}, QPoint(300, 200));
        QTRY_VERIFY(!visible("settingsPopup"));
        QVERIFY(!m_target.sent(QStringLiteral("pause")));

        // The speaker opens the volume slider on a click only (not under the
        // pointer); a second click closes it. Above 100% it takes the accent.
        QQuickItem* speaker = m_window->findChild<QQuickItem*>(QStringLiteral("volumeButton"));
        QVERIFY(speaker);
        m_window->setProperty("controlsVisible", true);
        QTest::qWait(250);  // the bar fades in
        const QPoint onSpeaker = speaker->mapToScene(QPointF(speaker->width() / 2, speaker->height() / 2)).toPoint();
        QTest::mouseMove(m_window, onSpeaker);
        QTest::qWait(100);
        QVERIFY(!visible("volumePanel"));
        QTest::mouseClick(m_window, Qt::LeftButton, {}, onSpeaker);
        QTRY_VERIFY(visible("volumePanel"));
        session.setVolume(120);
        QCOMPARE(session.volume(), 120.0);
        QCOMPARE(speaker->property("iconName").toString(), QStringLiteral("volume3"));
        QCOMPARE(speaker->property("iconColor").value<QColor>().name(), QStringLiteral("#a0b583"));   // dark look's accent
        shot("player-volume");
        session.setVolume(150);
        QTest::qWait(150);
        shot("player-volume-max");
        // Dragging the knob past either end gives the full range: 0 to 150.
        QQuickItem* volumeSlider = m_window->findChild<QQuickItem*>(QStringLiteral("volumeSlider"));
        QVERIFY(volumeSlider);
        const QPointF sliderTop = volumeSlider->mapToScene(QPointF(volumeSlider->width() / 2, 0));
        const QPointF sliderBottom = volumeSlider->mapToScene(QPointF(volumeSlider->width() / 2, volumeSlider->height()));
        session.setVolume(60);
        QTest::qWait(100);
        QTest::mousePress(m_window, Qt::LeftButton, {}, QPoint(int(sliderTop.x()), int(sliderTop.y() + volumeSlider->height() * 0.6)));
        QTest::mouseMove(m_window, QPoint(int(sliderTop.x()), int(sliderTop.y() - 40)));
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, QPoint(int(sliderTop.x()), int(sliderTop.y() - 40)));
        QCOMPARE(session.volume(), 150.0);
        QTest::mousePress(m_window, Qt::LeftButton, {}, QPoint(int(sliderTop.x()), int(sliderTop.y() + volumeSlider->height() * 0.3)));
        QTest::mouseMove(m_window, QPoint(int(sliderBottom.x()), int(sliderBottom.y() + 40)));
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, QPoint(int(sliderBottom.x()), int(sliderBottom.y() + 40)));
        QCOMPARE(session.volume(), 0.0);
        session.setVolume(120);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, onSpeaker);
        QTRY_VERIFY(!visible("volumePanel"));
        session.setVolume(20);
        QCOMPARE(speaker->property("iconName").toString(), QStringLiteral("volume1"));
        QCOMPARE(speaker->property("iconColor").value<QColor>().name(), QStringLiteral("#eaeee5"));
        session.setVolume(100);

        // The picture sliders: the knob reaches both ends of the slider, and
        // the line ends under the knob's centre.
        {
            click("optionsButton");
            QTRY_VERIFY(visible("settingsPopup"));
            click("pictureItem");
            QTRY_VERIFY(visible("picturePanel"));
            QQuickItem* slider = m_window->findChild<QQuickItem*>(QStringLiteral("saturationSlider"));
            QVERIFY(slider);
            auto* handle = slider->property("handle").value<QQuickItem*>();
            auto* track = slider->property("background").value<QQuickItem*>();
            QVERIFY(handle && track);
            session.setEqualizer(QStringLiteral("saturation"), 100);
            QTRY_COMPARE(handle->x() + handle->width(), slider->width());
            QCOMPARE(track->x() + track->width(), handle->x() + handle->width() / 2);
            shot("player-picture-max");
            session.setEqualizer(QStringLiteral("saturation"), -100);
            QTRY_COMPARE(handle->x(), 0.0);
            QCOMPARE(track->x(), handle->x() + handle->width() / 2);
            session.resetEqualizer();
            QVERIFY(QMetaObject::invokeMethod(m_window->findChild<QQuickItem*>(QStringLiteral("controlBar")), "closePanel"));
            QTRY_VERIFY(!visible("picturePanel"));
        }

        // Back and Close sit at the top right.
        QVERIFY(visible("backToPages") && visible("closeVideo"));

        // Keyboard shortcuts replaces the settings panel and fits the window.
        QQuickItem* sheet = m_window->findChild<QQuickItem*>(QStringLiteral("shortcutsSheet"));
        QVERIFY(sheet);
        click("optionsButton");
        QTRY_VERIFY(visible("settingsPopup"));
        click("shortcutsItem");
        QVERIFY(sheet->isVisible());
        QVERIFY(!visible("settingsPopup"));
        QVERIFY(sheet->width() <= 680);
        QVERIFY(qAbs(sheet->mapToScene(QPointF(sheet->width() / 2, 0)).x() - m_window->width() / 2.0) <= 1);
        shot("player-shortcuts");
        QQuickItem* closeKeys = m_window->findChild<QQuickItem*>(QStringLiteral("closeShortcuts"));
        QVERIFY(closeKeys);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, closeKeys->mapToScene(QPointF(closeKeys->width() / 2, closeKeys->height() / 2)).toPoint());
        QTRY_VERIFY(!sheet->isVisible());
        click("optionsButton");
        click("shortcutsItem");
        QVERIFY(sheet->isVisible());
        click("optionsButton");
        QVERIFY(!sheet->isVisible());
        QVERIFY(visible("settingsPopup"));
        click("shortcutsItem");
        m_target.commands.clear();
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(!sheet->isVisible());
        QVERIFY(!m_target.sent(QStringLiteral("keydown %1").arg(int(Qt::Key_Escape))));
        const auto originalVisibility = m_window->visibility();
        QTest::keyClick(m_window, Qt::Key_F);
        QVERIFY(session.fullScreen());
        QTRY_COMPARE(m_window->visibility(), QWindow::FullScreen);
        QVERIFY(!m_target.sent(QStringLiteral("keydown %1").arg(int(Qt::Key_F))));
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(!session.fullScreen());
        QTRY_COMPARE(m_window->visibility(), originalVisibility);
        // The diagnostics stay over the video, not over the pages.
        QQuickItem* stats = nullptr;
        for (QQuickItem* item : m_window->contentItem()->childItems())
            if (QByteArray(item->metaObject()->className()).startsWith("StatsOverlay"))
                stats = item;
        QVERIFY(stats && stats->isVisible());
        m_window->setProperty("browseVisible", true);
        QVERIFY(!stats->isVisible());
        m_window->setProperty("browseVisible", false);
        QVERIFY(stats->isVisible());
        m_target.requestAppAction(QStringLiteral("stats"));
        emit m_target.chaptersChanged({});
        QTRY_VERIFY(!next->isVisible());

        // The pages still open over the video (from the Browse button).
        m_window->setProperty("browseVisible", true);
        QVERIFY(m_pages->isVisible());
        QVERIFY(video->property("covered").toBool());
        shot("pages-over-video");
        m_window->setProperty("browseVisible", false);
        QVERIFY(!m_pages->isVisible());
        QVERIFY(!video->property("covered").toBool());
        session.stop();
        m_target.setState(PlaybackState::Idle);
        QTRY_COMPARE(video->size(), QSizeF(1, 1));
    }

    // While an episode plays, the Episodes button lists the show's episodes
    // over the video; picking one lists its streams there, and picking a
    // stream plays it.
    void episodesInThePlayer()
    {
        CatalogBrowser& browser = m_core->browser();
        PlaybackSession& session = m_core->session();
        const QVariantMap first = rows("homeRows").value(0).toMap().value("items").toList().value(0).toMap();
        browser.openPreview(MetaPreview{first.value("adapter").toString(), first.value("provider").toString(),
                                        QStringLiteral("tt9"), QStringLiteral("series"), QStringLiteral("A Show"), {}, {}, {}, {}});
        QTRY_VERIFY(!browser.detailLoading());
        QCOMPARE(browser.videos().size(), 2);
        browser.openVideo(0);
        QTRY_COMPARE(browser.streams().size(), 1);
        browser.play(0);
        m_target.startPlaying(1200);
        QTRY_VERIFY(session.hasMedia());
        QCOMPARE(browser.playingEpisodes().size(), 2);
        QCOMPARE(browser.playingEpisodeIndex(), 0);

        QQuickItem* panel = m_window->findChild<QQuickItem*>(QStringLiteral("episodesPanel"));
        QVERIFY(panel);
        QVERIFY(QMetaObject::invokeMethod(m_window, "toggleEpisodes"));
        QTRY_VERIFY(panel->isVisible());
        shot("episodes");
        // One panel at a time: the episodes are a card of the bar, over its
        // Episodes button just left of the speaker (mock-up 16), and another
        // card of the bar closes it.
        QQuickItem* bar = m_window->findChild<QQuickItem*>(QStringLiteral("controlBar"));
        QQuickItem* button = m_window->findChild<QQuickItem*>(QStringLiteral("episodesButton"));
        QQuickItem* speaker = m_window->findChild<QQuickItem*>(QStringLiteral("volumeButton"));
        QVERIFY(bar && button && speaker);
        QTRY_VERIFY(button->isVisible() && speaker->isVisible());
        QCOMPARE(bar->property("openPanel").toString(), QStringLiteral("episodes"));
        QVERIFY(rightEdge(button) <= speaker->mapToScene(QPointF(0, 0)).x() + 1);
        QVERIFY(panel->mapToScene(QPointF(0, panel->height())).y() <= button->mapToScene(QPointF(0, 0)).y());
        QVERIFY(rightEdge(panel) <= m_window->width() + 1);
        QVERIFY(QMetaObject::invokeMethod(bar, "togglePanel", Q_ARG(QVariant, QStringLiteral("settings"))));
        QTRY_VERIFY(!panel->isVisible());
        QVERIFY(QMetaObject::invokeMethod(m_window, "toggleEpisodes"));
        QTRY_VERIFY(panel->isVisible());
        QCOMPARE(bar->property("openPanel").toString(), QStringLiteral("episodes"));

        QVERIFY(QMetaObject::invokeMethod(panel, "pick", Q_ARG(QVariant, 1)));
        QTRY_COMPARE(browser.streamsTitle(), QStringLiteral("A Show 1x02"));
        QTRY_COMPARE(browser.streams().size(), 1);
        shot("episode-streams");
        QVERIFY(QMetaObject::invokeMethod(panel, "play", Q_ARG(QVariant, 0)));
        QTRY_VERIFY(!panel->isVisible());
        QCOMPARE(browser.playingEpisodeIndex(), 1);
        QCOMPARE(session.source(), QUrl(QStringLiteral("http://127.0.0.1:1/ep2.mkv")));

        // A link that is not part of the show has no episodes.
        session.openPath(QStringLiteral("http://127.0.0.1:1/clip.mkv"));
        QTRY_VERIFY(browser.playingEpisodes().isEmpty());
        QVERIFY(!QMetaObject::invokeMethod(m_window, "toggleEpisodes") || !panel->isVisible());
    }

    // The last 30 seconds of an episode: the next one's card. Its streams
    // are asked for only on Watch now (or the countdown, when "Play next
    // episode by itself" is on); the same release then plays.
    void upNextCard()
    {
        CatalogBrowser& browser = m_core->browser();
        PlaybackSession& session = m_core->session();
        Preferences& prefs = m_core->preferences();
        QVERIFY(!prefs.autoNextEpisode());   // off until switched on
        const QVariantMap first = rows("homeRows").value(0).toMap().value("items").toList().value(0).toMap();
        auto playFirst = [&] {
            browser.openPreview(MetaPreview{first.value("adapter").toString(), first.value("provider").toString(),
                                            QStringLiteral("tt9"), QStringLiteral("series"), QStringLiteral("A Show"), {}, {}, {}, {}});
            QTRY_VERIFY(!browser.detailLoading());
            browser.openVideo(0);
            QTRY_COMPARE(browser.streams().size(), 1);
            browser.play(0);
            m_target.startPlaying(1200);
            QTRY_VERIFY(session.hasMedia());
            QTRY_COMPARE(browser.playingEpisodeIndex(), 0);
            m_target.movePosition(100);
        };
        playFirst();
        QQuickItem* card = m_window->findChild<QQuickItem*>(QStringLiteral("upNextCard"));
        QVERIFY(card);
        QVERIFY(!card->isVisible());
        m_server.requests.clear();
        m_target.movePosition(1175);
        QTRY_VERIFY(card->isVisible());
        QCOMPARE(m_window->findChild<QQuickItem*>(QStringLiteral("upNextTitle"))->property("text").toString(),
                 QStringLiteral("S1 E2 · Second"));
        shot("up-next");
        QTest::qWait(1200);   // no countdown, no request
        QVERIFY(card->isVisible());
        QVERIFY(m_server.paths().filter(QStringLiteral("tt9%3A1%3A2")).isEmpty());
        // Esc puts it away for this episode.
        m_window->requestActivate();
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!card->isVisible());
        m_target.movePosition(1180);
        QTest::qWait(100);
        QVERIFY(!card->isVisible());
        QVERIFY(m_server.paths().filter(QStringLiteral("tt9%3A1%3A2")).isEmpty());

        // Watch now: the same release of episode 2 plays.
        playFirst();
        m_target.movePosition(1175);
        QTRY_VERIFY(card->isVisible());
        QQuickItem* watch = visibleItem(m_window->contentItem(), "upNextWatch");
        QVERIFY(watch);
        QVERIFY(QMetaObject::invokeMethod(watch, "clicked"));
        QTRY_COMPARE(session.source(), QUrl(QStringLiteral("http://127.0.0.1:1/ep2.mkv")));
        QTRY_COMPARE(browser.playingEpisodeIndex(), 1);
        QTRY_VERIFY(!m_window->property("episodesVisible").toBool());
        m_target.startPlaying(1200);
        m_target.movePosition(1190);
        QTest::qWait(100);
        QVERIFY(!card->isVisible());   // the last episode

        // Switched on, the card counts down and plays it.
        prefs.setAutoNextEpisode(true);
        card->setProperty("seconds", 1);
        playFirst();
        m_target.movePosition(1175);
        QTRY_VERIFY(card->isVisible());
        QTRY_COMPARE_WITH_TIMEOUT(session.source(), QUrl(QStringLiteral("http://127.0.0.1:1/ep2.mkv")), 5000);
        prefs.setAutoNextEpisode(false);
        card->setProperty("seconds", 10);
        session.openPath(QStringLiteral("http://127.0.0.1:1/clip.mkv"));
        QTRY_VERIFY(browser.playingEpisodes().isEmpty());
    }

    // Live TV: an add-on with a channel guide brings the page; a row a
    // channel with its programmes on the timeline; a click opens the channel.
    void liveTvGuidePage()
    {
        CatalogBrowser& browser = m_core->browser();
        m_core->session().stop();
        m_target.setState(PlaybackState::Idle);
        m_window->resize(1280, 720);
        QTRY_VERIFY(m_pages->isVisible());
        QVERIFY(!visibleItem(m_window->contentItem(), "liveTvNav"));
        const QDateTime now = QDateTime::currentDateTimeUtc();
        auto programme = [&](const QString& id, const QString& title, int fromMin, int toMin) {
            return QJsonObject{{"id", id}, {"title", title},
                               {"startTime", now.addSecs(fromMin * 60).toString(Qt::ISODate)},
                               {"endTime", now.addSecs(toMin * 60).toString(Qt::ISODate)}};
        };
        QJsonArray channels;
        for (int c = 0; c < 6; ++c) {
            QJsonArray videos;
            for (int p = 0; p < 8; ++p)
                videos.append(programme(QStringLiteral("live%1-%2").arg(c).arg(p), QStringLiteral("Programme %1.%2").arg(c).arg(p),
                                        -50 + p * 45 + c * 10, -50 + (p + 1) * 45 + c * 10));
            channels.append(QJsonObject{{"id", QStringLiteral("live%1").arg(c)}, {"type", "tv"},
                                        {"name", QStringLiteral("Channel %1").arg(c + 1)}, {"videos", videos}});
        }
        const QByteArray guide = QJsonDocument(QJsonObject{{"metasDetailed", channels}}).toJson(QJsonDocument::Compact);
        const QByteArray empty = "{\"metasDetailed\":[]}";
        for (const QDate& day : {now.date().addDays(-1), now.date(), now.date().addDays(1)}) {
            const QString base = QStringLiteral("/live/catalog/tv/guide/date=") + day.toString(Qt::ISODate);
            m_server.setJson(base + QStringLiteral(".json"), day == now.date() ? guide : empty);
            m_server.setJson(base + QStringLiteral("&skip=6.json"), empty);
        }
        m_server.setJson("/live/manifest.json",
                         "{\"id\":\"org.live\",\"version\":\"1.0.0\",\"name\":\"Live\",\"types\":[\"tv\"],\"idPrefixes\":[\"live\"],"
                         "\"resources\":[\"catalog\",\"stream\"],\"behaviorHints\":{\"epgProvider\":true},"
                         "\"catalogs\":[{\"type\":\"tv\",\"id\":\"guide\",\"name\":\"Guide\",\"extra\":[{\"name\":\"date\"},{\"name\":\"skip\"}]}]}");
        browser.installAddon(m_server.base() + QStringLiteral("/live/manifest.json"));
        QTRY_COMPARE(browser.addons().size(), 2);
        QTRY_VERIFY(visibleItem(m_window->contentItem(), "liveTvNav"));

        call("openTop", "liveTv");
        QTRY_COMPARE(page(), QStringLiteral("liveTv"));
        QTRY_VERIFY(countItems(m_window->contentItem(), "liveChannel") >= 4);
        shot(QStringLiteral("live-tv"));
        {
            // Hebrew: the timeline runs from the right, every row mirrored.
            const std::unique_ptr<QObject> holder(test::themeOf(*m_engine));
            QObject* theme = holder->property("theme").value<QObject*>();
            const QStringList wrong = test::notMirrored(m_window, m_pages, theme);
            QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(QLatin1Char('\n'))));
        }
        // A phone (now and next, no timeline) and a TV (the remote moves in time).
        {
            const QSize usual = m_window->size(), smallest = m_window->minimumSize();
            const auto back = qScopeGuard([&] {
                m_core->input().setTvDevice(false);
                m_window->setProperty("phoneLayout", false);
                m_window->setMinimumSize(smallest);
                m_window->resize(usual);
                QMetaObject::invokeMethod(m_window, "settleScale");
            });
            for (const QString& screen : {QStringLiteral("phone"), QStringLiteral("tv")}) {
                m_window->setMinimumSize({320, 320});
                m_window->setProperty("phoneLayout", screen == QLatin1String("phone"));
                m_core->input().setTvDevice(screen == QLatin1String("tv"));
                m_window->resize(screen == QLatin1String("phone") ? QSize(412, 892) : QSize(1920, 1080));
                QMetaObject::invokeMethod(m_window, "settleScale");
                QTest::qWait(800);
                call("goTop", "liveTv");
                QTRY_VERIFY(countItems(m_window->contentItem(), "liveChannel") >= 3);
                shot(QStringLiteral("live-tv-") + screen);
                for (QQuickItem* r : visibleItems(m_window->contentItem(), "liveChannel"))
                    QVERIFY2(r->mapToScene(QPointF(r->width(), 0)).x() <= m_window->width() + 0.5, qPrintable(screen));
            }
        }
        call("goTop", "liveTv");
        QTRY_VERIFY(countItems(m_window->contentItem(), "liveChannel") >= 4);
        QQuickItem* row = visibleItem(m_window->contentItem(), "liveChannel");
        QVERIFY(row);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, row->mapToScene(QPointF(40, row->height() / 2)).toPoint());
        QTRY_COMPARE(page(), QStringLiteral("detail"));
        QTRY_COMPARE(browser.detail().value("id").toString(), QStringLiteral("live0"));

        browser.removeAddon(QStringLiteral("org.live"));
        QTRY_VERIFY(!visibleItem(m_window->contentItem(), "liveTvNav"));
        call("openTop", "home");
        noWarnings();
    }

private:
    QString page() const { return m_pages->property("page").toString(); }
    // Visible items of that name under `item`, delegates included (a view
    // parents those to its content item, not as QObject children).
    static int countItems(QQuickItem* item, const char* name)
    {
        int n = item->objectName() == QLatin1String(name) && item->isVisible() ? 1 : 0;
        for (QQuickItem* child : item->childItems())
            n += countItems(child, name);
        return n;
    }
    // Every visible item of that name under `item`, delegates included.
    static QList<QQuickItem*> visibleItems(QQuickItem* item, const char* name)
    {
        QList<QQuickItem*> found;
        if (item->objectName() == QLatin1String(name) && item->isVisible())
            found << item;
        for (QQuickItem* child : item->childItems())
            found += visibleItems(child, name);
        return found;
    }
    // How many columns the palette tiles in Settings > Appearance sit in.
    static double rightEdge(QQuickItem* item) { return item->mapToScene(QPointF(item->width(), 0)).x(); }
    double paletteRightEdge() const
    {
        double right = 0;
        QList<QQuickItem*> todo{m_window->contentItem()};
        while (!todo.isEmpty()) {
            QQuickItem* item = todo.takeLast();
            if (item->objectName().startsWith(QLatin1String("palette-")) && item->isVisible())
                right = qMax(right, rightEdge(item));
            todo += item->childItems();
        }
        return right;
    }
    int paletteColumns() const
    {
        QSet<int> columns;
        QList<QQuickItem*> todo{m_window->contentItem()};
        while (!todo.isEmpty()) {
            QQuickItem* item = todo.takeLast();
            if (item->objectName().startsWith(QLatin1String("palette-")) && item->isVisible())
                columns.insert(qRound(item->mapToScene(QPointF(0, 0)).x()));
            todo += item->childItems();
        }
        return columns.size();
    }
    // The first visible item of that name under `item`, delegates included.
    static QQuickItem* visibleItem(QQuickItem* item, const char* name)
    {
        if (item->objectName() == QLatin1String(name) && item->isVisible())
            return item;
        for (QQuickItem* child : item->childItems())
            if (QQuickItem* found = visibleItem(child, name))
                return found;
        return nullptr;
    }
    // The top-most visible item that takes the mouse at a point of the
    // scene, as a click there would find it (children above their parent,
    // and in z order).
    static QQuickItem* topItemAt(QQuickItem* item, const QPointF& scenePoint)
    {
        if (!item->isVisible() || !item->isEnabled())
            return nullptr;
        QList<QQuickItem*> children = item->childItems();
        std::stable_sort(children.begin(), children.end(), [](QQuickItem* a, QQuickItem* b) { return a->z() < b->z(); });
        for (auto it = children.crbegin(); it != children.crend(); ++it)
            if (QQuickItem* found = topItemAt(*it, scenePoint))
                return found;
        if (item->acceptedMouseButtons() && item->contains(item->mapFromScene(scenePoint)))
            return item;
        return nullptr;
    }
    QVariantList rows(const char* name) const { return m_core->browser().property(name).toList(); }

    void call(const char* function, const char* arg)
    {
        QVERIFY(QMetaObject::invokeMethod(m_pages, function, Q_ARG(QVariant, QString::fromLatin1(arg))));
        QCoreApplication::processEvents();
    }

    // Every Text the app declares shows plain text: Qt's default would show
    // markup from a file or an add-on, and load its <img> links (src/ui/README).
    // The controls draw their own words (no Qt style), so every one counts.
    void allTextIsPlain()
    {
        QStringList rich;
        const auto items = m_window->findChildren<QQuickItem*>();
        for (QQuickItem* item : items) {
            if (!item->inherits("QQuickText"))
                continue;
            if (item->property("textFormat").toInt() != Qt::PlainText)
                rich << QStringLiteral("%1 \"%2\"").arg(QString::fromLatin1(item->metaObject()->className()),
                                                         item->property("text").toString());
        }
        QVERIFY2(rich.isEmpty(), qPrintable(QStringLiteral("Text that is not plain: ") + rich.join(QStringLiteral(", "))));
    }

    void noWarnings()
    {
        QVERIFY2(m_warnings.isEmpty(), qPrintable(m_warnings.join(QLatin1Char('\n'))));
    }

    // Lets bindings and images settle, then saves a picture if asked.
    void shot(const QString& name)
    {
        QTest::qWait(150);
        const QString dir = qEnvironmentVariable("CJ_UI_SHOTS");
        if (!dir.isEmpty())
            QVERIFY(m_window->grabWindow().save(QDir(dir).filePath(name + QStringLiteral(".png"))));
    }

    FakeHttpServer m_server;
    QTemporaryDir m_root;
    FakeTarget m_target;
    // Gone in reverse: the window, the core (whose PlaybackSession uses the target
    // and whose caches use the transport), then the transport.
    std::unique_ptr<TorrentTransport> m_torrents;
    std::unique_ptr<PlayerApplication> m_core;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow* m_window = nullptr;
    QQuickItem* m_pages = nullptr;
    QStringList m_warnings;
};

QTEST_MAIN(TestUi)
#include "tst_ui.moc"
