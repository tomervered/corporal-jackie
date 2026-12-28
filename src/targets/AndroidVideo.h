#pragma once
#include "Common.h"
#include <QRectF>

namespace cj {

class MpvPlayer;

// Android (docs/NATIVE_VIDEO.md). The video has a layer of its own under
// the app window, which is see-through where the video shows. The decoder
// chip writes straight into it, so a frame is never copied and never
// passes the graphics chip. This hands the layer to the player, shapes it to
// the picture, and tells the QML what the decoder cannot draw: the subtitles.
class AndroidVideo : public QObject
{
    Q_OBJECT
    // The file's own picture is on the layer (not the last file's, nor none).
    CJ_VALUE(bool, showing, showingChanged)
    // The part of the app window the video may use: all of it, or the strip
    // at the top of a phone held upright. The QML's to say.
    CJ_PROPERTY(QRectF, area, setArea, pictureChanged)
    // Where the picture is, in the app window's own units.
    CJ_VALUE(QRectF, picture, pictureChanged)
    // The subtitle for the app to draw; empty while mpv draws them itself.
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY subtitleChanged)
    // A picture subtitle is picked that only mpv could draw, and it does not.
    // The video is shown as it is: crop and colours cannot change it.
    Q_PROPERTY(bool pictureFixed READ pictureFixed NOTIFY pictureChanged)
    Q_PROPERTY(bool pictureSubtitleHidden READ pictureSubtitleHidden NOTIFY pictureChanged)

public:
    // An alpha channel for the app window. Before the first window is made.
    static void prepareGraphics();

    explicit AndroidVideo(MpvPlayer* player);
    ~AndroidVideo() override;

    QString subtitle() const;
    bool pictureFixed() const;
    bool pictureSubtitleHidden() const;

    // Where a picture goes in an area: whole ("original" and anything not
    // named here), filling it ("crop"), or pulled to its shape ("stretch").
    static QRectF place(QRectF area, QSizeF picture, const QString& fit);

signals:
    void showingChanged();
    void pictureChanged();
    void subtitleChanged();

private:
    void follow();

    MpvPlayer* m_player;
    QRect m_layer;        // as last asked of Android, in pixels
    QString m_text;
};

} // namespace cj
