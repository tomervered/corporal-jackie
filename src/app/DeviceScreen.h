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

    // "landscape", "portrait" or "" (follow the phone, as before).
    Q_INVOKABLE void requestOrientation(const QString& way);
};

} // namespace cj
