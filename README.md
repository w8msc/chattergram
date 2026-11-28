# ChatterGram (macOS / Linux)

ChatterGram sends and receives short UTF-8 text messages over audio, with a
receive/transmit layout, macros, band presets and ADIF QSO logging for
amateur radio. It uses the COFDM modem of
[Rattlegram](https://github.com/aicodix/rattlegram) by Ahmet Inan (0BSD) and
is compatible with Rattlegram over the air: the DSP core in
`dsp/` is copied verbatim from Rattlegram's `app/src/main/cpp`, and `core/modem.hh` is a
platform-neutral facade over it.

## Build

Requires CMake 3.20+, a C++17 compiler and Qt 6.4+ (Widgets), so the Qt
packaged with Debian 12 and Ubuntu 24.04 works. miniaudio is
downloaded at configure time (pinned by hash).

    # macOS
    brew install cmake qt
    cmake -S . -B build -DCMAKE_PREFIX_PATH=$(brew --prefix qt)
    # Debian/Ubuntu
    sudo apt install cmake g++ qt6-base-dev

    cmake --build build -j
    ctest --test-dir build
    open build/app/ChatterGram.app      # macOS
    build/app/chattergram                # Linux

To add ChatterGram to the Linux desktop menu without root, install into
your home folder (`~/.local/bin` must be on your `PATH`):

    cmake -S . -B build -DCMAKE_INSTALL_PREFIX=$HOME/.local
    cmake --build build -j && cmake --install build

or system wide with the default prefix and `sudo cmake --install build`.

Pass `-DCHATTERGRAM_BUILD_APP=OFF` to build only the core and CLI (no Qt).

On x86-64 the core is built with `-march=x86-64-v2` (SSE4.1) by default;
pass `-DCHATTERGRAM_X86_ARCH=x86-64-v3` for AVX2 or `native` for local builds.
arm64 (Apple Silicon, Raspberry Pi) uses NEON automatically.

### Android

The Android app is written in Flutter (Dart) in `mobile/`; it calls the same
C++ modem and audio code through `dart:ffi` (`mobile/native/`), so no Java or
Kotlin is written by hand. Needs the Flutter SDK, the Android SDK with an
NDK (Gradle fetches the version it needs) and JDK 17:

    sudo apt install openjdk-17-jdk-headless
    # Flutter: https://docs.flutter.dev/get-started/install/linux
    # Android command-line tools unpacked to ~/Android/Sdk/cmdline-tools/latest, then
    ~/Android/Sdk/cmdline-tools/latest/bin/sdkmanager "platform-tools" \
        "platforms;android-37" "build-tools;36.0.0"
    flutter config --android-sdk ~/Android/Sdk

    tools/build-android.sh            # build-android/ChatterGram-<version>.apk
    tools/build-android.sh install    # and install on a USB-connected phone
    (cd mobile && flutter test)       # Dart tests

The version comes from `CMakeLists.txt` like the desktop app's (0.1.2 is
versionCode 102). The APK is signed with the Android debug key and is 64-bit
ARM only. On Android the microphone is opened unprocessed (no noise
suppression or AGC, which damage the signal). Not in the Android app yet:
QSO/ADIF logging, band presets, repeater mode and PTT (use the radio's VOX).
For screenshots, build with `--dart-define=CHATTERGRAM_DEMO=true` to start
with a sample station and conversation.

The Qt desktop app can also be built for Android with Qt for Android
(`app/android` holds its manifest and icons), but the Flutter app is the one
to use on phones.

## App

Receive pane on top (empty at startup, holds this session only; sent text in red; click a call sign to make it the
other station), transmit pane below (empty at startup; Cmd/Ctrl+Return transmits; text over
170 bytes is split into several messages and queued), twelve macro buttons
(F1-F12, right-click to edit) and the waterfall.

The Service dropdown at the top left of the main window (also Settings →
Station & Log → Radio service) selects ham (amateur radio), GMRS or FRS.
Ham shows the band and frequency presets; FRS and GMRS show a Channel
dropdown with the standard US channels instead: 1-22 for FRS, and 1-22
plus repeater channels 15R-22R (receive on 462 MHz, transmit 5 MHz higher)
for GMRS, each with its power limit in the tooltip. Transmitting (Transmit, Ping, `<TX>`/`<PING>` macros and repeater
mode) is locked until what the service requires is set, and the app asks on
first start:

| Service | Required to transmit | QSO logging (ADIF, bands, Log QSO) |
|---|---|---|
| Ham | call sign and grid square (4 or 6 characters, e.g. FN31 or FN31pr) | yes |
| GMRS | call sign | no |
| FRS | nothing; without a call sign messages are sent as `ANONYMOUS` | no |

Each service keeps its own call sign, channel (FRS, GMRS) and macros, so
switching between them never changes another service's settings. The grid
square is ham only: GMRS and FRS don't show or send it (`<MYGRID>` inserts
nothing there). New GMRS and FRS macro sets start with plain-language calls
instead of CQ and grid reports.

The message log is kept for every service. Settings are saved with the
others (on Linux in `~/.config/ChatterGram/ChatterGram.conf`, on macOS in
`~/Library/Preferences/org.chattergram.ChatterGram.plist`). The Android app
has the same radio services. Check your service's rules on data
transmissions before using GMRS or FRS.

Macro tags: `<MYCALL>` `<CALL>` `<MYGRID>` `<MYGRID4>` `<TIME>` `<UTC>` `<DATE>` `<UDATE>` `<RXMSG>`
insert text; `<CLEAR>` empties the transmit pane first, `<TX>` transmits it,
`<PING>` sends a ping. Unknown tags are left as typed.

Settings → Appearance switches between the system's light/dark mode, Light
and Dark. Where the desktop ignores the request (some Linux desktops), or
with Qt older than 6.8, the app falls back to Qt's Fusion style with a
matching palette.

### Bands and frequency presets

The top bar has a Band dropdown and, next to it, five FM and five USB
frequency presets for that band. Which bands and presets are offered
depends on Settings → Station & Log → Band plan: US (ARRL, default) or IARU
Region 1. Presets sit in data, digital or experimental segments of those
plans, clear of calling frequencies, APRS, beacons and FT8; the sources and
segments are listed in `core/band_plans.cc`. The chosen frequency is logged
as FREQ. Local band plans and coordination take precedence.

### ADIF log

The QSO row under the top bar holds the date, start and end time (UTC) of
the current contact. Exchanging a message with the other station fills in
the date and start time and moves the end time forward; Now buttons and
manual edits work too. RST sent/received and their grid square are
optional. Log QSO (Cmd/Ctrl+L) writes one record with QSO_DATE, TIME_ON,
QSO_DATE_OFF, TIME_OFF, RST_SENT, RST_RCVD and GRIDSQUARE, then clears the
call and all QSO fields. Optionally (off by default, since it would duplicate logged QSOs)
every received message can be logged as well. Records go to an ADIF 3.1.8
ADI file, by default
`~/Documents/ChatterGram/chattergram.adif` (Settings → Station & Log; File →
Show ADIF Log File). Records use `MODE` `OFDM` without `SUBMODE`, since ADIF
3.1.8 defines no submode for it. The message goes in `COMMENT`,
transliterated to ASCII because ADI files are ASCII only. `FREQ`/`BAND` and
`MY_GRIDSQUARE` are written when set.

### Message log

Every message sent and received, and info lines such as pings and logged
QSOs, is appended as plain UTF-8 text with the time in UTC to
`chattergram-messages.txt` in the ADIF log's folder, by default
`~/Documents/ChatterGram/chattergram-messages.txt`. Choose another file under
Settings → Station & Log → Message Log (the name always ends in `.txt`);
File → Show Message Log File opens its folder.

### Push to talk (PTT)

Settings → PTT keys the radio from the app instead of relying on its VOX:

- **Serial port, RTS line**: Digirig and most USB serial PTT cables.
- **Serial port, DTR line**: AIOC in serial mode.
- **CM108 USB audio, HID GPIO**: AIOC (default firmware) and CM108/CM119
  based interfaces; GPIO 3 unless yours is wired differently.

The radio is keyed for the key-up delay (default 200 ms) before the audio
and released after the tail (default 100 ms). PTT is also released when you
stop a transmission, when the app quits, and if playback runs more than 5 s
past its expected end. With PTT in use the leading noise can be shortened.
Select the interface's sound card as both the input and output device.

On Linux, serial ports need membership in the `dialout` group and CM108
devices a udev rule, e.g. `/etc/udev/rules.d/99-chattergram-ptt.rules`:

    SUBSYSTEM=="hidraw", ATTRS{idVendor}=="0d8c", GROUP="audio", MODE="0660"
    SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1209", ATTRS{idProduct}=="7388", GROUP="audio", MODE="0660"

then `sudo udevadm control --reload && sudo udevadm trigger` and replug.

## CLI

    build/chattergram-cli encode -c N0CALL -o hello.wav "hello world"
    build/chattergram-cli encode -c N0CALL -o ping.wav            # ping
    build/chattergram-cli decode hello.wav                        # [N0CALL] hello world
    build/chattergram-cli decode -v --json recording.wav
    build/chattergram-cli devices                                 # list audio devices
    build/chattergram-cli send -c N0CALL "hello over the air"     # play on speakers
    build/chattergram-cli send -c N0CALL -i note.txt              # message from a text file
    build/chattergram-cli send -c N0CALL --ptt cm108 "keyed by the app"   # AIOC
    build/chattergram-cli send -c N0CALL --ptt rts --ptt-port /dev/cu.usbserial-1 "hi"  # Digirig
    build/chattergram-cli listen --json                           # decode from mic until Ctrl-C
    build/chattergram-cli listen --adif log.adif --mycall N0CALL --freq 14.0705

Supported sample rates: 8000, 16000, 32000, 44100, 48000 (WAV files at other
rates must be resampled). Run `chattergram-cli --help` for all options.

## Migrating from OrthoGram or the Rattlegram desktop build

ChatterGram was previously called OrthoGram and was renamed to avoid
confusion with an unrelated Python library of that name. On first start
ChatterGram copies settings and macros from OrthoGram or, if there are none,
from the earlier Rattlegram desktop build, and keeps appending to the ADIF log
those used (by default `~/Documents/OrthoGram/orthogram.adif` or
`~/Documents/Rattlegram/rattlegram.adi`). The old settings are left
untouched.

## Layout

    core/   modem facade (encoder, decoder, events, spectrum) and WAV I/O
    audio/  audio device I/O on miniaudio (no Qt), real-time safe callbacks
    ptt/    push to talk over serial RTS/DTR or CM108 HID GPIO (no Qt)
    app/    Qt Widgets app; modem_worker runs audio + DSP on its own thread,
            macros.cc expands macro tags, rx_view.cc is the receive pane
    cli/    chattergram-cli
    tools/  make_icon.py draws app/icons/chattergram.png
    tests/  round trip tests over simulated channels (noise, frequency offset,
            all rates, modes and channel layouts)

## License

ChatterGram is released under the MIT License, Copyright (c) 2026 Mike Case;
see `LICENSE`. It includes the Rattlegram modem (0BSD) and miniaudio
(MIT No Attribution) and uses Qt under LGPL-3.0; see `THIRD_PARTY_NOTICES.md`.
# chattergram
