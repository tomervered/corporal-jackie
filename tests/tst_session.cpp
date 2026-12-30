// PlaybackSession tests against the fake target: commands go out, events come in,
// optional features respect capabilities, and resume points are emitted.

#include "FakeTarget.h"
#include "PlaybackSession.h"

#include <QFileInfo>
#include <QSignalSpy>
#include <QtTest>

using namespace cj;

class TestSession : public QObject
{
    Q_OBJECT

private:
    static void startItem(PlaybackSession& s, FakeTarget& t, double duration = 100)
    {
        s.open(QUrl(QStringLiteral("file:///videos/movie.mkv")));
        t.startPlaying(duration);
    }

private slots:
    void heldArrowKeepsJumpingFromTheSeekTarget()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t, 600);
        t.movePosition(100);
        // Three quick jumps while the target has not reported a new position
        // yet (a torrent seek takes a moment): each adds to the last target.
        s.seekRelative(10);
        s.seekRelative(10);
        s.seekRelative(10);
        QVERIFY(t.sent(QStringLiteral("seek 110")));
        QVERIFY(t.sent(QStringLiteral("seek 120")));
        QVERIFY(t.sent(QStringLiteral("seek 130")));
        // Once there, relative seeks start from the real position again.
        t.movePosition(130.2);
        t.movePosition(131);
        s.seekRelative(-10);
        QVERIFY(t.sent(QStringLiteral("seek 121")));
    }

    void resolversClaimInputFirst()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        s.addSourceResolver([](const QString& input) -> std::optional<PlayableSource> {
            if (!input.startsWith(QLatin1String("magnet:")))
                return std::nullopt;
            return PlayableSource::fromUrl(QUrl(QStringLiteral("torrent://abc")), QStringLiteral("A movie"));
        });
        s.openPath(QStringLiteral("magnet:?xt=urn:btih:abc"));
        QVERIFY(t.sent(QStringLiteral("load torrent://abc 0")));
        QCOMPARE(s.title(), QStringLiteral("A movie"));

        // Not claimed: a plain path (absolute paths differ by OS, e.g. D:/ on Windows).
        const QString path = QStringLiteral("/videos/other.mkv");
        s.openPath(path);
        const QString url = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString();
        QVERIFY2(t.sent("load " + url + " 0"), qPrintable(t.commands.join('\n')));
    }

    void streamStatusResetsOnLoad()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t);
        QSignalSpy spy(&s, &PlaybackSession::streamStatusChanged);
        const QUrl src(QStringLiteral("file:///videos/movie.mkv"));
        s.setStreamStatus({StreamPhase::Buffering, 40, 7, 2048, 3.5, QUrl(QStringLiteral("torrent://old"))});
        QCOMPARE(s.streamPhase(), StreamPhase::Inactive);  // about another item: ignored
        s.setStreamStatus({StreamPhase::Buffering, 40, 7, 2048, 3.5, src});
        QCOMPARE(s.streamPhase(), StreamPhase::Buffering);
        QCOMPARE(s.streamPercent(), 40);
        QCOMPARE(s.streamPeers(), 7);
        s.setStreamStatus({StreamPhase::Buffering, 40, 7, 2048, 3.5, src});  // unchanged: no signal
        QCOMPARE(spy.count(), 1);
        startItem(s, t);
        QCOMPARE(s.streamPhase(), StreamPhase::Inactive);
        QCOMPARE(spy.count(), 2);
    }

    void loadSendsCommandAndResetsItem()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        QCOMPARE(s.state(), PlaybackState::Idle);
        s.open(QUrl(QStringLiteral("file:///videos/movie.mkv")), 42);
        QVERIFY(t.sent(QStringLiteral("load file:///videos/movie.mkv 42")));
        QCOMPARE(s.state(), PlaybackState::Loading);
        QCOMPARE(s.title(), QStringLiteral("movie"));
        QCOMPARE(s.position(), 42.0);
        QVERIFY(!s.hasMedia());
    }

    void positionNoticesAreThinnedOut()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t, 600);
        t.movePosition(10.0);
        QSignalSpy spy(&s, &PlaybackSession::positionChanged);
        // A second of 30 fps video: the window hears about it a few times.
        for (int frame = 1; frame <= 30; ++frame)
            t.movePosition(10.0 + frame / 30.0);
        QCOMPARE(s.position(), 11.0);
        QVERIFY2(spy.count() >= 3 && spy.count() <= 4, qPrintable(QString::number(spy.count())));
        // A jump is passed on at once, however small the frames around it.
        spy.clear();
        t.movePosition(300.0);
        QCOMPARE(spy.count(), 1);
        // A pause shows the exact position.
        t.movePosition(300.1);
        QCOMPARE(spy.count(), 1);
        t.setState(PlaybackState::Paused);
        QCOMPARE(spy.count(), 2);
        QCOMPARE(s.position(), 300.1);
    }

    void eventsUpdateProperties()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t, 120);
        QVERIFY(s.hasMedia());
        QCOMPARE(s.duration(), 120.0);
        t.movePosition(33);
        QCOMPARE(s.position(), 33.0);

        QList<Track> tracks;
        tracks.append({Track::Type::Audio, 1, QStringLiteral("Main"), QStringLiteral("eng"), {}, true});
        tracks.append({Track::Type::Audio, 2, {}, QStringLiteral("heb"), {}, false});
        tracks.append({Track::Type::Subtitle, 1, QStringLiteral("Full"), {}, {}, false});
        emit t.tracksChanged(tracks);
        QCOMPARE(s.audioTracks().size(), 2);
        QCOMPARE(s.subtitleTracks().size(), 1);
        QCOMPARE(s.audioTrack(), 1);
        QCOMPARE(s.subtitleTrack(), -1);
        QCOMPARE(s.audioTracks().at(0).toMap().value("label").toString(), QStringLiteral("Main (eng)"));
        // The panels show the language in words, the title when it says
        // more, and where the track comes from.
        QCOMPARE(s.audioTracks().at(0).toMap().value("name").toString(), QStringLiteral("English · Main"));
        QCOMPARE(s.audioTracks().at(1).toMap().value("name").toString(), QStringLiteral("Hebrew"));
        QCOMPARE(s.audioTracks().at(1).toMap().value("detail").toString(), QStringLiteral("Embedded"));
        QCOMPARE(s.subtitleTracks().at(0).toMap().value("name").toString(), QStringLiteral("Full"));
        // A picture subtitle (PGS) shown: only size and White change it.
        QVERIFY(!s.pictureSubtitle());
        tracks.append({Track::Type::Subtitle, 2, QStringLiteral("Blu-ray"), QStringLiteral("eng"), QStringLiteral("hdmv_pgs_subtitle"), true});
        emit t.tracksChanged(tracks);
        QVERIFY(s.pictureSubtitle());
        tracks[3].selected = false;
        tracks[2].selected = true;
        tracks[2].codec = QStringLiteral("subrip");
        emit t.tracksChanged(tracks);
        QVERIFY(!s.pictureSubtitle());
        tracks[2].selected = false;
        emit t.tracksChanged(tracks);

        emit t.bufferingChanged(true, 40);
        QVERIFY(s.buffering());
        QCOMPARE(s.bufferPercent(), 40);

        QSignalSpy ended(&s, &PlaybackSession::ended);
        t.setState(PlaybackState::Ended);
        QCOMPARE(ended.count(), 1);
    }

    void basicCommands()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        s.play();  // no media: nothing sent
        QVERIFY(!t.sent(QStringLiteral("play")));

        startItem(s, t);
        s.togglePause();
        QCOMPARE(t.last(), QStringLiteral("pause"));
        t.setState(PlaybackState::Paused);
        s.togglePause();
        QCOMPARE(t.last(), QStringLiteral("play"));

        t.movePosition(50);
        s.seekRelative(-10);
        QCOMPARE(t.last(), QStringLiteral("seek 40"));
        s.seek(500);  // clamped to the duration
        QCOMPARE(t.last(), QStringLiteral("seek 100"));
        s.seek(-5);
        QCOMPARE(t.last(), QStringLiteral("seek 0"));

        s.setSpeed(10);
        QCOMPARE(s.speed(), 4.0);
        QCOMPARE(t.last(), QStringLiteral("speed 4"));
        s.setVolume(170);
        QCOMPARE(s.volume(), 150.0);
        QCOMPARE(t.last(), QStringLiteral("volume 150"));
        s.setVolume(30);
        QCOMPARE(t.last(), QStringLiteral("volume 30"));
        s.setMuted(true);
        QCOMPARE(t.last(), QStringLiteral("muted true"));

        s.setSubtitleTrack(-1);
        QCOMPARE(t.last(), QStringLiteral("subtitleTrack -1"));
        s.setAudioTrack(2);
        QCOMPARE(t.last(), QStringLiteral("audioTrack 2"));
    }

    // Casting: the item moves to the other target where it was, paused if
    // it was, and this computer's volume comes back with it.
    void playbackMovesBetweenTargets()
    {
        FakeTarget here;
        FakeTarget tv(Capabilities{});
        tv.ownVolume = true;
        PlaybackSession s(&here);
        QSignalSpy moved(&s, &PlaybackSession::targetChanged);
        s.setVolume(120);
        startItem(s, here);
        here.movePosition(37);
        here.setState(PlaybackState::Paused);

        s.setTarget(&tv);
        QCOMPARE(moved.size(), 1);
        QVERIFY(here.sent(QStringLiteral("stop")));
        QVERIFY(tv.sent(QStringLiteral("load file:///videos/movie.mkv 37")));
        QVERIFY(!tv.sent(QStringLiteral("volume")));  // the TV keeps its own
        QVERIFY(s.capabilityNames().isEmpty());
        QCOMPARE(s.state(), PlaybackState::Loading);
        // It was paused here: it pauses there once it plays.
        tv.startPlaying(100);
        QVERIFY(tv.sent(QStringLiteral("pause")));
        tv.reportVolume(40, false);
        QCOMPARE(s.volume(), 40.0);

        here.commands.clear();
        s.setTarget(&here);
        QCOMPARE(moved.size(), 2);
        QVERIFY(tv.sent(QStringLiteral("stop")));
        QVERIFY(here.sent(QStringLiteral("volume 120")));
        QCOMPARE(s.volume(), 120.0);
        QVERIFY(here.sent(QStringLiteral("load file:///videos/movie.mkv")));
        QVERIFY(s.capabilityNames().contains(QStringLiteral("Chapters")));

        // Nothing playing: only the target changes.
        PlaybackSession idle(&here);
        tv.commands.clear();
        idle.setTarget(&tv);
        QVERIFY(!tv.sent(QStringLiteral("load")));
        QCOMPARE(idle.state(), PlaybackState::Idle);
    }

    void optionalFeaturesWhenSupported()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t);
        QVERIFY(s.supports(QStringLiteral("FrameStep")));
        QVERIFY(!s.supports(QStringLiteral("NoSuchThing")));

        s.setSubtitleDelay(0.5);
        QCOMPARE(t.last(), QStringLiteral("subtitleDelay 0.5"));
        s.setAudioDelay(-0.2);
        QCOMPARE(t.last(), QStringLiteral("audioDelay -0.2"));
        s.setSubtitleScale(1.5);
        QCOMPARE(t.last(), QStringLiteral("subtitleScale 1.5"));
        SubtitleStyle style;
        style.font = QStringLiteral("Arial");
        style.color = QStringLiteral("#FFE14D");
        style.outline = 50;    // clamped
        style.background = 70;
        s.setSubtitleStyle(style);
        QCOMPARE(t.last(), QStringLiteral("subtitleStyle Arial #FFE14D 10 70 false"));
        QCOMPARE(s.subtitleStyle().outline, 10.0);
        style.color = QStringLiteral("not a color");
        s.setSubtitleStyle(style);  // falls back to white
        QCOMPARE(s.subtitleStyle().color, QStringLiteral("#FFFFFF"));
        s.frameStep(false);
        QCOMPARE(t.last(), QStringLiteral("frameStep false"));
        s.cycleAspectRatio();
        QCOMPARE(s.aspectRatio(), QStringLiteral("16:9"));
        QCOMPARE(t.last(), QStringLiteral("aspect 16:9"));
        s.cycleCrop();
        QCOMPARE(t.last(), QStringLiteral("crop 16:9"));
        s.setAspectRatio(QStringLiteral("21:9"));
        QCOMPARE(t.last(), QStringLiteral("aspect 21:9"));
        s.setAspectRatio(QStringLiteral("7:3"));   // not one of the choices
        QCOMPARE(s.aspectRatio(), QStringLiteral("21:9"));
        s.setCrop(QStringLiteral("1.85:1"));
        QCOMPARE(t.last(), QStringLiteral("crop 1.85:1"));
        QVERIFY(s.aspectRatios().contains(QStringLiteral("2.39:1")) && s.crops().first().isEmpty());
        s.addExternalAudio(QUrl(QStringLiteral("https://example.com/dub.mka")));   // only files on this computer
        QVERIFY(!t.last().startsWith(QStringLiteral("addAudio")));
        s.addExternalAudio(QUrl::fromLocalFile(QStringLiteral("/videos/dub.mka")));
        QCOMPARE(t.last(), QStringLiteral("addAudio file:///videos/dub.mka"));
        s.setEqualizer(QStringLiteral("contrast"), 20);
        QCOMPARE(t.last(), QStringLiteral("equalizer 0 20 0 0 0"));
        s.setEqualizer(QStringLiteral("contrast"), 500);
        QCOMPARE(s.contrast(), 100);
        s.resetEqualizer();
        QCOMPARE(t.last(), QStringLiteral("equalizer 0 0 0 0 0"));
        s.screenshot();
        QVERIFY(t.last().startsWith(QStringLiteral("screenshot ")));
        QVERIFY(t.last().endsWith(QStringLiteral("movie 00-00-00.png")));
        s.setHardwareDecoding(false);
        QCOMPARE(t.last(), QStringLiteral("hwdec false"));
    }

    void unsupportedFeaturesAreNotSent()
    {
        FakeTarget t(Capabilities{});  // e.g. a Cast device
        PlaybackSession s(&t);
        startItem(s, t);
        const int before = t.commands.size();
        s.setSubtitleDelay(1);
        s.setAudioDelay(1);
        s.setSubtitleScale(2);
        s.frameStep(true);
        s.screenshot();
        s.toggleAbLoop();
        s.cycleAspectRatio();
        s.cycleCrop();
        s.setEqualizer(QStringLiteral("hue"), 10);
        s.setHardwareDecoding(false);
        s.setUpscaler(QStringLiteral("fsr"));
        s.setUpscaleHeight(2160);  // stored, but no upscaler is on to hear it
        s.nextChapter();
        QCOMPARE(t.commands.size(), before);
        QCOMPARE(s.upscaler(), QStringLiteral("off"));
        QCOMPARE(s.upscalers(), QStringList{QStringLiteral("off")});
        QCOMPARE(s.subtitleDelay(), 0.0);
        QCOMPARE(s.aspectRatio(), QString());
        QVERIFY(!s.supports(QStringLiteral("FrameStep")));
    }

    void upscalerChoice()
    {
        FakeTarget t;  // FSR and NVIDIA VSR, no Intel VSR
        PlaybackSession s(&t);
        QCOMPARE(s.upscalers(), (QStringList{QStringLiteral("off"), QStringLiteral("fsr"), QStringLiteral("nvidia")}));
        QCOMPARE(s.upscaler(), QStringLiteral("off"));
        QCOMPARE(s.upscaleHeight(), 0);

        QSignalSpy changed(&s, &PlaybackSession::upscalerChanged);
        s.setUpscaler(QStringLiteral("fsr"));
        QCOMPARE(t.last(), QStringLiteral("upscaler 1 0"));
        QCOMPARE(s.upscaler(), QStringLiteral("fsr"));
        s.setUpscaleHeight(1440);
        QCOMPARE(t.last(), QStringLiteral("upscaler 1 1440"));
        s.setUpscaler(QStringLiteral("nvidia"));
        QCOMPARE(t.last(), QStringLiteral("upscaler 2 1440"));
        QCOMPARE(changed.count(), 3);

        // Not on this target, unknown, or out of range: nothing changes.
        const int before = t.commands.size();
        s.setUpscaler(QStringLiteral("intel"));
        s.setUpscaler(QStringLiteral("magic"));
        s.setUpscaleHeight(100);
        s.setUpscaleHeight(1440);  // same as now
        QCOMPARE(t.commands.size(), before);
        QCOMPARE(s.upscaler(), QStringLiteral("nvidia"));
        QCOMPARE(s.upscaleHeight(), 1440);

        s.setUpscaler(QStringLiteral("off"));
        QCOMPARE(t.last(), QStringLiteral("upscaler 0 1440"));
        // While off, a new height is kept for later but not sent.
        s.setUpscaleHeight(0);
        QCOMPARE(t.last(), QStringLiteral("upscaler 0 1440"));
        s.setUpscaler(QStringLiteral("fsr"));
        QCOMPARE(t.last(), QStringLiteral("upscaler 1 0"));
    }

    // Intel VSR's compatibility mode: on until turned off, sent to the target
    // once per change, and kept whether or not an upscaler is on.
    void intelVsrCompatibilityMode()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        QVERIFY(s.intelVsrCopyback());
        QSignalSpy changed(&s, &PlaybackSession::intelVsrCopybackChanged);
        const int before = t.commands.size();
        s.setIntelVsrCopyback(true);  // the default: nothing to send
        QCOMPARE(t.commands.size(), before);
        s.setIntelVsrCopyback(false);
        QVERIFY(!s.intelVsrCopyback());
        QCOMPARE(t.last(), QStringLiteral("intelCopyback false"));
        s.setIntelVsrCopyback(false);
        QCOMPARE(t.commands.size(), before + 1);
        s.setIntelVsrCopyback(true);
        QCOMPARE(t.last(), QStringLiteral("intelCopyback true"));
        QCOMPARE(changed.count(), 2);
    }

    // The target's line about its upscaler reaches the UI as it is.
    void upscalerStatusFromTheTarget()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        QSignalSpy changed(&s, &PlaybackSession::upscalerStatusChanged);
        emit t.upscalerStatusChanged(QStringLiteral("NVIDIA VSR on · 720p → 1440p"), false);
        QCOMPARE(s.upscalerStatus(), QStringLiteral("NVIDIA VSR on · 720p → 1440p"));
        QVERIFY(!s.upscalerProblem());
        emit t.upscalerStatusChanged(QStringLiteral("NVIDIA VSR on · 720p → 1440p"), false);  // same: no signal
        QCOMPARE(changed.count(), 1);
        emit t.upscalerStatusChanged(QStringLiteral("NVIDIA VSR off · this graphics card or driver could not run it"), true);
        QVERIFY(s.upscalerProblem());
        QCOMPARE(changed.count(), 2);
    }

    void abLoopCycle()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t);
        t.movePosition(10);
        s.toggleAbLoop();
        QCOMPARE(s.abLoopA(), 10.0);
        QCOMPARE(s.abLoopB(), -1.0);
        t.movePosition(20);
        s.toggleAbLoop();
        QCOMPARE(t.last(), QStringLiteral("abLoop 10 20"));
        s.toggleAbLoop();
        QCOMPARE(t.last(), QStringLiteral("abLoop -1 -1"));
        QCOMPARE(s.abLoopA(), -1.0);
    }

    void chapters()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t);
        emit t.chaptersChanged({{0, QStringLiteral("One")}, {30, QStringLiteral("Two")}, {60, QStringLiteral("Three")}});
        QCOMPARE(s.chapters().size(), 3);

        t.movePosition(40);
        QCOMPARE(s.currentChapter(), 1);
        s.nextChapter();
        QCOMPARE(t.last(), QStringLiteral("chapter 2"));
        s.previousChapter();  // 10 s into chapter 2: back to its start
        QCOMPARE(t.last(), QStringLiteral("chapter 1"));
        t.movePosition(31);
        s.previousChapter();  // within the first 3 s: the chapter before
        QCOMPARE(t.last(), QStringLiteral("chapter 0"));
        t.movePosition(70);
        const int before = t.commands.size();
        s.nextChapter();  // already in the last chapter
        QCOMPARE(t.commands.size(), before);

        // The track list jumps straight to one; out of range does nothing.
        s.goToChapter(1);
        QCOMPARE(t.last(), QStringLiteral("chapter 1"));
        s.goToChapter(3);
        s.goToChapter(-1);
        QCOMPARE(t.last(), QStringLiteral("chapter 1"));
    }

    // mpv's own keys change settings behind the PlaybackSession's back: it follows
    // them, and does not send them back.
    void followsSettingsTheTargetChanged()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t);
        t.commands.clear();
        QSignalSpy speed(&s, &PlaybackSession::speedChanged);
        t.changeSetting(QStringLiteral("speed"), 1.1);
        QCOMPARE(s.speed(), 1.1);
        QCOMPARE(speed.count(), 1);
        t.changeSetting(QStringLiteral("speed"), 1.1);
        QCOMPARE(speed.count(), 1);
        t.changeSetting(QStringLiteral("subtitleDelay"), 0.1);
        QCOMPARE(s.subtitleDelay(), 0.1);
        t.changeSetting(QStringLiteral("abLoopA"), 4.0);
        QCOMPARE(s.abLoopA(), 4.0);
        t.changeSetting(QStringLiteral("abLoopA"), -9e18);
        QCOMPARE(s.abLoopA(), -1.0);
        t.changeSetting(QStringLiteral("aspectRatio"), 16.0 / 9);
        QCOMPARE(s.aspectRatio(), QStringLiteral("16:9"));
        t.changeSetting(QStringLiteral("aspectRatio"), 0.0);
        QCOMPARE(s.aspectRatio(), QString());
        t.changeSetting(QStringLiteral("contrast"), 3);
        QCOMPARE(s.contrast(), 3);
        t.changeSetting(QStringLiteral("hardwareDecoding"), false);
        QVERIFY(!s.hardwareDecoding());
        s.setUpscaler(QStringLiteral("fsr"));
        t.commands.clear();
        t.changeSetting(QStringLiteral("upscaler"), QStringLiteral("off"));
        QCOMPARE(s.upscaler(), QStringLiteral("off"));
        t.changeSetting(QStringLiteral("fullScreen"), true);
        QVERIFY(s.fullScreen());
        QVERIFY(t.commands.isEmpty());

        // Set from the window, it reaches the target.
        s.setFullScreen(false);
        QCOMPARE(t.last(), QStringLiteral("fullScreen false"));
    }

    void keysGoToTheTarget()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        QSignalSpy actions(&s, &PlaybackSession::appActionRequested);
        QVERIFY(s.keyEvent(Qt::Key_F, 0, QStringLiteral("f"), true));
        QCOMPARE(t.last(), QStringLiteral("keydown %1 0").arg(int(Qt::Key_F)));
        // mpv's q closes the video; I asks the window for the stats.
        startItem(s, t);
        t.requestAppAction(QStringLiteral("stop"));
        QCOMPARE(t.last(), QStringLiteral("stop"));
        QCOMPARE(actions.count(), 0);
        t.requestAppAction(QStringLiteral("stats"));
        QCOMPARE(actions.count(), 1);

        FakeTarget cast(Capabilities{});  // no keys of its own
        PlaybackSession c(&cast);
        QVERIFY(!c.keyEvent(Qt::Key_F, 0, QStringLiteral("f"), true));
        QVERIFY(cast.commands.filter(QStringLiteral("key")).isEmpty());
    }

    void resumePoints()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        s.setResumeInterval(50);
        QSignalSpy points(&s, &PlaybackSession::resumePoint);
        startItem(s, t, 200);
        t.movePosition(12);
        QTRY_VERIFY_WITH_TIMEOUT(points.count() >= 2, 2000);
        QCOMPARE(points.last().at(1).toDouble(), 12.0);
        QCOMPARE(points.last().at(2).toDouble(), 200.0);

        t.setState(PlaybackState::Paused);  // pausing saves too, then the timer stops
        const int afterPause = points.count();
        QTest::qWait(200);
        QCOMPARE(points.count(), afterPause);

        t.movePosition(15);
        s.stop();
        QCOMPARE(points.count(), afterPause + 1);
        QCOMPARE(points.last().at(1).toDouble(), 15.0);

        // Replacing the item saves the old one first.
        t.setState(PlaybackState::Playing);
        t.movePosition(18);
        points.clear();
        s.open(QUrl(QStringLiteral("file:///videos/next.mkv")));
        QCOMPARE(points.count(), 1);
        QCOMPARE(points.first().first().value<PlayableSource>().url,
                 QUrl(QStringLiteral("file:///videos/movie.mkv")));
        QCOMPARE(points.first().at(1).toDouble(), 18.0);
    }

    void perItemSettingsReset()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        startItem(s, t);
        s.setSubtitleDelay(1);
        s.cycleAspectRatio();
        s.setSpeed(1.5);
        s.open(QUrl(QStringLiteral("file:///videos/next.mkv")));
        QCOMPARE(s.subtitleDelay(), 0.0);
        QCOMPARE(s.aspectRatio(), QString());
        QCOMPARE(s.speed(), 1.5);  // speed carries over
        QCOMPARE(s.title(), QStringLiteral("next"));
    }

    void screenFitCarriesOver()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        // Kept between runs: set with nothing playing, the first video gets it.
        s.setScreenFit(QStringLiteral("crop"));
        QCOMPARE(s.screenFit(), QStringLiteral("crop"));
        startItem(s, t);
        QVERIFY(t.sent(QStringLiteral("screenFit crop")));
        // The A key's turn: Original, Crop, Fit, Original.
        QCOMPARE(s.cycleScreenFit(), QStringLiteral("stretch"));
        QCOMPARE(s.cycleScreenFit(), QString());
        QCOMPARE(s.cycleScreenFit(), QStringLiteral("crop"));
        t.commands.clear();
        s.open(QUrl(QStringLiteral("file:///videos/next.mkv")));
        QCOMPARE(s.screenFit(), QStringLiteral("crop"));
        QVERIFY(t.sent(QStringLiteral("screenFit crop")));
        s.setScreenFit(QStringLiteral("sideways"));   // not one of the three
        QCOMPARE(s.screenFit(), QStringLiteral("crop"));
    }

    void trackPicksAreAnnounced()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        QSignalSpy picked(&s, &PlaybackSession::trackPicked);
        s.setSubtitleTrack(2);
        QCOMPARE(picked.count(), 0);   // nothing playing
        startItem(s, t);
        s.setSubtitleTrack(2);
        s.setAudioTrack(-1);
        QCOMPARE(picked.count(), 2);
        QCOMPARE(picked.at(0), (QList<QVariant>{true, 2}));
        QCOMPARE(picked.at(1), (QList<QVariant>{false, -1}));
    }

    void errorsPassThrough()
    {
        FakeTarget t;
        PlaybackSession s(&t);
        QSignalSpy errors(&s, &PlaybackSession::errorOccurred);
        emit t.errorOccurred(PlaybackError::UnsupportedFile, QStringLiteral("nope"));
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.first().first().value<PlaybackError>(), PlaybackError::UnsupportedFile);
    }
};

QTEST_GUILESS_MAIN(TestSession)
#include "tst_session.moc"
