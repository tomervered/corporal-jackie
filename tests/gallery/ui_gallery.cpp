// Pictures of the window for the docs and pull requests, at one screen size
// per run. Not a test: ctest does not run it. It fills the app with a made-up
// add-on (36 invented titles with drawn posters) and three Continue Watching
// entries, so the pictures look like the app in use, not like the test data.
//
//   CJ_GALLERY_OUT    folder for the pictures (required)
//   CJ_GALLERY_SIZE   name,width,height,setting   e.g. 14in,1280,641,auto
//                     width and height are the window in logical pixels;
//                     setting is the Interface size (auto, tv, 100, ...)
//   QT_SCALE_FACTOR   the screen's display scaling (1.5 for 150%), so the
//                     pictures have the screen's real pixel count
//   CJ_GALLERY_LAYOUT desktop (default), phone (an Android phone) or tv (an
//                     Android TV, tabs at the top)
//   CJ_GALLERY_PAD    1: a gamepad is connected (its button hints show)
//
// The interface size is set through a property, so the same file also builds
// against a version of the app from before the setting existed.

#include "PlayerApplication.h"
#include "CatalogBrowser.h"
#include "FakeHttpServer.h"
#include "FakeTarget.h"
#include "InputRouter.h"
#include "KeyedListModel.h"
#include "Library.h"
#include "LibraryDatabase.h"
#include "PlaybackSession.h"
#include "Preferences.h"
#include "StremioAdapter.h"
#include "TorrentTransport.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace cj;
using test::FakeHttpServer;

namespace {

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

struct Title { const char* name; const char* year; const char* genre; };

// Invented titles only.
const Title kFilms[] = {
    {"The Salt Road", "2024", "Drama"}, {"Northern Lights", "2023", "Drama"}, {"Paper Moons", "2022", "Comedy"},
    {"Glass Harbor", "2024", "Thriller"}, {"The Long Quiet", "2021", "Drama"}, {"Copper Sky", "2023", "Western"},
    {"Little Engines", "2022", "Family"}, {"After the Rain", "2024", "Romance"}, {"Static Hearts", "2021", "Sci-Fi"},
    {"Orchard Street", "2023", "Comedy"}, {"The Lantern Keeper", "2022", "Fantasy"}, {"Midnight Ferry", "2024", "Thriller"},
};
const Title kSeries[] = {
    {"Harbor Lights", "2023", "Drama"}, {"The Cartographers", "2024", "Adventure"}, {"Night Shift", "2022", "Comedy"},
    {"Tidewater", "2021", "Mystery"}, {"Signal Fire", "2024", "Sci-Fi"}, {"The Bakery", "2023", "Comedy"},
    {"Ironwood", "2022", "Western"}, {"Blue Hour", "2024", "Drama"}, {"Wild Acre", "2021", "Family"},
    {"Echo Valley", "2023", "Mystery"}, {"The Archive", "2022", "Thriller"}, {"Low Tide", "2024", "Drama"},
};
const Title kClassics[] = {
    {"The Iron Bell", "1954", "Drama"}, {"Desert Song", "1961", "Western"}, {"A Quiet Town", "1948", "Drama"},
    {"The Fog Line", "1957", "Mystery"}, {"Summer at Wren", "1963", "Romance"}, {"Starlight Express", "1952", "Comedy"},
    {"Lost River", "1959", "Adventure"}, {"The Clockmaker", "1950", "Fantasy"}, {"High Window", "1946", "Thriller"},
    {"Dance of Kites", "1966", "Family"}, {"Grey Harbour", "1955", "Drama"}, {"The Last Waltz Inn", "1949", "Romance"},
};

// A poster: two-colour sky, a motif, the title in large letters.
QImage poster(const QString& title, int seed, int w = 400, int h = 600, bool withTitle = true)
{
    static const char* palettes[][3] = {
        {"#f4a259", "#5b8e7d", "#1b2a41"}, {"#e76f51", "#264653", "#f4e9cd"}, {"#ffb4a2", "#6d6875", "#1d1d2c"},
        {"#a8dadc", "#457b9d", "#1d3557"}, {"#e9c46a", "#2a9d8f", "#132a13"}, {"#f1faee", "#e63946", "#1d3557"},
        {"#d4a373", "#606c38", "#283618"}, {"#cdb4db", "#5e548e", "#231942"}, {"#ffd166", "#ef476f", "#073b4c"},
        {"#90e0ef", "#0077b6", "#03045e"}, {"#f8edeb", "#b56576", "#355070"}, {"#ffe8d6", "#cb997e", "#3f4238"},
    };
    QRandomGenerator rng(seed * 7919 + 13);
    const auto& pal = palettes[(seed * 7) % 12];
    QImage img(w, h, QImage::Format_RGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient sky(0, 0, 0, h);
    sky.setColorAt(0, QColor(pal[2]));
    sky.setColorAt(0.75, QColor(pal[1]));
    sky.setColorAt(1, QColor(pal[0]));
    p.fillRect(img.rect(), sky);
    p.setPen(Qt::NoPen);
    switch ((seed + seed / 4) % 4) {
    case 0: {   // a sun over hills
        p.setBrush(QColor(pal[0]));
        p.drawEllipse(QPointF(w * (0.3 + rng.bounded(40) / 100.0), h * 0.38), w * 0.18, w * 0.18);
        for (int layer = 0; layer < 3; ++layer) {
            QPainterPath hill;
            hill.moveTo(0, h);
            const double base = h * (0.62 + layer * 0.08);
            for (int x = 0; x <= w; x += w / 8)
                hill.lineTo(x, base - rng.bounded(h / 10));
            hill.lineTo(w, h);
            p.setBrush(QColor(pal[2]).lighter(100 + layer * 25));
            p.drawPath(hill);
        }
        break;
    }
    case 1: {   // a skyline
        p.setBrush(QColor(pal[0]).lighter(120));
        p.drawEllipse(QPointF(w * 0.72, h * 0.22), w * 0.09, w * 0.09);
        p.setBrush(QColor(pal[2]).darker(130));
        for (int x = 0; x < w; x += w / 10) {
            const int bh = h / 6 + rng.bounded(h / 3);
            p.drawRect(x, h * 0.78 - bh, w / 10 - 4, bh + h);
        }
        break;
    }
    case 2: {   // rings
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 6; ++i) {
            p.setPen(QPen(QColor(i % 2 ? pal[0] : pal[1]), w * 0.025));
            p.drawEllipse(QPointF(w / 2, h * 0.4), w * (0.08 + i * 0.06), w * (0.08 + i * 0.06));
        }
        p.setPen(Qt::NoPen);
        break;
    }
    default: {  // a figure on a horizon
        p.setBrush(QColor(pal[2]).darker(150));
        p.drawRect(0, h * 0.7, w, h);
        p.drawEllipse(QPointF(w * 0.5, h * 0.52), w * 0.045, w * 0.045);
        p.drawRoundedRect(QRectF(w * 0.46, h * 0.56, w * 0.08, h * 0.16), w * 0.03, w * 0.03);
        break;
    }
    }
    if (!withTitle)
        return img;
    // The title.
    QLinearGradient shade(0, h * 0.7, 0, h);
    shade.setColorAt(0, QColor(0, 0, 0, 0));
    shade.setColorAt(1, QColor(0, 0, 0, 170));
    p.fillRect(QRectF(0, h * 0.7, w, h * 0.3), shade);
    QFont f(QStringLiteral("DejaVu Serif"));
    f.setPixelSize(w / 9);
    f.setBold(true);
    f.setLetterSpacing(QFont::PercentageSpacing, 104);
    p.setFont(f);
    p.setPen(QColor(QStringLiteral("#fbf7ef")));
    p.drawText(QRectF(w * 0.06, h * 0.72, w * 0.88, h * 0.24), Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextWordWrap,
               title.toUpper());
    return img;
}

} // namespace

class UiGallery : public QObject
{
    Q_OBJECT

private slots:
    void pictures()
    {
        const QString out = qEnvironmentVariable("CJ_GALLERY_OUT");
        const QStringList size = qEnvironmentVariable("CJ_GALLERY_SIZE", QStringLiteral("default,1280,720,auto")).split(QLatin1Char(','));
        QVERIFY2(!out.isEmpty() && size.size() == 4, "set CJ_GALLERY_OUT and CJ_GALLERY_SIZE");
        QDir().mkpath(out);
        PlayerApplication::useLeftToRight();
        // The software renderer by default (no GPU needed). It can leave a
        // hidden page's icon or a poster's edge on the next picture, so
        // CJ_GALLERY_GL=1 draws with OpenGL instead (Mesa under Xvfb).
        if (!qEnvironmentVariableIsSet("CJ_GALLERY_GL"))
            QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
        qmlRegisterType<FakeVideoSurface>("CorporalJackie.Player", 1, 0, "VideoSurface");
        qmlRegisterType<KeyedListModel>("CorporalJackie.Player", 1, 0, "KeyedList");
        qmlRegisterUncreatableType<PlaybackSession>("CorporalJackie.Player", 1, 0, "Session", QStringLiteral("app's"));
        qmlRegisterUncreatableMetaObject(cj::staticMetaObject, "CorporalJackie.Player", 1, 0, "Playback", QStringLiteral("enums"));

        QTemporaryDir root;
        QVERIFY(root.isValid());

        // The made-up add-on: three catalogs, a poster file per title.
        FakeHttpServer server;
        QJsonObject manifest{
            {"id", "org.example.gallery"}, {"version", "1.0.0"}, {"name", "Example Films"},
            {"types", QJsonArray{"movie", "series"}}, {"idPrefixes", QJsonArray{"ex"}},
            {"resources", QJsonArray{"catalog", "meta", "stream"}},
        };
        QJsonArray catalogs;
        const QJsonArray genres{"Drama", "Comedy", "Thriller", "Sci-Fi", "Family", "Western"};
        int seed = 0;
        QHash<QString, QString> posterOf;
        QHash<QString, QJsonArray> metasOf;
        QList<QVariantMap> allItems;   // for the Library pictures
        auto addCatalog = [&](const char* type, const char* id, const char* name, const Title* titles, int count) {
            catalogs.append(QJsonObject{{"type", type}, {"id", id}, {"name", name},
                                        {"extra", QJsonArray{QJsonObject{{"name", "search"}}, QJsonObject{{"name", "skip"}},
                                                             QJsonObject{{"name", "genre"}, {"options", genres}}}}});
            QJsonArray metas;
            for (int i = 0; i < count; ++i, ++seed) {
                const QString itemId = QStringLiteral("ex%1").arg(seed);
                const QString file = root.filePath(itemId + QStringLiteral(".png"));
                QVERIFY(poster(QString::fromUtf8(titles[i].name), seed).save(file));
                FakeHttpServer::Answer a;
                a.contentType = "image/png";
                a.filePath = file;
                server.set(QStringLiteral("/img/%1.png").arg(itemId), a);
                const QString url = server.base() + QStringLiteral("/img/%1.png").arg(itemId);
                posterOf.insert(QString::fromUtf8(titles[i].name), url);
                allItems.append(QVariantMap{{"adapter", "stremio"}, {"provider", "Example Films"}, {"id", itemId},
                                            {"type", QString::fromLatin1(type)}, {"name", QString::fromUtf8(titles[i].name)},
                                            {"poster", url}, {"releaseInfo", QString::fromUtf8(titles[i].year)}});
                // Wide art for the details page: the poster's scene, no title.
                const QString wideFile = root.filePath(itemId + QStringLiteral("-wide.png"));
                // Another title's scene, so it is not the poster again.
                QVERIFY(poster(QString(), seed + 5, 1280, 720, false).save(wideFile));
                FakeHttpServer::Answer wide;
                wide.contentType = "image/png";
                wide.filePath = wideFile;
                server.set(QStringLiteral("/img/%1-wide.png").arg(itemId), wide);
                const QJsonObject meta{{"id", itemId}, {"type", type}, {"name", titles[i].name},
                                       {"releaseInfo", titles[i].year}, {"genres", QJsonArray{titles[i].genre}},
                                       {"poster", url},
                                       {"background", server.base() + QStringLiteral("/img/%1-wide.png").arg(itemId)},
                                       {"description", "An invented film for these pictures. A short story of a town, a road and the people on it."}};
                metas.append(meta);
                server.setJson(QStringLiteral("/g/meta/%1/%2.json").arg(QString::fromLatin1(type), itemId),
                               QJsonDocument(QJsonObject{{"meta", meta}}).toJson(QJsonDocument::Compact));
            }
            server.setJson(QStringLiteral("/g/catalog/%1/%2.json").arg(QString::fromLatin1(type), QString::fromLatin1(id)),
                           QJsonDocument(QJsonObject{{"metas", metas}}).toJson(QJsonDocument::Compact));
            metasOf.insert(QString::fromLatin1(id), metas);
            // The next page of the list: nothing more (classics fill
            // Popular's, below).
            server.setJson(QStringLiteral("/g/catalog/%1/%2/skip=12.json").arg(QString::fromLatin1(type), QString::fromLatin1(id)),
                           QByteArrayLiteral("{\"metas\":[]}"));
            // What a search for "harbor" finds in this list (the search page).
            QJsonArray found;
            for (const QJsonValue& m : metas)
                if (m.toObject().value("name").toString().contains(QLatin1String("Harbor"), Qt::CaseInsensitive)
                    || m.toObject().value("name").toString().contains(QLatin1String("Tide"), Qt::CaseInsensitive))
                    found.append(m);
            server.setJson(QStringLiteral("/g/catalog/%1/%2/search=harbor.json").arg(QString::fromLatin1(type), QString::fromLatin1(id)),
                           QJsonDocument(QJsonObject{{"metas", found}}).toJson(QJsonDocument::Compact));
        };
        addCatalog("movie", "popular", "Popular", kFilms, 12);
        addCatalog("series", "new", "New series", kSeries, 12);
        addCatalog("movie", "classics", "Classics", kClassics, 12);
        server.setJson(QStringLiteral("/g/catalog/movie/popular/skip=12.json"),
                       QJsonDocument(QJsonObject{{"metas", metasOf.value(QStringLiteral("classics"))}}).toJson(QJsonDocument::Compact));
        // The first film's streams (the details page with its list).
        server.setJson(QStringLiteral("/g/stream/movie/ex0.json"),
                       R"({"streams":[
                           {"name":"Example\n2160p","title":"The.Salt.Road.2160p.HDR.mkv\n💾 14.2 GB 👤 120","infoHash":"0123456789abcdef0123456789abcdef01234567"},
                           {"name":"Example\n1080p","title":"The.Salt.Road.1080p.mkv\n💾 4.1 GB 👤 64","infoHash":"1123456789abcdef0123456789abcdef01234567"},
                           {"name":"Example\n1080p","title":"Direct link\n💾 2.3 GB","url":"http:\/\/127.0.0.1:1\/salt-road-1080p.mp4"},
                           {"name":"Example\n720p","title":"Direct link\n💾 1.1 GB","url":"http:\/\/127.0.0.1:1\/salt-road-720p.mp4"}]})");
        manifest.insert("catalogs", catalogs);
        server.setJson(QStringLiteral("/g/manifest.json"), QJsonDocument(manifest).toJson(QJsonDocument::Compact));

        PlayerApplication core(root.filePath(QStringLiteral("data")), root.filePath(QStringLiteral("cache")));
        BrokerSettings s = core.brokerSettings();
        s.loopbackOnly = true;
        TorrentTransport torrents(s);
        FakeTarget target;
        core.start(&target, torrents, false);
        core.addons().uninstallDefaults();
        core.preferences().choosePrivacy(false, false, false, false);
        core.browser().installAddon(server.base() + QStringLiteral("/g/manifest.json"));
        QTRY_COMPARE(core.browser().addons().size(), 1);

        // Local: a folder of the person's own with a few videos.
        {
            const QString movies = root.filePath(QStringLiteral("Movies"));
            QVERIFY(QDir().mkpath(movies));
            for (const char* name : {"Paper Moons (2019).mkv", "orchard_street_1080p.mp4", "Static Hearts.mkv",
                                     "after-the-rain.webm", "Little Engines.mp4"}) {
                QFile file(QDir(movies).filePath(QString::fromLatin1(name)));
                QVERIFY(file.open(QIODevice::WriteOnly));
                file.write(QByteArray(4096, '\0'));
            }
            QVERIFY(core.browser().addFolder(QUrl::fromLocalFile(movies)));
            QTRY_VERIFY_WITH_TIMEOUT(core.browser().localVideoCount() >= 5, 10000);
        }

        // Continue Watching: three titles part-way through.
        const struct { const char* name; int seedOf; double position, duration; } watching[] = {
            {"Glass Harbor", 3, 2350, 6480}, {"Harbor Lights", 12, 1300, 3100}, {"The Iron Bell", 24, 4100, 5600},
        };
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (const auto& w : watching) {
            HistoryEntry e;
            e.adapter = QStringLiteral("stremio");
            e.itemId = QStringLiteral("ex%1").arg(w.seedOf);
            e.itemType = w.seedOf >= 12 && w.seedOf < 24 ? QStringLiteral("series") : QStringLiteral("movie");
            e.itemName = QString::fromUtf8(w.name);
            e.videoId = e.itemId;
            e.key = QStringLiteral("stremio:%1:%1").arg(e.itemId);
            e.position = w.position;
            e.duration = w.duration;
            e.updatedAt = now--;
            e.source = PlayableSource::fromUrl(QUrl(QStringLiteral("http://127.0.0.1:1/x.mkv")), e.itemName);
            e.poster = posterOf.value(e.itemName);
            core.storage().record(e);
        }
        QTRY_COMPARE(core.library().continueWatching().size(), 3);
        // The Library: a mix of saved movies and series.
        for (int k = 0; k < allItems.size() && k < 30; k += 2)
            core.library().add(allItems.at(k));

        QQmlApplicationEngine engine;
        core.exposeTo(engine.rootContext());
        engine.load(QUrl(QStringLiteral("qrc:/CorporalJackie/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QVERIFY(window);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();   // the keyboard focus, for the focus-mode picture
        QVERIFY(QTest::qWaitForWindowActive(window));
        const QString layout = qEnvironmentVariable("CJ_GALLERY_LAYOUT", QStringLiteral("desktop"));
        if (layout == QLatin1String("phone")) {
            window->setMinimumSize(QSize(0, 0));
            window->setProperty("phoneLayout", true);
        }
        if (layout == QLatin1String("tv"))
            core.input().setTvDevice(true);
        if (qEnvironmentVariableIntValue("CJ_GALLERY_PAD") == 1)
            core.input().setGamepads(1, QStringLiteral("Gamepad"));
        core.preferences().setProperty("interfaceSize", size.at(3));
        // CJ_GALLERY_SKY=1: the light Sky palette (Tomer's TV, 2026-12-15).
        if (qEnvironmentVariableIntValue("CJ_GALLERY_SKY") == 1)
            core.preferences().setTheme(QStringLiteral("custom"), QVariantMap{{QStringLiteral("custom"), QVariantMap{
                {QStringLiteral("canvas"), QStringLiteral("#f2f6fa")}, {QStringLiteral("panel"), QStringLiteral("#ffffff")},
                {QStringLiteral("text"), QStringLiteral("#1f2a36")}, {QStringLiteral("accent"), QStringLiteral("#2f6db3")}}}});
        window->resize(size.at(1).toInt(), size.at(2).toInt());
        QTRY_COMPARE(window->width(), size.at(1).toInt());
        QQuickItem* pages = window->findChild<QQuickItem*>(QStringLiteral("pages"));
        QVERIFY(pages);

        auto shoot = [&](const QString& page) {
            QTest::qWait(1500);   // posters load, the resize double buffer settles
            QVERIFY(window->grabWindow().save(QDir(out).filePath(size.at(0) + QLatin1Char('-') + page + QStringLiteral(".png"))));
        };
        QVERIFY(QMetaObject::invokeMethod(pages, "goTop", Q_ARG(QVariant, QStringLiteral("home"))));
        QVERIFY(QMetaObject::invokeMethod(window, "settleScale"));
        shoot(QStringLiteral("home"));
        // The side bar folded to its icons.
        if (layout == QLatin1String("desktop")) {
            core.preferences().setProperty("sideBarCollapsed", true);
            shoot(QStringLiteral("home-folded"));
            core.preferences().setProperty("sideBarCollapsed", false);
        }
        // Focus mode: the D-pad has moved onto the page (a ring shows).
        core.input().press(InputRouter::Down, true);
        core.input().press(InputRouter::Down, false);
        core.input().press(InputRouter::Down, true);
        core.input().press(InputRouter::Down, false);
        shoot(QStringLiteral("home-focus"));
        core.input().setFocusMode(false);
        window->contentItem()->forceActiveFocus();
        // Home again, scrolled past the hero to the add-on's rows.
        QQuickItem* hero = window->findChild<QQuickItem*>(QStringLiteral("homeHero"));
        QVERIFY(hero);
        QQuickItem* flick = hero;
        while (flick && !flick->inherits("QQuickFlickable"))
            flick = flick->parentItem();
        QVERIFY(flick);
        const double end = qMax(0.0, flick->property("contentHeight").toDouble() - flick->height());
        flick->setProperty("contentY", qMin(end, hero->mapToItem(flick->property("contentItem").value<QQuickItem*>(), QPointF(0, hero->height())).y()));
        shoot(QStringLiteral("home-rows"));
        flick->setProperty("contentY", 0);
        // Discover with its first list open.
        QVERIFY(QMetaObject::invokeMethod(pages, "openDiscover"));
        shoot(QStringLiteral("discover"));
        // The D-pad on a poster of the grid's second row.
        if (layout == QLatin1String("tv")) {
            for (int i = 0; i < 4; ++i) {
                core.input().press(InputRouter::Down, true);
                core.input().press(InputRouter::Down, false);
                QTest::qWait(150);
            }
            shoot(QStringLiteral("discover-focus"));
            // Further down: the grid follows the focus (Tomer, 2026-12-15).
            for (int i = 0; i < 3; ++i) {
                core.input().press(InputRouter::Down, true);
                core.input().press(InputRouter::Down, false);
                QTest::qWait(200);
            }
            shoot(QStringLiteral("discover-deep"));
            core.input().setFocusMode(false);
        }
        QVERIFY(QMetaObject::invokeMethod(window, "toggleSettings"));
        shoot(QStringLiteral("settings"));
        QVERIFY(QMetaObject::invokeMethod(window, "toggleSettings"));
        // The search page: its field in the header.
        core.browser().searchAll(QStringLiteral("harbor"), QString());
        QVERIFY(QMetaObject::invokeMethod(pages, "go", Q_ARG(QVariant, QStringLiteral("search"))));
        shoot(QStringLiteral("search"));
        if (layout == QLatin1String("phone")) {
            QVERIFY(QMetaObject::invokeMethod(pages, "goTop", Q_ARG(QVariant, QStringLiteral("more"))));
            shoot(QStringLiteral("more"));
        }
        QVERIFY(QMetaObject::invokeMethod(pages, "goTop", Q_ARG(QVariant, QStringLiteral("library"))));
        shoot(QStringLiteral("library"));
        // The other pages (Gallery look, PR B).
        for (const char* page : {"downloads", "addons", "folders"}) {
            QVERIFY(QMetaObject::invokeMethod(pages, "goTop", Q_ARG(QVariant, QString::fromLatin1(page))));
            shoot(QString::fromLatin1(page));
        }
        // A category of Settings (a phone opens it from the list).
        QVERIFY(QMetaObject::invokeMethod(pages, "openSettingsAt", Q_ARG(QVariant, QStringLiteral("Subtitles"))));
        shoot(QStringLiteral("settings-subtitles"));
        if (layout == QLatin1String("tv")) {
            // Down the rows: the page follows the focus.
            for (int i = 0; i < 4; ++i) {
                core.input().press(InputRouter::Down, true);
                core.input().press(InputRouter::Down, false);
                QTest::qWait(150);
            }
            shoot(QStringLiteral("settings-subtitles-focus"));
            for (const char* group : {"Downloads", "Appearance"}) {
                QVERIFY(QMetaObject::invokeMethod(pages, "openSettingsAt", Q_ARG(QVariant, QString::fromLatin1(group))));
                shoot(QStringLiteral("settings-") + QString::fromLatin1(group).toLower());
            }
            core.input().setFocusMode(false);
        }
        QVERIFY(QMetaObject::invokeMethod(window, "toggleSettings"));
        // Open a link.
        QVERIFY(QMetaObject::invokeMethod(pages, "openLinkRequested"));
        shoot(QStringLiteral("open-link"));
        if (QObject* popup = window->findChild<QObject*>(QStringLiteral("linkPopup")))
            QVERIFY(QMetaObject::invokeMethod(popup, "close"));
        // Upright on a phone: Discover's Filters sheet.
        QVERIFY(QMetaObject::invokeMethod(pages, "openDiscover"));
        if (QObject* sheet = window->findChild<QObject*>(QStringLiteral("filterSheet")); sheet && layout == QLatin1String("phone")
                && window->height() > window->width()) {
            QVERIFY(QMetaObject::invokeMethod(sheet, "open"));
            shoot(QStringLiteral("discover-filters"));
            QVERIFY(QMetaObject::invokeMethod(sheet, "close"));
        }
        // A film's details.
        QVERIFY(QMetaObject::invokeMethod(&core.browser(), "openRowItem", Q_ARG(bool, false), Q_ARG(int, 0), Q_ARG(int, 0)));
        QVERIFY(QMetaObject::invokeMethod(pages, "go", Q_ARG(QVariant, QStringLiteral("detail"))));
        QTRY_VERIFY(!core.browser().detailLoading());
        shoot(QStringLiteral("detail"));
        // Its streams, as Find Streams lists them.
        if (QQuickItem* find = window->findChild<QQuickItem*>(QStringLiteral("findStreams"))) {
            QVERIFY(QMetaObject::invokeMethod(find, "clicked"));
            QTRY_VERIFY(!core.browser().streamsLoading());
            shoot(QStringLiteral("detail-streams"));
        }
        if (qEnvironmentVariableIsSet("CJ_GALLERY_PATHS"))
            qInfo().noquote() << server.paths().join(QLatin1Char('\n'));
    }
};

QTEST_MAIN(UiGallery)
#include "ui_gallery.moc"
