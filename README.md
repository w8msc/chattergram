# OrthoGram (macOS / Linux)

OrthoGram sends and receives short UTF-8 text messages over audio, with a
receive/transmit layout, macros, band presets and ADIF QSO logging for
amateur radio. It uses the COFDM modem of
[Rattlegram](https://github.com/aicodix/rattlegram) by Ahmet Inan (0BSD) and
is compatible with Rattlegram over the air: the DSP core in
`dsp/` is copied verbatim from Rattlegram's `app/src/main/cpp`, and `core/modem.hh` is a
platform-neutral facade over it.

## Build

Requires CMake 3.20+, a C++17 compiler and Qt 6.5+ (Widgets). miniaudio is
downloaded at configure time (pinned by hash).

    # macOS
    brew install cmake qt
    cmake -S . -B build -DCMAKE_PREFIX_PATH=$(brew --prefix qt)
    # Debian/Ubuntu
    sudo apt install cmake g++ qt6-base-dev

    cmake --build build -j
    ctest --test-dir build
    open build/app/OrthoGram.app      # macOS
    build/app/orthogram                # Linux

Pass `-DORTHOGRAM_BUILD_APP=OFF` to build only the core and CLI (no Qt).

On x86-64 the core is built with `-march=x86-64-v2` (SSE4.1) by default;
pass `-DORTHOGRAM_X86_ARCH=x86-64-v3` for AVX2 or `native` for local builds.
arm64 (Apple Silicon, Raspberry Pi) uses NEON automatically.

## App

Receive pane on top (empty at startup, holds this session only; sent text in red; click a call sign to make it the
other station), transmit pane below (empty at startup; Cmd/Ctrl+Return transmits; text over
170 bytes is split into several messages and queued), twelve macro buttons
(F1-F12, right-click to edit) and the waterfall.

Macro tags: `<MYCALL>` `<CALL>` `<MYGRID>` `<MYGRID4>` `<TIME>` `<UTC>` `<DATE>` `<UDATE>` `<RXMSG>`
insert text; `<CLEAR>` empties the transmit pane first, `<TX>` transmits it,
`<PING>` sends a ping. Unknown tags are left as typed.

Settings → Appearance switches between the system's light/dark mode, Light
and Dark. Where the desktop ignores the request (some Linux desktops) the
app falls back to Qt's Fusion style with a matching palette.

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
`~/Documents/OrthoGram/orthogram.adif` (Settings → Station & Log; File →
Show ADIF Log File). Records use `MODE` `OFDM` without `SUBMODE`, since ADIF
3.1.8 defines no submode for it. The message goes in `COMMENT`,
transliterated to ASCII because ADI files are ASCII only. `FREQ`/`BAND` and
`MY_GRIDSQUARE` are written when set.

### Message log

Every message sent and received, and info lines such as pings and logged
QSOs, is appended as plain UTF-8 text with the time in UTC to
`orthogram-messages.txt` in the ADIF log's folder, by default
`~/Documents/OrthoGram/orthogram-messages.txt`. Choose another file under
Settings → Station & Log → Message Log (the name always ends in `.txt`);
File → Show Message Log File opens its folder.

## CLI

    build/orthogram-cli encode -c N0CALL -o hello.wav "hello world"
    build/orthogram-cli encode -c N0CALL -o ping.wav            # ping
    build/orthogram-cli decode hello.wav                        # [N0CALL] hello world
    build/orthogram-cli decode -v --json recording.wav
    build/orthogram-cli devices                                 # list audio devices
    build/orthogram-cli send -c N0CALL "hello over the air"     # play on speakers
    build/orthogram-cli send -c N0CALL -i note.txt              # message from a text file
    build/orthogram-cli listen --json                           # decode from mic until Ctrl-C
    build/orthogram-cli listen --adif log.adif --mycall N0CALL --freq 14.0705

Supported sample rates: 8000, 16000, 32000, 44100, 48000 (WAV files at other
rates must be resampled). Run `orthogram-cli --help` for all options.

## Migrating from the Rattlegram desktop build

On first start OrthoGram copies settings and macros
from the earlier Rattlegram desktop build, and keeps appending to
an existing `~/Documents/Rattlegram/rattlegram.adi`. The old settings are left
untouched.

## Layout

    core/   modem facade (encoder, decoder, events, spectrum) and WAV I/O
    audio/  audio device I/O on miniaudio (no Qt), real-time safe callbacks
    app/    Qt Widgets app; modem_worker runs audio + DSP on its own thread,
            macros.cc expands macro tags, rx_view.cc is the receive pane
    cli/    orthogram-cli
    tools/  make_icon.py draws app/icons/orthogram.png
    tests/  round trip tests over simulated channels (noise, frequency offset,
            all rates, modes and channel layouts)

## License

OrthoGram is released under the MIT License, Copyright (c) 2026 Mike Case;
see `LICENSE`. It includes the Rattlegram modem (0BSD) and miniaudio
(MIT No Attribution) and uses Qt under LGPL-3.0; see `THIRD_PARTY_NOTICES.md`.
# orthogram
