#pragma once
// Plain types shared by the PlaybackSession, every playback target, and the UI.
// See docs/TARGET_CONTRACT.md.

#include <QFlags>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QUrl>

namespace cj {
Q_NAMESPACE

enum class PlaybackState { Idle, Loading, Playing, Paused, Ended };
Q_ENUM_NS(PlaybackState)

// Rule 6: typed errors, so the UI can explain each case differently.
enum class PlaybackError {
    UnsupportedFile,    // not a format the player understands
    LoadFailed,         // could not be opened: missing, no access, broken stream
    TargetUnavailable,  // the playback device stopped responding
    Internal,           // a bug or an unexpected failure inside the player
    NoPeers,            // a torrent: nobody sharing it was found in time
    StreamFailed,       // a torrent stopped with an error (a full disk, say)
    TorrentsOff,        // a torrent, and the person has not turned torrents on
    TooHeavy,           // over 1080p, no chip here decodes it, and the processor is too weak
};
Q_ENUM_NS(PlaybackError)

// Optional features. A target lists the ones it has; the PlaybackSession never sends
// the others and the UI hides them. "Local only" ones need the video to be
// decoded on this computer, so a Cast target will not offer them.
enum class Capability : unsigned {
    None             = 0,
    SubtitleDelay    = 1u << 0,
    SubtitleStyle    = 1u << 1,
    AudioDelay       = 1u << 2,
    Chapters         = 1u << 3,
    FrameStep        = 1u << 4,   // local only
    Screenshot       = 1u << 5,   // local only
    AbLoop           = 1u << 6,
    AspectRatio      = 1u << 7,
    Crop             = 1u << 8,   // local only
    VideoEqualizer   = 1u << 9,   // local only
    HardwareDecoding = 1u << 10,  // local only
    NativeKeys       = 1u << 11,  // the target has its own key bindings (mpv's)
    // Upscalers, one flag each, so the UI lists only the ones this computer
    // can run. All local only.
    UpscaleFsr       = 1u << 12,  // AMD FSR 1 shader: any GPU
    UpscaleNvidiaVsr = 1u << 13,  // NVIDIA RTX Video Super Resolution
    UpscaleIntelVsr  = 1u << 14,  // Intel Video Super Resolution
    UpscaleMetalFx   = 1u << 15,  // Apple MetalFX spatial upscaling (macOS)
    UpscaleSgsr      = 1u << 16,  // Snapdragon GSR 1 shader: any GPU, lighter than FSR
    UpscaleCas       = 1u << 17,  // AMD CAS shader (sharpen while scaling): any GPU, light
    UpscaleAnime4k   = 1u << 18,  // Anime4K (S) shaders: any GPU, for cartoons
};
Q_ENUM_NS(Capability)
Q_DECLARE_FLAGS(Capabilities, Capability)

// How the picture is made bigger than the video's own size. Off is the
// player's normal scaler and costs nothing extra.
enum class Upscaler { Off, Fsr, NvidiaVsr, IntelVsr, Sgsr, Cas, Anime4k, MetalFx };
Q_ENUM_NS(Upscaler)

// Where a streamed item (a torrent) is, for the buffering display. Local
// files and plain links stay at None.
enum class StreamPhase {
    Inactive,          // not a stream, or nothing loaded
    FindingPeers,      // looking for anyone who has it
    FetchingMetadata,  // peers found, getting the file list
    Buffering,         // downloading the part the player needs next
    Stalled,           // nothing arriving for a while; still retrying
    Ready,             // the player has what it needs
};
Q_ENUM_NS(StreamPhase)

struct StreamStatus {
    StreamPhase phase = StreamPhase::Inactive;
    int percent = 0;          // of the part being waited for, while buffering
    int peers = 0;
    qint64 downloadRate = 0;  // bytes per second
    double bufferedSeconds = 0;  // verified video ahead of the read position
    QUrl source;              // the item this is about; stale reports are ignored
    bool operator==(const StreamStatus&) const = default;
};

// A subtitle file that goes with a source: next to a local video, or from a
// subtitle add-on.
struct SubtitleSource {
    QUrl url;
    QString language;       // as given: "en", "eng", "English"...
    QString label;          // shown in the track menu; may be empty
    bool select = false;    // turned on as it is added
    bool operator==(const SubtitleSource&) const = default;
};

// The one record every source adapter produces (Step 5), so the PlaybackSession never
// cares where an item came from.
struct PlayableSource {
    // Archive: a file inside RAR, ZIP or TAR volumes (on the web or here);
    // Usenet: a post an NZB names. Both play as cjpack:// (src/packed).
    enum class Kind { LocalFile, Http, Torrent, Archive, Usenet };

    QUrl url;               // file://, http(s)://, magnet:, torrent:// or cjpack://
    QString title;          // shown in the UI; the target may report a better one
    Kind kind = Kind::LocalFile;
    QMap<QString, QString> headers;   // HTTP request headers the server needs
    QList<SubtitleSource> subtitles;  // added as tracks, not selected
    // Hints for a Cast target later; filled from add-on hints when known.
    QString container;
    QString videoCodec;
    QString audioCodec;
    QString adapter;        // which source adapter made it, e.g. "stremio:org.example"
    QString origin;         // the text it was opened from (a magnet link, say) when a
                            // resolver turned it into another URL; empty otherwise

    bool unrecorded = false;  // a trailer: watch history and resuming leave it out

    // A source for a plain link or path: the kind follows from the URL.
    static PlayableSource fromUrl(const QUrl& url, const QString& title)
    {
        PlayableSource s;
        s.url = url;
        s.title = title;
        const QString scheme = url.scheme().toLower();
        s.kind = url.isLocalFile() ? Kind::LocalFile
               : (scheme == QLatin1String("magnet") || scheme == QLatin1String("torrent")) ? Kind::Torrent
               : Kind::Http;
        return s;
    }
    bool operator==(const PlayableSource&) const = default;
};

// How subtitles look. Size is separate (PlaybackSession::subtitleScale), since keys
// change it while watching.
struct SubtitleStyle {
    Q_GADGET
    Q_PROPERTY(QString font MEMBER font)
    Q_PROPERTY(QString color MEMBER color)
    Q_PROPERTY(double outline MEMBER outline)
    Q_PROPERTY(int background MEMBER background)
    Q_PROPERTY(bool restyleAll MEMBER restyleAll)
public:
    QString font;                    // a font family; empty = the player's default
    QString color = QStringLiteral("#FFFFFF");
    double outline = 3;              // thickness of the dark outline, 0 = none
    int background = 0;              // opacity of a dark box behind the text, 0-100
    bool restyleAll = false;         // also restyle subtitles that bring their own look (ASS)
    bool operator==(const SubtitleStyle&) const = default;
};

struct Track {
    enum class Type { Video, Audio, Subtitle };
    Type type = Type::Video;
    int id = 0;             // unique within its type
    QString title;
    QString language;
    QString codec;
    bool selected = false;
    bool external = false;  // loaded from a separate file
    bool isDefault = false;
    int channels = 0;       // audio: how many (6 = 5.1); 0 when not known
    bool isPicture() const  // a subtitle drawn as pictures (PGS, DVD, DVB), not text; mpv's names
    {
        static const QStringList pictures = {
            QStringLiteral("hdmv_pgs_subtitle"), QStringLiteral("pgssub"), QStringLiteral("dvd_subtitle"),
            QStringLiteral("dvdsub"), QStringLiteral("dvb_subtitle"), QStringLiteral("dvbsub"),
            QStringLiteral("xsub"), QStringLiteral("vobsub")};
        return type == Type::Subtitle && pictures.contains(codec.toLower());
    }
};

struct Chapter {
    double start = 0;       // seconds
    QString title;
};

// Each value -100…100, 0 = unchanged.
struct VideoEqualizer {
    int brightness = 0;
    int contrast = 0;
    int saturation = 0;
    int gamma = 0;
    int hue = 0;
    bool operator==(const VideoEqualizer&) const = default;
};

} // namespace cj

Q_DECLARE_OPERATORS_FOR_FLAGS(cj::Capabilities)
Q_DECLARE_METATYPE(cj::PlayableSource)
Q_DECLARE_METATYPE(cj::SubtitleSource)
Q_DECLARE_METATYPE(cj::SubtitleStyle)
Q_DECLARE_METATYPE(cj::Track)
Q_DECLARE_METATYPE(cj::Chapter)
Q_DECLARE_METATYPE(cj::StreamStatus)
