# Building ChatterGram from source

> ⚠️ **ChatterGram is experimental software.** It is still being developed
> and tested, may have bugs, and may change without notice. It is provided
> as is, without warranty of any kind; use it at your own risk.

This page is for building ChatterGram yourself. To install a released
version instead, see [INSTALL.md](INSTALL.md). What the app does and how to
use it are in the [README](README.md).

- [Get the source first](#get-the-source-first)
- [Linux](#linux)
- [macOS](#macos)
- [Desktop build options](#desktop-build-options)
- [Android](#android)
- [iOS (in progress)](#ios-in-progress)
- [Windows (future)](#windows-future)

The desktop app (Linux and macOS) requires CMake 3.20+, a C++17 compiler
and Qt 6.4+ (Widgets), so the Qt packaged with Debian 12 and Ubuntu 24.04
works. miniaudio is downloaded at configure time (pinned by hash).

## Get the source first

Every build below runs inside a copy of this repository. Install git,
download the source and change into its folder:

    sudo apt install git              # Debian, Ubuntu, Mint
    xcode-select --install            # macOS (includes git)

    git clone https://github.com/w8msc/chattergram.git
    cd chattergram

The version number comes from the repository's release tags, so build from
a `git clone`, not from a "Download ZIP" copy (that has no tags and builds
as version 0.0.0-dev). To build a released version instead of the latest
code, check out its tag, e.g. `git checkout v0.1.41`. To update a copy
later: `git pull`, then build again.

Each block below is complete for its system and can be pasted as a whole,
from the `chattergram` folder made by `git clone`.

## Linux

Debian 12, Ubuntu 24.04 and derivatives such as Linux Mint 22.

    sudo apt install git cmake g++ qt6-base-dev qt6-positioning-dev
    cmake -S . -B build
    cmake --build build -j
    ctest --test-dir build
    build/app/chattergram

On a machine without a display (SSH, CI), run the tests with
`QT_QPA_PLATFORM=offscreen ctest --test-dir build`.

`qt6-positioning-dev` is optional: it lets the `<GPS>` macro use the
computer's location (GeoClue; install `libqt6positioning6-plugins` and
`geoclue-2.0` to run it). Without it, CMake says "GPS: serial receivers only"
and `<GPS>` reads a GPS receiver on a serial port.

To add ChatterGram to the desktop menu without root, install into your
home folder instead (`~/.local/bin` must be on your `PATH`):

    cmake -S . -B build -DCMAKE_INSTALL_PREFIX=$HOME/.local
    cmake --build build -j
    cmake --install build

or system wide with the default prefix and `sudo cmake --install build`.

To build Debian packages (`.deb`, app and CLI) for Debian 12, Debian 13 and
Ubuntu 24.04 / Linux Mint 22, run `tools/build-deb.sh` (needs Docker; each is
built inside its own distribution, in `build-deb/`). For an AppImage (one
file, Qt included, runs on Debian 12 and anything newer), run
`tools/build-appimage.sh --docker` (in `build-linux/`). For a Flatpak bundle
(Qt from Flathub's KDE runtime), run `tools/build-flatpak.sh` (in
`build-flatpak/`; the recipe is `flatpak/org.chattergram.ChatterGram.yml`). Releases are made the
same way by the GitHub workflow `.github/workflows/release.yml` (Actions →
Release → Run workflow).

## macOS

Needs the Xcode Command Line Tools (`xcode-select --install`) and
[Homebrew](https://brew.sh).

    brew install cmake qt
    cmake -S . -B build -DCMAKE_PREFIX_PATH=$(brew --prefix qt)
    cmake --build build -j
    ctest --test-dir build
    open build/app/ChatterGram.app

To package the app for other Macs (Qt included, as a .dmg in
`build-macos/`), run `tools/build-macos.sh`, or `tools/build-macos.sh install`
to also copy it to `/Applications`. The script prints the oldest macOS the
package runs on. Homebrew's libraries need about the macOS they were installed
on; for older or Intel Macs point `QT_DIR` at Qt from qt.io (with
`ARCHS="arm64;x86_64"` for both processors). Without a Developer ID the app is
signed ad hoc, so other Macs block the first start: open it once, then choose
System Settings → Privacy & Security → Open Anyway.

## Desktop build options

The version changes only with a release: the release workflow is given the
new version and tags the commit (`v0.1.40`), and `tools/version.sh` reads
it from the latest tag, so it is never edited by hand. Builds after a
release, or with uncommitted changes, show `-dev`, e.g. `0.1.40-dev`.

Pass `-DCHATTERGRAM_BUILD_APP=OFF` to build only the core and CLI (no Qt).

For screenshots, start the app with `--demo` (on macOS,
`build/app/ChatterGram.app/Contents/MacOS/ChatterGram --demo`). It opens
with a sample station and conversation from `core/demo.cc`, using mock call
signs (N0CALL, W1TEST, K9DEMO) that can't belong to anyone. Its settings
and logs go to a temporary folder, so your own are neither used nor
changed. Signals still show on the waterfall, but decoded messages aren't
added, so the conversation stays as it is. The pictures in
`docs/screenshots/` were made this way.

On x86-64 the core is built with `-march=x86-64-v2` (SSE4.1) by default;
pass `-DCHATTERGRAM_X86_ARCH=x86-64-v3` for AVX2 or `native` for local builds.
arm64 (Apple Silicon, Raspberry Pi) uses NEON automatically.

## Android

The Android app is written in Flutter (Dart) in `mobile/`; it calls the same
C++ modem and audio code through `dart:ffi` (`mobile/native/`), so no Java or
Kotlin is written by hand. It builds on Linux or macOS and needs the Flutter
SDK, the Android SDK with an NDK (Gradle fetches the version it needs) and
JDK 17.

Setup on Linux:

    sudo apt install openjdk-17-jdk-headless
    # Flutter: https://docs.flutter.dev/get-started/install/linux
    # Android command-line tools unpacked to ~/Android/Sdk/cmdline-tools/latest, then
    ~/Android/Sdk/cmdline-tools/latest/bin/sdkmanager "platform-tools" \
        "platforms;android-37" "build-tools;36.0.0"
    flutter config --android-sdk ~/Android/Sdk

Setup on macOS: install Flutter
(https://docs.flutter.dev/get-started/install/macos) and the Android SDK in
Android Studio's default folder, `~/Library/Android/sdk`, with the same
packages as above. `tools/build-android.sh` looks for the SDK there (on
Linux in `~/Android/Sdk`); set `ANDROID_HOME` for any other folder.

Then, on either system:

    tools/build-android.sh            # build-android/ChatterGram-<version>.apk
    tools/build-android.sh install    # and install on a USB-connected phone

Dart tests; the modem tests need the native library built for the desktop
first and are skipped without it:

    cmake -S mobile/native -B build-ffi
    cmake --build build-ffi -j
    (cd mobile && flutter test)

The version comes from git like the desktop app's (`tools/version.sh`); the
Android versionCode grows with every commit. Local builds are signed with the Android debug key; release builds get the release key from the environment (`ANDROID_KEYSTORE_FILE` and the passwords, see `tools/create-android-key.sh`). The APK is 64-bit
ARM only. On Android the microphone is opened unprocessed (no noise
suppression or AGC, which damage the signal). For ham, the bar under the
waterfall has the band and frequency (the desktop's band plan presets, or
any frequency) and a Log QSO button: the form takes the other station, UTC
date and times (filled in as messages are exchanged), frequency, their grid
and a comment, and appends the QSO to `chattergram.adif` with the desktop's ADIF
writer; ⋮ → Share ADIF log sends it to another app. Not in the Android app
yet: PTT (use the radio's VOX).
For screenshots, build with `--dart-define=CHATTERGRAM_DEMO=true` to start
with the same sample station and conversation as the desktop's `--demo`
(see [Desktop build options](#desktop-build-options)).

The Qt desktop app can also be built for Android with Qt for Android
(`app/android` holds its manifest and icons), but the Flutter app is the one
to use on phones.

## iOS (in progress)

The same Flutter app builds for iPhone on a Mac with Xcode, Flutter and
CMake (`mobile/ios/`). It is not finished or tested on a real iPhone yet.
The Xcode project's build phase runs `tools/build-ios-native.sh`, which
builds the C++ modem and audio with CMake for the iOS SDK (in `build-ios/`)
and links them into the app as a static library; Dart finds the functions
with `DynamicLibrary.process()`. The app sets its audio session to play and
record in measurement mode, so iOS leaves out the voice processing that
would damage the signal.

    xcodebuild -downloadPlatform iOS      # once: the simulator (several GB)
    tools/build-ios.sh                    # simulator app
    tools/build-ios.sh simulator run      # run in the booted simulator
    tools/build-ios.sh device             # unsigned iPhone build
    tools/build-ios.sh setup CALL         # your signing settings (once)
    tools/build-ios.sh install            # signed build onto a USB iPhone

To install on your own iPhone with your own Apple ID (a free one works),
follow [INSTALL.md, "iPhone (build it yourself)"](INSTALL.md#iphone-build-it-yourself). Signing settings are
personal and live in `mobile/ios/Flutter/Local.xcconfig` (not committed;
`mobile/ios/Flutter/ChatterGram.xcconfig` holds the shared defaults).

iOS apps can't quit themselves, so there is no Quit in the menu, and
declining the operator notice leaves only a note on how to close the app.

## Windows (future)

Not available yet. A Windows version is planned for the future; there are
no build instructions for it yet.
