#pragma once

// Android-only glue for mpv: FFmpeg's MediaCodec decoder and mpv's AudioTrack
// output call into Java, so they need the app's Java VM and context first.
namespace cj {

// Safe to call more than once; only the first call does anything.
void prepareMpvForAndroid();

// Keeps the screen on while a video plays (FLAG_KEEP_SCREEN_ON on the window).
void keepAndroidScreenOn(bool on);

// Activity.setRequestedOrientation: an ActivityInfo.SCREEN_ORIENTATION_* value.
void requestAndroidOrientation(int orientation);

// View.performHapticFeedback on the window: a HapticFeedbackConstants value.
void performAndroidHaptic(int feedback);

} // namespace cj
