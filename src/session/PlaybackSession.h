#pragma once
#include "Assign.h"
#include "PlaybackTarget.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <optional>
#include <type_traits>

namespace cj {

// The single source of truth for playback. The UI binds only to this object;
// it never sees the target behind it (rule 1). The PlaybackSession owns the current
// item and every playback setting, sends commands to the current target, and
// turns the target's events into the properties below.
class PlaybackSession : public QObject
{
    Q_OBJECT
    Q_PROPERTY(cj::PlaybackState state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool hasMedia READ hasMedia NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY stateChanged)
    Q_PROPERTY(QString targetName READ targetName NOTIFY targetChanged)
    // The optional features the target has (Capability names, e.g. "Crop").
    // Changes when playback moves to another device (a Cast device).
    Q_PROPERTY(QStringList capabilities READ capabilityNames NOTIFY targetChanged)
    Q_PROPERTY(QUrl source READ source NOTIFY sourceChanged)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY bufferingChanged)
    Q_PROPERTY(int bufferPercent READ bufferPercent NOTIFY bufferingChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY volumeChanged)
    Q_PROPERTY(double maxVolume READ maxVolume CONSTANT)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(QVariantList audioTracks READ audioTracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList subtitleTracks READ subtitleTracks NOTIFY tracksChanged)
    Q_PROPERTY(int audioTrack READ audioTrack NOTIFY tracksChanged)
    Q_PROPERTY(int subtitleTrack READ subtitleTrack NOTIFY tracksChanged)
    // The subtitle shown is a picture (PGS from a Blu-ray, DVD, DVB): only
    // its size, and White (grey-white), change it.
    Q_PROPERTY(bool pictureSubtitle READ pictureSubtitle NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY chaptersChanged)
    Q_PROPERTY(int currentChapter READ currentChapter NOTIFY positionChanged)
    Q_PROPERTY(double subtitleDelay READ subtitleDelay WRITE setSubtitleDelay NOTIFY subtitleDelayChanged)
    Q_PROPERTY(double subtitleScale READ subtitleScale WRITE setSubtitleScale NOTIFY subtitleScaleChanged)
    Q_PROPERTY(cj::SubtitleStyle subtitleStyle READ subtitleStyle WRITE setSubtitleStyle NOTIFY subtitleStyleChanged)
    Q_PROPERTY(double audioDelay READ audioDelay WRITE setAudioDelay NOTIFY audioDelayChanged)
    Q_PROPERTY(double abLoopA READ abLoopA NOTIFY abLoopChanged)
    Q_PROPERTY(double abLoopB READ abLoopB NOTIFY abLoopChanged)
    Q_PROPERTY(QString aspectRatio READ aspectRatio NOTIFY aspectRatioChanged)
    Q_PROPERTY(QString crop READ crop NOTIFY cropChanged)
    Q_PROPERTY(QStringList aspectRatios READ aspectRatios CONSTANT)   // "" = automatic
    Q_PROPERTY(QStringList crops READ crops CONSTANT)                 // "" = none
    Q_PROPERTY(QString screenFit READ screenFit NOTIFY screenFitChanged)
    Q_PROPERTY(int brightness READ brightness NOTIFY equalizerChanged)
    Q_PROPERTY(int contrast READ contrast NOTIFY equalizerChanged)
    Q_PROPERTY(int saturation READ saturation NOTIFY equalizerChanged)
    Q_PROPERTY(int gamma READ gamma NOTIFY equalizerChanged)
    Q_PROPERTY(int hue READ hue NOTIFY equalizerChanged)
    Q_PROPERTY(bool hardwareDecoding READ hardwareDecoding WRITE setHardwareDecoding NOTIFY hardwareDecodingChanged)
    // "off", "sgsr", "cas", "fsr", "anime4k", "nvidia", "intel" or "metalfx"; upscalers lists the ones this target can run.
    Q_PROPERTY(QString upscaler READ upscaler WRITE setUpscaler NOTIFY upscalerChanged)
    Q_PROPERTY(QStringList upscalers READ upscalers CONSTANT)
    // The height to upscale to, in pixels; 0 = the size the video is shown at.
    Q_PROPERTY(int upscaleHeight READ upscaleHeight WRITE setUpscaleHeight NOTIFY upscalerChanged)
    Q_PROPERTY(bool intelVsrCopyback READ intelVsrCopyback WRITE setIntelVsrCopyback NOTIFY intelVsrCopybackChanged)
    // What the upscaler is doing, as the target says ("NVIDIA VSR on · 720p → 1440p");
    // empty when none runs. upscalerProblem: it could not run, and the line says so.
    Q_PROPERTY(QString upscalerStatus READ upscalerStatus NOTIFY upscalerStatusChanged)
    Q_PROPERTY(bool upscalerProblem READ upscalerProblem NOTIFY upscalerStatusChanged)
    Q_PROPERTY(bool fullScreen READ fullScreen WRITE setFullScreen NOTIFY fullScreenChanged)
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY statsChanged)   // filled while watchStats is on
    Q_PROPERTY(cj::StreamPhase streamPhase READ streamPhase NOTIFY streamStatusChanged)
    Q_PROPERTY(int streamPercent READ streamPercent NOTIFY streamStatusChanged)
    Q_PROPERTY(int streamPeers READ streamPeers NOTIFY streamStatusChanged)
    Q_PROPERTY(double streamRate READ streamRate NOTIFY streamStatusChanged)
    Q_PROPERTY(double streamBufferedSeconds READ streamBufferedSeconds NOTIFY streamStatusChanged)

public:
    // The PlaybackSession does not own the target; it must outlive the PlaybackSession.
    explicit PlaybackSession(PlaybackTarget* target, QObject* parent = nullptr);

    PlaybackTarget* target() const { return m_target; }
    // Moves playback to another target (a Cast device, or back to this
    // computer): the item goes on there from where it was, paused if it was
    // paused. The old target is stopped. Neither is owned.
    void setTarget(PlaybackTarget* target);
    QStringList capabilityNames() const;

    PlaybackState state() const { return m_state; }
    bool hasMedia() const;
    bool loading() const { return m_state == PlaybackState::Loading; }
    bool paused() const { return m_state == PlaybackState::Paused; }
    QString targetName() const { return m_target->name(); }
    QUrl source() const { return m_source.url; }
    const PlayableSource& playableSource() const { return m_source; }
    QString title() const { return m_title; }
    double position() const { return m_position; }
    double duration() const { return m_duration; }
    bool buffering() const { return m_buffering; }
    int bufferPercent() const { return m_bufferPercent; }
    double volume() const { return m_volume; }
    double maxVolume() const { return PlaybackTarget::kMaxVolume; }
    bool muted() const { return m_muted; }
    double speed() const { return m_speed; }
    QVariantList audioTracks() const { return tracksOf(Track::Type::Audio); }
    QVariantList subtitleTracks() const { return tracksOf(Track::Type::Subtitle); }
    int audioTrack() const { return selectedOf(Track::Type::Audio); }
    int subtitleTrack() const { return selectedOf(Track::Type::Subtitle); }
    bool pictureSubtitle() const;
    QList<Track> tracks() const { return m_tracks; }
    QVariantList chapters() const;
    int currentChapter() const;
    double subtitleDelay() const { return m_subtitleDelay; }
    double subtitleScale() const { return m_subtitleScale; }
    SubtitleStyle subtitleStyle() const { return m_subtitleStyle; }
    double audioDelay() const { return m_audioDelay; }
    double abLoopA() const { return m_abA; }
    double abLoopB() const { return m_abB; }
    QString aspectRatio() const { return m_aspect; }
    QString crop() const { return m_crop; }
    QString screenFit() const { return m_screenFit; }
    QStringList aspectRatios() const;
    QStringList crops() const;
    int brightness() const { return m_eq.brightness; }
    int contrast() const { return m_eq.contrast; }
    int saturation() const { return m_eq.saturation; }
    int gamma() const { return m_eq.gamma; }
    int hue() const { return m_eq.hue; }
    bool hardwareDecoding() const { return m_hardwareDecoding; }
    bool fullScreen() const { return m_fullScreen; }
    QString upscaler() const { return upscalerName(m_upscaler); }
    QStringList upscalers() const;
    int upscaleHeight() const { return m_upscaleHeight; }
    bool intelVsrCopyback() const { return m_intelVsrCopyback; }
    QString upscalerStatus() const { return m_upscalerStatus; }
    bool upscalerProblem() const { return m_upscalerProblem; }
    static QString upscalerName(Upscaler u);
    StreamPhase streamPhase() const { return m_stream.phase; }
    int streamPercent() const { return m_stream.percent; }
    int streamPeers() const { return m_stream.peers; }
    double streamRate() const { return double(m_stream.downloadRate); }
    double streamBufferedSeconds() const { return m_stream.bufferedSeconds; }

    // Turns what the user typed, pasted or dropped (a magnet link, say) into
    // something playable, or returns nothing if it is not theirs. Tried in
    // order before the input is treated as a plain path or URL. Source
    // adapters register here.
    using SourceResolver = std::function<std::optional<PlayableSource>(const QString& input)>;
    void addSourceResolver(SourceResolver resolver) { m_resolvers.push_back(std::move(resolver)); }

    // Asked before an item loads: an error refuses it (a torrent while
    // torrents are off). The item playing now, if any, stays.
    using SourceCheck = std::function<std::optional<std::pair<PlaybackError, QString>>(const PlayableSource&)>;
    void setSourceCheck(SourceCheck check) { m_sourceCheck = std::move(check); }
    // Where to start an item loaded without a start time: the watch history
    // answers with the saved position, or 0.
    using ResumeLookup = std::function<double(const PlayableSource& source)>;
    void setResumeLookup(ResumeLookup lookup) { m_resumeLookup = std::move(lookup); }

    // Set by whoever delivers the current item's bytes (the torrent transport).
    // Cleared to None whenever a new item loads.
    void setStreamStatus(const StreamStatus& status);

    // An error from whoever delivers the current item's bytes, which knows
    // more than the target ("no peers" rather than "could not open"). The
    // target's own error for the same item is then not passed on.
    void reportSourceError(PlaybackError error, const QString& message, const QUrl& source);
    QVariantMap stats() const { return m_stats; }

    // How often a resume point is emitted while playing. Default 5 s.
    void setResumeInterval(int ms) { m_resumeTimer.setInterval(ms); }

    // Where screenshots go: Pictures/Corporal Jackie.
    static QString screenshotFolder();

    // The statistics card is open: `stats` is kept up to date.
    Q_INVOKABLE void watchStats(bool on) { m_target->watchStats(on); }
    // Capability check by name, for QML, e.g. supports("FrameStep").
    Q_INVOKABLE bool supports(const QString& capability) const;

    // --- Commands -----------------------------------------------------------
    Q_INVOKABLE void open(const QUrl& url, double startSeconds = 0);
    Q_INVOKABLE void openPath(const QString& pathOrUrl, double startSeconds = 0);
    void load(const PlayableSource& source, double startSeconds = 0);
    // Plays what a source adapter produced. Unlike load(), a magnet link in
    // it is resolved first (to the torrent transport's own URL).
    bool playSource(const PlayableSource& source, double startSeconds = 0,
                    const std::function<void()>& onAccepted = {});
    // Subtitles that arrived after the item started loading (from subtitle
    // add-ons). Ignored if `forSource` is no longer the current item.
    void addSubtitleTracks(const QList<SubtitleSource>& subtitles, const QUrl& forSource);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void seekRelative(double seconds);
    Q_INVOKABLE void setAudioTrack(int id);
    Q_INVOKABLE void setSubtitleTrack(int id);
    Q_INVOKABLE void addExternalSubtitle(const QUrl& url);
    Q_INVOKABLE void addExternalAudio(const QUrl& url);   // a file on this computer
    void setVolume(double volume);
    void setMuted(bool muted);
    void setSpeed(double factor);
    void setSubtitleDelay(double seconds);
    void setSubtitleScale(double factor);
    void setSubtitleStyle(const SubtitleStyle& style);
    void setAudioDelay(double seconds);
    Q_INVOKABLE void nextChapter();
    Q_INVOKABLE void goToChapter(int index);
    Q_INVOKABLE void previousChapter();
    Q_INVOKABLE void frameStep(bool forward);
    Q_INVOKABLE void screenshot();
    // First call marks A at the current position, second marks B, third clears.
    Q_INVOKABLE void toggleAbLoop();
    Q_INVOKABLE void cycleAspectRatio();
    Q_INVOKABLE void cycleCrop();
    Q_INVOKABLE void setAspectRatio(const QString& ratio);  // one of aspectRatios
    Q_INVOKABLE void setCrop(const QString& ratio);         // one of crops
    Q_INVOKABLE void setScreenFit(const QString& fit);      // "", "crop" or "stretch" (a phone's picture chips and pinch)
    Q_INVOKABLE QString cycleScreenFit();                   // the A key: the next of the three; empty if it can't
    // name: brightness, contrast, saturation, gamma or hue; value -100…100.
    Q_INVOKABLE void setEqualizer(const QString& name, int value);
    Q_INVOKABLE void resetEqualizer();
    void setHardwareDecoding(bool enabled);
    void setFullScreen(bool on);
    // Unknown names and upscalers the target cannot run are ignored.
    void setUpscaler(const QString& name);
    // 0 or 480–4320; anything else is ignored.
    void setUpscaleHeight(int height);
    // Intel VSR compatibility mode (copy-back); on by default. Kept even when
    // this computer has no Intel VSR, so it is still there after a card change.
    void setIntelVsrCopyback(bool on);
    // A key over the video, passed to the target's own bindings (mpv's).
    // modifiers is Qt::KeyboardModifiers. False if the target has none.
    Q_INVOKABLE bool keyEvent(int key, int modifiers, const QString& text, bool pressed);

signals:
    void targetChanged();
    void stateChanged();
    void sourceChanged();
    void titleChanged();
    void positionChanged();
    void durationChanged();
    void bufferingChanged();
    void volumeChanged();
    void speedChanged();
    void tracksChanged();
    // setAudioTrack or setSubtitleTrack was called (id -1: none): a pick by
    // the person, from the panels, or by TrackMemory.
    void trackPicked(bool subtitle, int id);
    void chaptersChanged();
    void subtitleDelayChanged();
    void subtitleScaleChanged();
    void subtitleStyleChanged();
    void audioDelayChanged();
    void abLoopChanged();
    void aspectRatioChanged();
    void cropChanged();
    void screenFitChanged();
    void equalizerChanged();
    void hardwareDecodingChanged();
    void fullScreenChanged();
    void upscalerChanged();
    void intelVsrCopybackChanged();
    void upscalerStatusChanged();
    // The target's key bindings asked the window for something ("stats").
    void appActionRequested(const QString& action);
    void statsChanged();
    void streamStatusChanged();
    void ended();
    void errorOccurred(cj::PlaybackError error, const QString& message);
    void screenshotSaved(const QString& filePath);
    // Where to resume this item later: every 5 s while playing, on pause,
    // on stop, and before another item replaces it. Saved in Step 6.
    void resumePoint(const cj::PlayableSource& source, double position, double duration);

private:
    bool startPlayback(const PlayableSource& source, double startSeconds, const std::function<void()>& onAccepted);
    bool require(Capability c, const char* what) const;
    // Keeps a new value of a setting, and tells the target and the UI.
    template <typename T, typename Command>
    void send(T& field, const T& value, Command command, void (PlaybackSession::*changed)())
    {
        if constexpr (std::is_same_v<T, double>)
            if (qFuzzyCompare(1 + field, 1 + value))
                return;
        if (!assign(field, value))
            return;
        (m_target->*command)(value);
        emit (this->*changed)();
    }
    void setEqualizer(const VideoEqualizer& eq);
    void emitResumePoint();
    void setState(PlaybackState s);
    void notifyPosition();
    void applyItemSettings();
    void applyTargetSetting(const QString& name, const QVariant& value);
    QVariantList tracksOf(Track::Type type) const;
    int selectedOf(Track::Type type) const;
    std::optional<PlayableSource> resolve(const QString& input) const;
    void connectTarget(PlaybackTarget* target);

    QPointer<PlaybackTarget> m_target;
    PlaybackState m_state = PlaybackState::Idle;
    PlayableSource m_source;
    QString m_title;
    double m_position = 0;
    // The position the last positionChanged() told the window about.
    double m_notifiedPosition = -1;
    // Smallest move, in seconds, that is passed on to the window at once.
    static constexpr double kPositionNoticeStep = 0.25;
    double m_duration = 0;
    bool m_buffering = false;
    int m_bufferPercent = 0;
    double m_volume = 100;
    bool m_muted = false;
    double m_speed = 1.0;
    QList<Track> m_tracks;
    QList<Chapter> m_chapters;
    double m_subtitleDelay = 0;
    double m_subtitleScale = 1.0;
    SubtitleStyle m_subtitleStyle;
    double m_audioDelay = 0;
    double m_abA = -1;
    double m_abB = -1;
    QString m_aspect;
    QString m_crop;
    QString m_screenFit;
    VideoEqualizer m_eq;
    bool m_hardwareDecoding = true;
    bool m_fullScreen = false;
    Upscaler m_upscaler = Upscaler::Off;
    int m_upscaleHeight = 0;
    bool m_intelVsrCopyback = true;
    QString m_upscalerStatus;
    bool m_upscalerProblem = false;
    QVariantMap m_stats;
    StreamStatus m_stream;
    bool m_sourceErrorReported = false;
    bool m_pauseAfterMove = false;
    std::pair<double, bool> m_ownVolume{100, false};  // this computer's volume while a TV plays  // setTarget(): paused before, paused again once there
    std::vector<SourceResolver> m_resolvers;
    SourceCheck m_sourceCheck;
    ResumeLookup m_resumeLookup;
    // Where the last seek is going. Until the target gets there, relative
    // seeks (a held arrow key) add to this, not to the old position.
    double m_seekTarget = -1;
    QElapsedTimer m_seekClock;
    QElapsedTimer m_loadClock;    // Loading until the first Playing, for the timing log
    QElapsedTimer m_bufferClock;  // one buffering pause during playback
    QTimer m_resumeTimer;
};

} // namespace cj
