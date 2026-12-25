# Android and Android TV

One APK for phones, tablets and Android TV, Android 9 or newer (Qt 6.11's
floor). It is the desktop
app built for Android with Qt 6.11.3: same C++ and the same QML pages, with
no touch or remote-control changes yet.

Build it on Linux x86_64 with `packaging/android/build-apk.sh <work-dir>`. The
script's header lists what it downloads and how each library is built.

It builds arm64-v8a by default. `CJ_ANDROID_ABI=armeabi-v7a` builds the
32-bit APK for TV boxes whose Android runs only 32-bit apps although the chip
is 64-bit, such as the Xiaomi Mi Box S (model MIBOX4): the 64-bit APK does
not install there. `adb shell getprop ro.product.cpu.abilist` shows what a
device takes.

What is Android-specific:

- `AndroidManifest.xml`: the app's package name, network permissions, the TV
  home screen entry (leanback) with `res/drawable-xhdpi/banner.png`, touch not
  required, and backups off so history and logs never go to a cloud backup.
- `src/targets/AndroidSupport.cpp`: hands FFmpeg the Java VM and app context,
  which MediaCodec decoding and AudioTrack sound need, and keeps the screen
  on while a video plays.
- mpv decodes with `mediacodec-copy`, the only hardware mode open to an
  OpenGL ES scene shared with Qt Quick.
- libmpv and FFmpeg are built LGPL (no GPL build flags).

Not done yet: remote-control and touch navigation, Android file access for
the Local page, a foreground service for downloads, and the license notices
inside the APK.
