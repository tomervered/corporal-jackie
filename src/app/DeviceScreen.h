#pragma once

#include "Common.h"

namespace cj {

// The screen's way up, for the player on a phone: a video opens sideways,
// and the Rotate button turns it upright. Does nothing off Android.
class DeviceScreen : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // "landscape", "portrait", "auto" (turn with the phone, even with the
    // phone's own rotation lock on) or "" (the system's choice, as before).
    Q_INVOKABLE void requestOrientation(const QString& way);
    // A short buzz through Android's own haptic feedback, which follows the
    // phone's touch-vibration setting: "tick" (a seek tap, a pinch snapping)
    // or "press" (a button). Does nothing off Android.
    Q_INVOKABLE void haptic(const QString& kind);
    // A TV's typing (AndroidSupport editAndroidText): an Android text box
    // over the field at x, y, width, height (the window's logical pixels)
    // opens the system keyboard; textEdited follows what is typed, and
    // textDone comes once (accepted: the keyboard's Search or Done key).
    // Off Android textDone comes at once, unchanged.
    Q_INVOKABLE void editText(const QString& text, const QString& hint, double x, double y, double width,
                              double height, double textPx, bool search);

    // Back on the first page: the app steps behind the home screen, as every
    // Android app does. Does nothing off Android.
    Q_INVOKABLE void leaveApp();

signals:
    void textEdited(const QString& text, int cursor);
    void textDone(const QString& text, bool accepted);
};

} // namespace cj
