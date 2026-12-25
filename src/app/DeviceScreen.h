#pragma once

#include <QObject>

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
    // Opens Android's on-screen keyboard for the focused text field, after
    // Qt.inputMethod.show() (which an Android TV 12 box ignored). Does
    // nothing off Android.
    Q_INVOKABLE void showKeyboard();
};

} // namespace cj
