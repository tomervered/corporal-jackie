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
//   CJ_GALLERY_ONLY   player: only the player's pictures (mock-ups 13 to 17);
//                     detail: only a film's details with its streams
//                     startup: only the first-run screen (mock-ups start-1..3)
//                     new: only the add-on store, the calendar, the trailer
//                     button, a poster's preview and the language setting
//   CJ_GALLERY_MIRROR 1: also lists what does not turn for a right-to-left
//                     language (MirrorCheck.h)
//   CJ_GALLERY_CUT    1: also lists the texts that do not fit and end in "…"
//   CJ_GALLERY_LANG   the app's language (en, he, ...; default en)
//
// The interface size is set through a property, so the same file also builds
// against a version of the app from before the setting existed.

#include "PlayerApplication.h"
#include "AddonStore.h"
#include "CatalogBrowser.h"
#include "ReleaseCalendar.h"
#include "FakeHttpServer.h"
#include "FakeTarget.h"
#include "MirrorCheck.h"

#include <functional>
#include "InputRouter.h"
#include "FilePicker.h"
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
#include <QQuickPaintedItem>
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

// The video: a still (a figure on a horizon, as in the mock-ups), drawn
// 16:9 in the middle of the item with black bars, as mpv would.
class FakeVideoSurface : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(cj::PlaybackSession* playbackSession MEMBER m_session NOTIFY sessionChanged)
    Q_PROPERTY(bool covered MEMBER m_covered)
public:
    static QImage& still() { static QImage image; return image; }
    void paint(QPainter* p) override
    {
        p->fillRect(boundingRect(), Qt::black);
        if (still().isNull() || width() < 2 || height() < 2)
            return;
        QSizeF fit = QSizeF(16, 9).scaled(size(), Qt::KeepAspectRatio);
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        p->drawImage(QRectF(QPointF((width() - fit.width()) / 2, (height() - fit.height()) / 2), fit), still());
    }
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

    // The first-run screen: as it opens (on a TV the focus on Play torrents),
    // scrolled to its buttons when it does not fit, and after "Turn all on".
    static void startupPictures(QQuickWindow* window, const std::function<void(const QString&)>& shoot)
    {
        QQuickItem* screen = window->findChild<QQuickItem*>(QStringLiteral("privacyScreen"));
        QVERIFY(screen && screen->isVisible());
        shoot(QStringLiteral("startup"));
        QQuickItem* allOn = screen->findChild<QQuickItem*>(QStringLiteral("privacyTurnAllOn"));
        QVERIFY(allOn);
        QQuickItem* flick = allOn;
        while (flick && !flick->inherits("QQuickFlickable"))
            flick = flick->parentItem();
        QVERIFY(flick);
        const double end = flick->property("contentHeight").toDouble() - flick->height();
        if (end > 1) {
            flick->setProperty("contentY", end);
            shoot(QStringLiteral("startup-bottom"));
        }
        QVERIFY(QMetaObject::invokeMethod(screen, "turnAllOn"));
        shoot(QStringLiteral("startup-all-on"));
    }

    // The add-on store, the calendar, the trailer button, a poster's preview
    // and the language setting.
    template<typename Shoot>
    static void newPictures(QQuickWindow* window, PlayerApplication& core, QQuickItem* pages, const Shoot& shoot, const QString& layout)
    {
        std::function<QQuickItem*(QQuickItem*, const QString&)> look = [&](QQuickItem* i, const QString& name) -> QQuickItem* {
            if (i->objectName() == name && i->isVisible())
                return i;
            for (QQuickItem* c : i->childItems())
                if (QQuickItem* f = look(c, name))
                    return f;
            return nullptr;
        };
        auto find = [&](const char* name) { return look(window->contentItem(), QString::fromLatin1(name)); };
        QVERIFY(QMetaObject::invokeMethod(pages, "goTop", Q_ARG(QVariant, QStringLiteral("addons"))));
        QTRY_VERIFY(find("addonsStoreTab"));
        QVERIFY(QMetaObject::invokeMethod(find("addonsStoreTab"), "clicked"));
        QTRY_VERIFY(!core.browser().property("store").value<AddonStore*>()->property("entries").toList().isEmpty());
        shoot(QStringLiteral("addon-store"));
        core.calendar().refresh(true);
        QTRY_VERIFY_WITH_TIMEOUT(!core.calendar().property("loading").toBool(), 15000);
        QVERIFY(QMetaObject::invokeMethod(pages, "go", Q_ARG(QVariant, QStringLiteral("calendar"))));
        shoot(QStringLiteral("calendar"));
        QVERIFY(QMetaObject::invokeMethod(pages, "openSettingsAt", Q_ARG(QVariant, QStringLiteral("Appearance"))));
        shoot(QStringLiteral("settings-language"));
        QVERIFY(QMetaObject::invokeMethod(window, "toggleSettings"));
        QVERIFY(QMetaObject::invokeMethod(pages, "openDiscover"));
        QTRY_VERIFY(!core.browser().property("items").toList().isEmpty());
        QTest::qWait(500);
        if (layout == QLatin1String("desktop")) {
            QQuickItem* tile = nullptr;
            QQuickItem* grid = find("discoverGrid");
            QVERIFY(grid);
            QVERIFY(QMetaObject::invokeMethod(grid, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, tile), Q_ARG(int, 1)));
            QQuickItem* card = window->findChild<QQuickItem*>(QStringLiteral("discoverPreview"));
            QVERIFY(tile && card);
            QVERIFY(QMetaObject::invokeMethod(card, "offer", Q_ARG(QVariant, QVariant::fromValue(tile)), Q_ARG(QVariant, 1)));
            QTRY_VERIFY_WITH_TIMEOUT(card->property("shown").toBool() && card->opacity() == 1, 5000);
            shoot(QStringLiteral("discover-preview"));
            QVERIFY(QMetaObject::invokeMethod(card, "close"));
        }
        QVERIFY(QMetaObject::invokeMethod(&core.browser(), "openItem", Q_ARG(int, 0)));
        QVERIFY(QMetaObject::invokeMethod(pages, "go", Q_ARG(QVariant, QStringLiteral("detail"))));
        QTRY_VERIFY(!core.browser().detailLoading());
        shoot(QStringLiteral("detail-trailer"));
    }

    // The player (mock-ups 13 to 17): a film with chapters and tracks, its
    // cards one by one, then an episode of Tidewater and its Episodes card.
    template<typename Shoot>
    void playerPictures(QQuickWindow* window, PlayerApplication& core, FakeTarget& target, const QString&,
                        const Shoot& shoot, const QString& layout)
    {
        FakeVideoSurface::still() = poster(QString(), 9, 1280, 720, false);
        PlaybackSession& session = core.session();
        QQuickItem* bar = window->findChild<QQuickItem*>(QStringLiteral("controlBar"));
        QVERIFY(bar);
        auto controls = [&] { QVERIFY(QMetaObject::invokeMethod(window, "showControls")); };
        auto panel = [&](const char* name) {
            QVERIFY(QMetaObject::invokeMethod(bar, "closePanel"));
            if (*name)
                QVERIFY(QMetaObject::invokeMethod(bar, "togglePanel", Q_ARG(QVariant, QString::fromLatin1(name))));
            controls();
        };
        auto start = [&](const QString& url, const QString& title, double duration, double position) {
            session.openPath(url);
            emit target.titleChanged(title);
            target.startPlaying(duration);
            target.movePosition(position);
            QTRY_VERIFY(session.hasMedia());
            emit target.chaptersChanged({{0, QStringLiteral("Arrival")}, {1120, QStringLiteral("The Harbor Office")},
                                         {2830, QStringLiteral("The Pier")}, {4265, QStringLiteral("Storm Warning")},
                                         {5960, QStringLiteral("Low Water")}});
            auto track = [](Track::Type type, int id, const char* title, const char* lang, const char* codec, int channels, bool on) {
                Track t;
                t.type = type; t.id = id; t.title = QString::fromUtf8(title); t.language = QString::fromLatin1(lang);
                t.codec = QString::fromLatin1(codec); t.channels = channels; t.selected = on;
                return t;
            };
            emit target.tracksChanged({
                track(Track::Type::Video, 1, "", "", "hevc", 0, true),
                track(Track::Type::Subtitle, 1, "", "en", "subrip", 0, true),
                track(Track::Type::Subtitle, 2, "SDH", "en", "subrip", 0, false),
                track(Track::Type::Subtitle, 3, "", "he", "ass", 0, false),
                track(Track::Type::Audio, 1, "", "en", "eac3", 6, true),
                track(Track::Type::Audio, 2, "", "fr", "aac", 2, false),
                track(Track::Type::Audio, 3, "Commentary", "en", "aac", 2, false),
            });
            emit target.volumeChanged(110, false);
            emit target.statsChanged({{QStringLiteral("Codec"), QStringLiteral("hevc")}, {QStringLiteral("Resolution"), QStringLiteral("1920×1080")},
                                      {QStringLiteral("FPS"), QStringLiteral("23.976")}, {QStringLiteral("Decoder"), QStringLiteral("d3d11va (hardware)")},
                                      {QStringLiteral("HW decoding"), QStringLiteral("allowed")},
                                      {QStringLiteral("Upscaler"), QStringLiteral("NVIDIA VSR to window size")},
                                      {QStringLiteral("Upscaler now"), QStringLiteral("NVIDIA VSR → 2560×1440")},
                                      {QStringLiteral("Dropped frames"), QStringLiteral("0 drawing, 0 decoding")},
                                      {QStringLiteral("Late frames"), QStringLiteral("0 delayed, 0 mistimed")}});
            session.setSubtitleDelay(0.3);
            QTRY_VERIFY(!window->findChild<QQuickItem*>(QStringLiteral("pages"))->isVisible());
        };
        if (layout == QLatin1String("phone"))
            QVERIFY(QMetaObject::invokeMethod(window, "settleScale"));
        // Opening: the stream is still being found and read.
        session.openPath(QStringLiteral("http://127.0.0.1:1/glass-harbor.mkv"));
        emit target.titleChanged(QStringLiteral("Glass Harbor"));
        QTRY_VERIFY(session.loading());
        shoot(QStringLiteral("player-opening"));
        start(QStringLiteral("http://127.0.0.1:1/glass-harbor.mkv"), QStringLiteral("Glass Harbor"), 7440, 3032);
        panel("");
        shoot(QStringLiteral("player"));
        // The picture alone: controls hidden.
        window->setProperty("controlsVisible", false);
        shoot(QStringLiteral("player-controls-hidden"));
        // Buffering in the middle of the film.
        emit target.bufferingChanged(true, 42);
        controls();
        shoot(QStringLiteral("player-buffering"));
        emit target.bufferingChanged(false, 100);
        // A jump: the "+0:30" mark over the time (PC and phone).
        if (layout != QLatin1String("tv")) {
            window->setProperty("jumpText", QStringLiteral("+0:30"));
            controls();
            shoot(QStringLiteral("player-jump"));
            window->setProperty("jumpText", QString());
        }
        // A remote or pad: the ring on Play (a TV: Play turns white), and
        // elsewhere one step right of it.
        QVERIFY(QMetaObject::invokeMethod(bar, "padMove", Q_ARG(QVariant, QStringLiteral("up"))));
        if (layout != QLatin1String("tv"))
            QVERIFY(QMetaObject::invokeMethod(bar, "padMove", Q_ARG(QVariant, QStringLiteral("right"))));
        controls();
        shoot(QStringLiteral("player-remote-ring"));
        if (layout == QLatin1String("phone")) {
            // A double tap on the right: the skip mark alone.
            QVERIFY(QMetaObject::invokeMethod(bar, "padClear"));
            // (Set by hand: the real cue's timer ends before the picture.)
            window->setProperty("tapTotal", 30);
            window->setProperty("tapSide", 1);
            shoot(QStringLiteral("player-double-tap"));
            window->setProperty("tapSide", 0);
            window->setProperty("tapTotal", 0);
            // The rotate button set to fixed landscape, then fixed portrait.
            window->setProperty("playWay", QStringLiteral("landscape"));
            controls();
            shoot(QStringLiteral("player-rotate-landscape"));
            window->setProperty("playWay", QStringLiteral("portrait"));
            controls();
            shoot(QStringLiteral("player-rotate-portrait"));
            window->setProperty("playWay", QStringLiteral("auto"));
        }
        QVERIFY(QMetaObject::invokeMethod(bar, "padClear"));
        if (layout != QLatin1String("desktop")) {
            // The volume button's three looks: muted, 100 and 150.
            emit target.volumeChanged(0, true);
            controls();
            shoot(QStringLiteral("player-volume-muted"));
            emit target.volumeChanged(150, false);
            controls();
            shoot(QStringLiteral("player-volume-150"));
            emit target.volumeChanged(110, false);
        }
        target.setState(PlaybackState::Paused);
        controls();
        shoot(QStringLiteral("player-paused"));
        target.setState(PlaybackState::Playing);
        if (layout == QLatin1String("desktop")) {
            panel("volume");
            shoot(QStringLiteral("player-volume"));
        }
        panel("tracks");
        bar->setProperty("tracksTab", QStringLiteral("subtitles"));
        shoot(QStringLiteral("player-audio-subtitles"));
        bar->setProperty("tracksTab", QStringLiteral("style"));
        shoot(QStringLiteral("player-style-tab"));
        bar->setProperty("tracksTab", QStringLiteral("audio"));
        shoot(QStringLiteral("player-audio-tab"));
        // A remote or pad inside the card: the ring on its first row.
        QVERIFY(QMetaObject::invokeMethod(bar, "padMove", Q_ARG(QVariant, QStringLiteral("down"))));
        shoot(QStringLiteral("player-card-ring"));
        QVERIFY(QMetaObject::invokeMethod(bar, "padClear"));
        bar->setProperty("tracksTab", QStringLiteral("subtitles"));
        session.setProperty("upscaler", QStringLiteral("nvidia"));
        panel("settings");
        shoot(QStringLiteral("player-settings"));
        panel("picture");
        shoot(QStringLiteral("player-picture"));
        panel("chapters");
        shoot(QStringLiteral("player-chapters"));
        panel("");
        window->setProperty("statsVisible", true);
        shoot(QStringLiteral("player-stats"));
        window->setProperty("statsVisible", false);

        // Every menu: each card's lists opened one by one, and (a remote or
        // pad) the ring on a few of their rows.
        auto menu = [&](const char* name, const char* choice, const QString& shotName) {
            panel(name);
            bar->setProperty("openChoice", QString::fromLatin1(choice));
            controls();
            shoot(shotName);
        };
        auto ringAt = [&](const char* name, const char* tab, int downs, int rights, const QString& shotName) {
            panel(name);
            if (*tab)
                bar->setProperty("tracksTab", QString::fromLatin1(tab));
            for (int i = 0; i < downs; ++i)
                QVERIFY(QMetaObject::invokeMethod(bar, "padMove", Q_ARG(QVariant, QStringLiteral("down"))));
            for (int i = 0; i < rights; ++i)
                QVERIFY(QMetaObject::invokeMethod(bar, "padMove", Q_ARG(QVariant, QStringLiteral("right"))));
            controls();
            shoot(shotName);
            QVERIFY(QMetaObject::invokeMethod(bar, "padClear"));
        };
        bar->setProperty("tracksTab", QStringLiteral("style"));
        for (const char* c : {"subSize", "subColor", "subOutline", "subBackground", "subFont"})
            menu("tracks", c, QStringLiteral("menu-style-%1").arg(QString::fromLatin1(c + 3).toLower()));
        bar->setProperty("tracksTab", QStringLiteral("subtitles"));
        menu("settings", "upscaler", QStringLiteral("menu-settings-upscaler"));
        for (const char* c : {"aspect", "crop", "upscaleTo"})
            menu("picture", c, QStringLiteral("menu-picture-%1").arg(QString::fromLatin1(c).toLower()));
        session.setEqualizer(QStringLiteral("brightness"), 20);
        session.setEqualizer(QStringLiteral("contrast"), -15);
        menu("picture", "", QStringLiteral("menu-picture-changed"));
        session.resetEqualizer();
        if (layout == QLatin1String("desktop")) {
            menu("shortcuts", "", QStringLiteral("menu-shortcuts"));
        }
        // The ring: on a tab, on a list row, on the speed pills (the picked
        // one and the next), on the Timing pills, on a slider.
        // The ring put straight on a named control (the n-th shown one).
        auto ringOn = [&](const char* name, const char* tab, const char* item, int nth, const QString& shotName) {
            panel(name);
            if (*tab)
                bar->setProperty("tracksTab", QString::fromLatin1(tab));
            controls();
            QTest::qWait(300);
            QList<QQuickItem*> shown;
            std::function<void(QQuickItem*)> walk = [&](QQuickItem* i) {
                if (i->objectName() == QLatin1String(item) && i->isVisible())
                    shown.append(i);
                for (QQuickItem* c : i->childItems())
                    walk(c);
            };
            walk(window->contentItem());
            std::sort(shown.begin(), shown.end(), [](QQuickItem* a, QQuickItem* b) { return a->mapToScene({}).x() < b->mapToScene({}).x(); });
            if (nth >= shown.size())
                return;   // not on this layout (a PC's cards have no X)
            QVERIFY(QMetaObject::invokeMethod(bar, "padSet", Q_ARG(QVariant, QVariant::fromValue(shown.at(nth)))));
            controls();
            shoot(shotName);
            QVERIFY(QMetaObject::invokeMethod(bar, "padClear"));
        };
        ringOn("tracks", "subtitles", "audioTab", 0, QStringLiteral("menu-ring-tab"));
        ringOn("tracks", "subtitles", "panelClose", 0, QStringLiteral("menu-ring-close"));
        ringAt("tracks", "subtitles", 3, 0, QStringLiteral("menu-ring-row"));
        ringAt("tracks", "subtitles", 9, 0, QStringLiteral("menu-ring-timing"));
        ringOn("settings", "", "speedChip", 2, QStringLiteral("menu-ring-speed-picked"));
        ringOn("settings", "", "speedChip", 5, QStringLiteral("menu-ring-speed"));
        ringAt("settings", "", 4, 0, QStringLiteral("menu-ring-settings-row"));
        ringAt("picture", "", 5, 0, QStringLiteral("menu-ring-slider"));
        ringAt("chapters", "", 2, 0, QStringLiteral("menu-ring-chapter"));

        // A file with a hundred chapters (a concert, a rip with a mark every
        // scene): every chapter is a thin gap in the seek bar.
        {
            QList<Chapter> many;
            for (int i = 0; i < 100; ++i)
                many.append(Chapter{i * 74.0 + (i % 3) * 9.0, QStringLiteral("Scene %1").arg(i + 1)});
            emit target.chaptersChanged(many);
            panel("");
            shoot(QStringLiteral("player-many-chapters"));
            emit target.chaptersChanged({{0, QStringLiteral("Arrival")}, {1120, QStringLiteral("The Harbor Office")},
                                         {2830, QStringLiteral("The Pier")}, {4265, QStringLiteral("Storm Warning")},
                                         {5960, QStringLiteral("Low Water")}});
        }

        // An episode: Tidewater, season 2, episode 4.
        CatalogBrowser& browser = core.browser();
        browser.openPreview(MetaPreview{QStringLiteral("stremio"), QStringLiteral("Example Films"), QStringLiteral("ex15"),
                                        QStringLiteral("series"), QStringLiteral("Tidewater"), {}, {}, {}, {}});
        QTRY_VERIFY(!browser.detailLoading());
        const QVariantList videos = browser.videos();
        int episode = -1;
        for (int i = 0; i < videos.size(); ++i)
            if (videos.at(i).toMap().value(QStringLiteral("id")).toString() == QLatin1String("ex15:2:4"))
                episode = i;
        QVERIFY(episode >= 0);
        browser.openVideo(episode);
        QTRY_VERIFY(!browser.streamsLoading() && !browser.streams().isEmpty());
        browser.play(0);
        target.startPlaying(3120);
        target.movePosition(1260);
        emit target.chaptersChanged({});
        emit target.volumeChanged(100, false);
        QTRY_VERIFY(browser.playingEpisodes().size() == 12);
        panel("");
        shoot(QStringLiteral("player-series"));
        panel("episodes");
        shoot(QStringLiteral("player-episodes"));
        // The seasons list, and the ring on an episode.
        if (QQuickItem* episodes = window->findChild<QQuickItem*>(QStringLiteral("episodesPanel"))) {
            episodes->setProperty("view", QStringLiteral("seasons"));
            controls();
            shoot(QStringLiteral("menu-seasons"));
            episodes->setProperty("view", QStringLiteral("episodes"));
        }
        ringAt("episodes", "", 2, 0, QStringLiteral("menu-ring-episode"));
        panel("");
        // The same episode with chapters of its own (recap, cold open, ...):
        // both Chapters and Episodes on the bar.
        emit target.chaptersChanged({{0, QStringLiteral("Recap")}, {95, QStringLiteral("Cold Open")},
                                     {410, QStringLiteral("Opening Titles")}, {470, QStringLiteral("Part One")},
                                     {1580, QStringLiteral("Part Two")}, {2950, QStringLiteral("End Credits")}});
        panel("");
        shoot(QStringLiteral("player-series-chapters"));
        panel("chapters");
        shoot(QStringLiteral("player-series-chapters-open"));
        panel("");
        // The last 30 seconds: the next episode's card, with the bar and
        // without, and counting down with "Play next episode by itself" on.
        emit target.chaptersChanged({});
        target.movePosition(3100);
        controls();
        shoot(QStringLiteral("player-up-next"));
        window->setProperty("controlsVisible", false);
        QTest::qWait(300);
        shoot(QStringLiteral("player-up-next-bar-hidden"));
        core.preferences().setAutoNextEpisode(true);
        QTest::qWait(100);
        shoot(QStringLiteral("player-up-next-countdown"));
        core.preferences().setAutoNextEpisode(false);
        target.movePosition(1260);
        session.stop();
        target.setState(PlaybackState::Idle);
        QTRY_VERIFY(!session.hasMedia());
    }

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
        qmlRegisterType<FilePicker>("CorporalJackie.Player", 1, 0, "FilePicker");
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
            {"behaviorHints", QJsonObject{{"configurable", true}}},   // the Configure button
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
                QJsonObject meta{{"id", itemId}, {"type", type}, {"name", titles[i].name},
                                 {"releaseInfo", titles[i].year}, {"genres", QJsonArray{titles[i].genre}},
                                 {"poster", url},
                                 {"background", server.base() + QStringLiteral("/img/%1-wide.png").arg(itemId)},
                                 {"description", "An invented film for these pictures. A short story of a town, a road and the people on it."}};
                if (itemId == QLatin1String("ex0")) {
                    meta["name"] = "The Salt Road: Homecoming";
                    meta["genres"] = QJsonArray{"science fiction film", "action film", "adventure film"};
                    meta["description"] = "An invented film for these pictures.";
                    meta["cast"] = QJsonArray{"Ada Merrow", "Tomas Hale", "June Okafor", "Eli Vance", "Mara Lind", "Per Holt"};
                    meta["director"] = QJsonArray{"Nora Quill"};
                    meta["trailers"] = QJsonArray{QJsonObject{{"source", "dQw4w9WgXcQ"}, {"type", "Trailer"}}};
                }
                // Tidewater: two seasons of invented episodes with stills
                // (the player's Episodes card).
                if (QString::fromUtf8(titles[i].name) == QLatin1String("Tidewater")) {
                    static const char* names[] = {"Fog Bank", "Keeper's Lamp", "Salt Ledger", "The Logbook", "Undertow", "North by Wind"};
                    QJsonArray videos;
                    for (int season = 1; season <= 2; ++season)
                        for (int e = 1; e <= 6; ++e) {
                            const QString still = QStringLiteral("%1-s%2e%3").arg(itemId).arg(season).arg(e);
                            const QString stillFile = root.filePath(still + QStringLiteral(".png"));
                            QVERIFY(poster(QString(), e * 5 + season, 480, 270, false).save(stillFile));
                            FakeHttpServer::Answer a;
                            a.contentType = "image/png";
                            a.filePath = stillFile;
                            server.set(QStringLiteral("/img/%1.png").arg(still), a);
                            const QString videoId = QStringLiteral("%1:%2:%3").arg(itemId).arg(season).arg(e);
                            const QDate out = QDate::currentDate().addDays((season - 2) * 200 + (e - 3) * 5);
                            videos.append(QJsonObject{{"id", videoId}, {"season", season}, {"episode", e},
                                                      {"released", out.toString(Qt::ISODate) + QStringLiteral("T00:00:00.000Z")},
                                                      {"title", season == 2 ? names[e - 1] : QStringLiteral("Chapter %1").arg(e)},
                                                      {"thumbnail", server.base() + QStringLiteral("/img/%1.png").arg(still)}});
                            server.setJson(QStringLiteral("/g/stream/series/%1.json").arg(videoId),
                                           R"({"streams":[{"name":"Example\n1080p","title":"Direct link\n💾 1.4 GB","url":"http:\/\/127.0.0.1:1\/tidewater.mkv"},
                                               {"name":"Example\n720p","title":"Direct link\n💾 0.7 GB","url":"http:\/\/127.0.0.1:1\/tidewater-720p.mkv"}]})");
                        }
                    meta.insert("videos", videos);
                    meta.insert("runtime", "52 min");
                }
                // The other series: this season's episodes, a week apart (the
                // calendar).
                if (QByteArrayView(type) == "series" && !meta.contains("videos")) {
                    QJsonArray videos;
                    for (int e = 1; e <= 8; ++e)
                        videos.append(QJsonObject{{"id", QStringLiteral("%1:1:%2").arg(itemId).arg(e)}, {"season", 1}, {"episode", e},
                                                  {"title", QStringLiteral("Chapter %1").arg(e)},
                                                  {"released", QDate::currentDate().addDays((e - 4) * 7 + i % 5).toString(Qt::ISODate)
                                                               + QStringLiteral("T00:00:00.000Z")}});
                    meta.insert("videos", videos);
                }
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
        {
            // Many streams, as a big add-on lists them.
            QJsonArray many;
            const char* q[] = {"2160p", "1080p", "1080p", "720p"};
            for (int n = 0; n < 24; ++n) {
                const QString quality = QString::fromLatin1(q[n % 4]);
                const QString provider = n % 3 == 2 ? QStringLiteral("Harbor") : QStringLiteral("Example");
                const QString hash = QStringLiteral("%1").arg(n, 40, 16, QLatin1Char('0'));
                many.append(QJsonObject{
                    {"name", provider + QStringLiteral("\n") + quality},
                    {"title", QStringLiteral("The Salt Road (2026) (%1) - V%2\n👤 %3 💾 %4 GB ⚙️ EXT").arg(quality).arg(n % 3 + 1)
                                  .arg(1400 - n * 53).arg(QString::number(14.2 - n * 0.5, 'f', 1))},
                    {"infoHash", hash}});
            }
            server.setJson(QStringLiteral("/g/stream/movie/ex0.json"),
                           QJsonDocument(QJsonObject{{"streams", many}}).toJson(QJsonDocument::Compact));
        }
        manifest.insert("catalogs", catalogs);
        server.setJson(QStringLiteral("/g/manifest.json"), QJsonDocument(manifest).toJson(QJsonDocument::Compact));

        PlayerApplication core(root.filePath(QStringLiteral("data")), root.filePath(QStringLiteral("cache")));
        BrokerSettings s = core.brokerSettings();
        s.loopbackOnly = true;
        TorrentTransport torrents(s);
        FakeTarget target;
        core.start(&target, torrents, false);
        core.addons().uninstallDefaults();
        core.preferences().setLanguage(qEnvironmentVariable("CJ_GALLERY_LANG", QStringLiteral("en")));
        // The add-on store's directory: invented add-ons.
        {
            QJsonArray listed;
            const struct { const char* id; const char* name; const char* what; QJsonArray gives; bool p2p, setup; } made[] = {
                {"open-shorts", "Open Shorts", "Short films their makers gave away for free, in 40 languages.", {"catalog", "meta", "stream"}, false, false},
                {"town-archive", "Town Archive", "Newsreels and home movies from city archives.", {"catalog", "meta", "stream"}, false, false},
                {"subs-together", "Subtitles Together", "Subtitles written by volunteers, for films and series.", {"subtitles"}, false, true},
                {"seed-library", "Seed Library", "Public domain films shared by people with BitTorrent.", {"stream"}, true, false},
                {"air-dates", "Air Dates", "When the next episode is on, for 9,000 series.", {"meta"}, false, false},
                {"night-radio", "Night Radio", "Radio plays from 1930 to 1960.", {"catalog", "stream"}, false, false},
                {"stage-door", "Stage Door", "Recorded theatre from small companies.", {"catalog", "meta", "stream"}, false, true},
            };
            for (const auto& a : made)
                listed.append(QJsonObject{{"transportName", "http"}, {"transportUrl", QStringLiteral("https://%1.example/manifest.json").arg(QString::fromLatin1(a.id))},
                                          {"manifest", QJsonObject{{"id", QStringLiteral("org.example.") + QString::fromLatin1(a.id)}, {"version", "1.0.0"}, {"name", a.name},
                                                                   {"description", a.what}, {"resources", a.gives}, {"types", QJsonArray{"movie"}},
                                                                   {"behaviorHints", QJsonObject{{"p2p", a.p2p}, {"configurable", a.setup}, {"configurationRequired", a.setup}}}}}});
            server.setJson(QStringLiteral("/store.json"), QJsonDocument(QJsonObject{{"addons", listed}}).toJson(QJsonDocument::Compact));
            core.browser().property("store").value<AddonStore*>()->setDirectory(QUrl(server.base() + QStringLiteral("/store.json")));
        }
        const bool startupOnly = qEnvironmentVariable("CJ_GALLERY_ONLY") == QLatin1String("startup");
        if (!startupOnly)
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

        const std::unique_ptr<QObject> themeHolder(test::themeOf(engine));
        QObject* theme = themeHolder->property("theme").value<QObject*>();
        auto shoot = [&](const QString& page) {
            QTest::qWait(1500);   // posters load, the resize double buffer settles
            // CJ_GALLERY_MIRROR=1: also say what does not turn for Hebrew.
            if (qEnvironmentVariableIntValue("CJ_GALLERY_MIRROR") == 1 && pages->isVisible())
                for (const QString& line : test::notMirrored(window, pages, theme))
                    qInfo().noquote() << "MIRROR" << page << line;
            if (qEnvironmentVariableIntValue("CJ_GALLERY_CUT") == 1)
                for (const QString& text : test::cutShort(window->contentItem()))
                    qInfo().noquote() << "CUT" << page << text;
            QVERIFY(window->grabWindow().save(QDir(out).filePath(size.at(0) + QLatin1Char('-') + page + QStringLiteral(".png"))));
        };
        QVERIFY(QMetaObject::invokeMethod(pages, "goTop", Q_ARG(QVariant, QStringLiteral("home"))));
        QVERIFY(QMetaObject::invokeMethod(window, "settleScale"));
        if (startupOnly) {
            startupPictures(window, shoot);
            return;
        }
        if (qEnvironmentVariable("CJ_GALLERY_ONLY") == QLatin1String("detail")) {
            core.preferences().setFindStreamsAutomatically(true);
            QTest::qWait(1500);   // Home's rows come in
            QVERIFY(QMetaObject::invokeMethod(&core.browser(), "openRowItem", Q_ARG(bool, false), Q_ARG(int, 0), Q_ARG(int, 0)));
            QVERIFY(QMetaObject::invokeMethod(pages, "go", Q_ARG(QVariant, QStringLiteral("detail"))));
            QTRY_VERIFY(!core.browser().detailLoading());
            std::function<QQuickItem*(QQuickItem*)> look = [&](QQuickItem* i) -> QQuickItem* {
                if (i->objectName() == QLatin1String("detailPage")) return i;
                for (QQuickItem* c : i->childItems())
                    if (QQuickItem* f = look(c)) return f;
                return nullptr;
            };
            QCursor::setPos(window->mapToGlobal(QPoint(1, 1)));   // no row lit by the mouse
            QTRY_VERIFY(look(window->contentItem()));
            QQuickItem* detail = look(window->contentItem());
            QVERIFY(QMetaObject::invokeMethod(detail, "askForStreams"));
            QTRY_VERIFY(!core.browser().streamsLoading());
            QVERIFY(core.browser().streams().size() > 4);
            shoot(QStringLiteral("detail-streams"));
            // Further down, and with the last row in view.
            QQuickItem* list = detail->findChild<QQuickItem*>(QStringLiteral("movieStreams"));
            QVERIFY(list);
            QVERIFY(QMetaObject::invokeMethod(list, "scrollTo", Q_ARG(QVariant, detail->width() * 0.25)));
            shoot(QStringLiteral("detail-streams-nudged"));
            QVERIFY(QMetaObject::invokeMethod(list, "scrollTo", Q_ARG(QVariant, detail->height() * 0.9)));
            shoot(QStringLiteral("detail-streams-down"));
            for (int i = 0; i < 12; ++i)   // the rows' heights are known only once shown
                QVERIFY(QMetaObject::invokeMethod(list, "scrollTo", Q_ARG(QVariant, 1e6)));
            shoot(QStringLiteral("detail-streams-end"));
            return;
        }
        if (qEnvironmentVariable("CJ_GALLERY_ONLY") == QLatin1String("new")) {
            newPictures(window, core, pages, shoot, layout);
            return;
        }
        if (qEnvironmentVariable("CJ_GALLERY_ONLY") == QLatin1String("player")) {
            playerPictures(window, core, target, server.base(), shoot, layout);
            return;
        }
        shoot(QStringLiteral("home"));
        // A TV: a row's end, its See all tile lit (the remote's way to it).
        if (layout == QLatin1String("tv")) {
            QList<QQuickItem*> lists;
            std::function<void(QQuickItem*)> walk = [&](QQuickItem* i) {
                if (i->objectName() == QLatin1String("posterRowList") && i->isVisible() && i->property("seeAllTile").toBool())
                    lists.append(i);
                for (QQuickItem* c : i->childItems())
                    walk(c);
            };
            walk(window->contentItem());
            if (!lists.isEmpty()) {
                QQuickItem* list = lists.first();
                list->forceActiveFocus();
                list->setProperty("currentIndex", list->property("count").toInt() - 1);
                list->setProperty("onSeeAll", true);
                QMetaObject::invokeMethod(list, "positionViewAtEnd");
                shoot(QStringLiteral("home-see-all"));
                list->setProperty("onSeeAll", false);
                QMetaObject::invokeMethod(list, "positionViewAtBeginning");
            }
        }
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
        newPictures(window, core, pages, shoot, layout);
        playerPictures(window, core, target, server.base(), shoot, layout);
        if (qEnvironmentVariableIsSet("CJ_GALLERY_PATHS"))
            qInfo().noquote() << server.paths().join(QLatin1Char('\n'));
    }
};

QTEST_MAIN(UiGallery)
#include "ui_gallery.moc"
