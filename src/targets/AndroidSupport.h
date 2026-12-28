#pragma once

#include <QByteArray>
#include <QList>
#include <QRect>
#include <QString>

#include <functional>
#include <utility>

// Android-only glue for mpv: FFmpeg's MediaCodec decoder and mpv's AudioTrack
// output call into Java, so they need the app's Java VM and context first.
namespace cj {

// Safe to call more than once; only the first call does anything.
void prepareMpvForAndroid();

// A TV or TV box: Android says so, or it has the TV home screen.
bool isAndroidTv();

// The device has a chip that decodes this codec (FFmpeg's name for it).
bool androidChipDecodes(const QByteArray& codec);

// The drives a file list starts from, as name and path: the device's own
// storage, then USB drives and cards.
QList<std::pair<QString, QString>> androidDrives();
// Whether files other apps put there can be seen; askAndroidStorage() opens
// Android's own page or question for it.
bool androidStorageAllowed();
void askAndroidStorage();

// The app steps behind the home screen (Activity.moveTaskToBack).
void leaveAndroidApp();

// Android's "Open with" list for a web link to a video (an ACTION_VIEW
// intent of type video/*, in a chooser). False if it could not be shown.
bool openAndroidWith(const QString& url, const QString& title);

// Keeps the screen on while a video plays (FLAG_KEEP_SCREEN_ON on the window).
void keepAndroidScreenOn(bool on);

// Activity.setRequestedOrientation: an ActivityInfo.SCREEN_ORIENTATION_* value.
void requestAndroidOrientation(int orientation);

// View.performHapticFeedback on the window: a HapticFeedbackConstants value.
void performAndroidHaptic(int feedback);

// A TV's text box (JackieActivity.editText): an Android EditText over the
// field at `rect` (window pixels) takes Android's focus, so the system
// keyboard opens with its keys under the remote. `edited` hears the text
// as it changes, `done` once the box closes (accepted: its Search or Done
// key). Both run on Qt's main thread.
void editAndroidText(const QString& text, const QString& hint, const QRect& rect, double textPx, bool search,
                     std::function<void(const QString&, int)> edited, std::function<void(const QString&, bool)> done);

} // namespace cj
