# ChatterGram

### What ChatterGram is

ChatterGram sends short text messages over the air as sound, from licensed
amateur radio operators to one another. Connect a computer or phone to a
radio's audio, type a message, and it goes out as a burst of sound that
any station running ChatterGram or [Rattlegram](https://github.com/aicodix/rattlegram)
in range can decode. It is for casual keyboard-to-keyboard contacts (QSOs)
and experimenting on the ham bands.

ChatterGram was inspired by Rattlegram by Ahmet Inan and uses the same
modem, so the two can talk to each other. On top of that it adds:

- a more polished interface, with a waterfall, a running message log and a
  separate pane for composing what you send
- twelve macros (F1-F12) for messages you send often, filled in with your
  call sign, grid square, the other station's call and the time
- QSO logging to an ADIF file, ready for your logbook or LoTW
- band presets from the US (ARRL) band plan
- radio interfacing: on Linux and macOS it keys the radio's push to talk
  (PTT) itself through common interfaces such as the Digirig and AIOC,
  instead of relying on VOX

### What ChatterGram is not

- **Not for emergency or serious use.** ChatterGram is a hobby program for
  casual contacts and experimenting. Don't rely on it for emergency
  communications, public service events or any other work where a message
  must get through.
- **Not for non-amateur radio services.** It is not for FRS, GMRS, MURS, CB
  or any other non-amateur radio service, and it doesn't support them. You
  need an amateur radio license to transmit with it, and it won't transmit
  until your call sign is set.

> ⚠️ **ChatterGram is experimental software.** It is still being developed
> and tested, may have bugs, and may change without notice. It is provided
> as is, without warranty of any kind; use it at your own risk.

<table>
  <tr>
    <td align="center"><img src="docs/screenshots/linux.png" alt="ChatterGram main window on Linux" width="400"><br>Linux</td>
    <td align="center"><img src="docs/screenshots/macos.png" alt="ChatterGram main window on macOS" width="400"><br>macOS</td>
  </tr>
  <tr>
    <td align="center" colspan="2"><img src="docs/screenshots/android.png" alt="ChatterGram on Android" width="220"><br>Android</td>
  </tr>
</table>

The screenshots use mock call signs (N0CALL, W1TEST, K9DEMO), not real
stations.

Available for Linux, macOS and Android. An **iPhone (iOS)** version is
being ported; collaborators can build it for their own phones (see
INSTALL.md). A **Windows** version is planned for the future.

**To install the app, see [INSTALL.md](INSTALL.md).** This page covers
building it from source ([BUILD.md](BUILD.md)), using it ([App](#app): bands,
the signal, logging, push to talk), the command-line tool ([CLI](#cli)) and
the source layout ([Layout](#layout)).

Messages are UTF-8 text. ChatterGram uses the COFDM modem of
[Rattlegram](https://github.com/aicodix/rattlegram) by Ahmet Inan (0BSD) and
is compatible with Rattlegram over the air: the DSP core in
`dsp/` is copied from Rattlegram's `app/src/main/cpp`, and `core/modem.hh` is a
platform-neutral facade over it. The one change in `dsp/decoder.hh` (marked
"ChatterGram") keeps the received constellation points for the reception
diagnostics; decoding is unchanged.

## Build

To build ChatterGram from source (Linux, macOS, Android, iOS), see
[BUILD.md](BUILD.md).

## App

The waterfall on top, then the Messages pane (empty at startup, holds this
session only; sent text in red; a column on the left has one line for each
message with the time, call sign and info, so ASCII art sent as several
messages stays in one piece; click a call sign there to make it the other
station), the transmit pane below it (empty at startup; Cmd/Ctrl+Return
transmits; text over 170 bytes is split into several messages and queued) and
twelve macro buttons (F1-F12, right-click to edit). Drag the dividers to
resize the panes; the sizes are remembered.

**ASCII art: one character may need more than 1 byte.** The limit of 170 is
in bytes (UTF-8), not characters. Plain keyboard characters (letters, digits,
`/ \ | _ #`, the space) take 1 byte each, but much "ASCII art" is drawn with
other characters: accented letters take 2 bytes, Braille patterns (`⣿`), blocks
(`█`) and lines (`─`) take 3, and emoji take 4 or more. The blank in Braille
art is usually a 3-byte Braille character too, not a space.

| Art drawn with | Bytes per character | Longest line that fits in one message |
|---|---|---|
| Plain keyboard characters | 1 | 170 characters |
| Braille, blocks, lines | 3 | 56 characters |

A longer line is split into two messages and the art breaks there, for the
receiving station too, so keep lines within these widths. The byte count under
the transmit pane shows the size of the whole text.

### When a message does not decode: debugging mode

Turn on **Settings → Debugging → Debugging mode** (Android: Settings,
Debugging) to have every failed reception explained in the Messages pane,
with the same text on the desktop and the phone:

    Decoding failed
    SNR 1.4 dB (needs about 5) · peak -5.1 dBFS · 4 dB above the noise · center 1500 Hz
    Too weak: the signal barely rose above the noise. More power, a better antenna or a quieter frequency would help.

- **Decoding failed**: the header (call sign, mode) arrived but the message
  did not. **Heard a signal, but its header did not decode**: something
  ChatterGram-like was heard, too damaged to tell whose.
- **SNR** is measured from the decoded signal itself, in a 2500 Hz bandwidth
  as in FT8; distortion counts as noise. "Needs about" is where half the
  messages of that length decode in plain noise: short messages (up to 85
  bytes) need about 2 dB, long ones (over 128) about 5.
- **peak, % clipped**: your input level. **above the noise**: how much louder
  the signal was than the input between transmissions.
- Then the likely causes: your input clipping or too quiet, the signal too
  weak, loud but distorted (the sender's audio overdriven), part of the audio
  band cut off (filters, FM de-emphasis, microphone and speaker instead of a
  data port), interference at one frequency, or the signal fading or cut off
  at the end (the sender's PTT released early).

Received messages then show their SNR in the status line, so you can see the
margin left.

Debugging mode also records receptions as WAV files: the failed ones (the
default) or all of them. Each holds one transmission and half a second around
it, at 8 kHz when the signal fits (about 50-100 KB). Recordings beyond the
limits you set (by default 200 recordings or 100 MB, whichever comes first)
are deleted oldest first. Desktop: Documents/ChatterGram/Recordings, opened
with the Open Folder button in Settings. Android: menu → Share recordings.
Look into one with `chattergram-cli decode -v FILE`.

The bar at the right of the waterfall is the input level meter, always shown:
the bar is the average level, the line the peak; it turns red when the input
clips. The green mark is the range peaks should stay in (-30 to -3 dBFS;
around -10 is best). Hover over it (tap on the phone) for the numbers.

In the Android app, the waves button in the top bar hides or shows the
waterfall, which leaves more room for messages with the phone on its side. The
choice is remembered.

ChatterGram is for amateur radio (ham) only. On first start (and again if
its wording changes) the app shows an operator responsibility notice: you
transmit only as your license and your country's rules allow, and you are
responsible for every transmission. Accept to continue; Decline quits. It
can be reread from Help → Operator Responsibility (Android: menu →
Operator responsibility). Transmitting (Transmit, Ping,
`<TX>`/`<PING>` macros) is locked until your call sign is set under
Settings → Station & Log; the app asks for it on first start. A call with a
prefix or suffix (`W8MSC/P`, `VE3/W8MSC`, up to 15 characters) is accepted,
but the transmission header has room only for A–Z, 0–9 and spaces, at most
9: it carries the base call (`W8MSC`), and `<MYCALL>` in your messages and
the ADIF log's STATION_CALLSIGN carry the full call. The other station's
call may have a slash too. The grid square
(4 or 6 characters, e.g. FN31 or FN31pr) is optional; it fills `<MYGRID>`
and the ADIF log's MY_GRIDSQUARE. Both are
saved with the other settings (on Linux in
`~/.config/ChatterGram/ChatterGram.conf`, on macOS in
`~/Library/Preferences/org.chattergram.ChatterGram.plist`).

Macro tags: `<MYCALL>` `<CALL>` `<MYGRID>` `<MYGRID4>` `<TIME>` `<UTC>` `<DATE>` `<UDATE>` `<RXMSG>`
`<GPS>` insert text (all times and dates in UTC); `<CLEAR>` empties the transmit
pane first, `<TX>` transmits it, `<PING>` sends a ping, `<RESET_QSO>` clears
the QSO fields (call, grid, comment, date and times) after the macro's text is
filled in. Unknown tags are left as typed.

Settings → Appearance switches between the system's light/dark mode, Light
and Dark. Where the desktop ignores the request (some Linux desktops), or
with Qt older than 6.8, the app falls back to Qt's Fusion style with a
matching palette. The Android app has the same three choices at the bottom of
its Settings screen.

### Bands and frequency presets

The top bar has a Band dropdown and, next to it, five FM and five USB
frequency presets for that band, from the US (ARRL) band plan: every preset
lies inside a US amateur allocation (47 CFR 97.301). Other regions are shown
greyed out under Settings → Station & Log → Band plan and will be added
later (the IARU Region 1 plan is in `core/band_plans.cc` but has bands, such
as 4 m, that US stations may not use). Presets sit in data, digital or
experimental segments of the plan, clear of calling frequencies, APRS,
beacons and FT8; the sources and
segments are listed in `core/band_plans.cc`. The chosen frequency is logged
as FREQ. Local band plans and coordination take precedence.

### The signal, and why it is logged as OFDM

ChatterGram sends Rattlegram's signal: **OFDM** (orthogonal
frequency-division multiplexing), many narrow carriers sent side by side
in the radio's audio. For background on how OFDM works, see
[Orthogonal frequency-division multiplexing](https://en.wikipedia.org/wiki/Orthogonal_frequency-division_multiplexing)
on Wikipedia. The numbers come straight from the modem in `dsp/`:

| Property | Value |
|---|---|
| Carriers | 256 data carriers, 6.25 Hz apart |
| Modulation | differential QPSK (2 bits per carrier per symbol) |
| Symbol | 160 ms plus a 20 ms guard interval = 180 ms |
| Symbol rate | about 5.6 baud on each carrier |
| Occupied bandwidth | about 1.6 kHz (1,586 Hz at 99% power) |
| Audio | 700-2300 Hz at the default 1500 Hz centre (setting: 1000-3000 Hz) |
| Message | up to 170 bytes, polar-coded with a CRC, about 1.1 s on the air |

**Why the log says OFDM, not FM or USB.** In ADIF, MODE records the mode
of the contact, which is the signal that carries the information, not the
radio's own modulation. FT8 sent through an SSB radio is logged as FT8,
not SSB; likewise ChatterGram audio sent through an FM radio is an OFDM
contact, and FM in a log means a voice contact. OFDM is the ADIF 3.1.8
mode for this family of signals. ADIF lists only RIBBIT_PIX and RIBBIT_SMS
as OFDM submodes, neither of which is Rattlegram's signal, so SUBMODE is
left empty rather than borrowing one. Logbook of The World doesn't accept
OFDM yet; see [Uploading to LoTW](#uploading-to-lotw) for the workaround. To
record how it was sent, add it to the comment, e.g. "ChatterGram via 2m FM".

The log's mode is separate from the FCC emission type, which describes
what the transmitter does: audio data through an FM radio is an F2D
emission, through an SSB radio (USB) a J2D emission. Both are data
emissions, which 47 CFR 97.305 allows throughout the 6 m band and every
amateur band above it.

**Why the preset frequencies suit it.**

- *Bandwidth:* 1.6 kHz of audio fits inside an ordinary voice channel. An
  FM radio passes roughly 300-3000 Hz, and the FM presets are 12.5-25 kHz
  apart, the usual simplex spacing, so a ChatterGram signal on FM takes no
  more room than a voice contact. The USB presets are 3 kHz apart, one SSB
  passband each, and 700-2300 Hz sits in the middle of a 2.4-2.8 kHz SSB
  filter.
- *Symbol rate:* about 5.6 baud per carrier, a few hundred times slower
  than the 19.6 kilobaud limit for data on 6 m and 2 m (56 kilobaud on
  1.25 m and 70 cm, 47 CFR 97.307(f)). The long, slow symbols are also what make
  the signal robust: echoes shorter than the 20 ms guard interval don't
  disturb it, and because each carrier is narrow and compared only with
  its own previous symbol (differential QPSK), the uneven audio response
  of FM radios (pre-emphasis, filters) costs little.
- *Segments:* every preset lies in a part of the US (ARRL) band plan meant
  for data, digital or experimental use, such as 145.50-145.80 MHz
  "miscellaneous and experimental modes" on 2 m, and stays clear of calling
  frequencies, APRS, beacons and FT8 (details in `core/band_plans.cc`). The
  band plan is a gentleman's agreement, not law; local band plans and
  coordination come first.
- *Time on the air:* a message lasts about 1.1 s (a ping about 0.4 s)
  plus the noise lead-in, so it shares a simplex frequency well with
  other users.

### QSO logging (ADIF)

The QSO row under the top bar holds the date, start and end time of the
current contact, always in UTC. Choosing a caller (clicking their call
in a received message) sets the date and start time to now. Once the other
station's call is set, exchanging a
message with them fills in the date and start time and moves the end time
forward; Now buttons and manual edits work too. Sending a CQ clears the
other station's call, since it starts a new contact. Their grid
square and the comment are always optional. Log QSO (Cmd/Ctrl+L) ends the QSO
at that moment: it sets the end date and time to now (and the date and
start too, if they are blank), then writes one record with QSO_DATE,
TIME_ON, QSO_DATE_OFF, TIME_OFF, GRIDSQUARE and COMMENT and
clears the call and all QSO fields. The MHz field shows the preset
chosen in the top bar; select Manual Frequency there to unlock it and type any
amateur frequency (e.g. 14.0705). The band follows the frequency, and both
stay for the next QSO. Leave it blank to log the band alone. A
frequency outside the amateur bands is refused. The Android app's Log QSO
sheet does the same, with a frequency field that is always open. Optionally (off by default, since it would duplicate logged QSOs)
every received message can be logged as well. Records go to an ADIF 3.1.8
ADIF file, by default
`~/Documents/ChatterGram/chattergram.adif` (Settings → Station & Log; File →
Show ADIF Log File). Records use `MODE` `OFDM` without `SUBMODE`, since ADIF
3.1.8 defines no submode for it. The Comment field, your own
note such as "ChatterGram via 2m FM", goes in `COMMENT`; it is never
transmitted. Records of received messages have the message there instead.
Both are transliterated to ASCII because ADIF files are ASCII only. `FREQ`/`BAND` and
`MY_GRIDSQUARE` are written when set.

#### Uploading to LoTW

OFDM is a valid mode in the current ADIF standard, but ARRL's Logbook of The
World (LoTW) doesn't recognize it yet (as of December 2026, TQSL 2.8.6 with
configuration data 11.36), so these QSOs are rejected. Until it does, you can
tell TQSL, the program that signs and uploads your log, to send OFDM as the
generic mode **DATA**. This is
[ARRL's own method](https://lotw.arrl.org/lotw-help/pref-adi/) for modes LoTW
doesn't know. Set it up once on each computer you upload from:

1. In TQSL, open File → Display or Modify Preferences (macOS: the application
   menu → Preferences).
2. On the **ADIF Modes** tab, click **Add...**.
3. Type `OFDM` in **ADIF Mode**, choose `DATA` under **Resulting TQSL mode**
   and click **OK**.

Then sign and upload the ADIF file as usual. Only the upload changes: your
ChatterGram log keeps `OFDM`, so there is no need to edit it.

- LoTW confirms a contact when both stations' modes are the same or in the
  same mode group, so the other station should upload it as DATA too.
- The QSO is recorded in LoTW as DATA, not OFDM, which may not count for
  awards that need an exact mode match. A QSO can't be deleted from LoTW once
  uploaded.
- When LoTW accepts OFDM, delete the mapping on the same tab so new QSOs are
  sent as OFDM.

#### Their grid square, read from their messages

When a message arrives from the other station (the call in the QSO row),
ChatterGram looks in it for the grid square they report and fills in their
grid, replacing what was there: their own report beats a guess or a typo.
Both apps use the same rule, `grid_in_message()` in `core/adif.cc`:

- It must follow the word **grid**, **grid square** or **gridsquare**, in
  any case, separated from it only by spaces or a colon:
  `grid EN82`, `GRID SQUARE fn31pr`, `gridsquare: JO62`.
- It must be **4 or 6 characters** and a real Maidenhead locator: two letters
  A-R, two digits, then optionally two letters A-X. It must end there
  (a space, punctuation or the end of the message), so `grid EN82.` counts
  and `grid EN82q` does not.
- The first grid that qualifies is used, written in the usual form (`EN82`,
  `FN31pr`).
- Not detected: a grid not directly after the word (`my grid is EN82`,
  `EN82 grid`), other words that start with grid (`gridlock`), 2- or
  8-character locators, and messages from any station other than the one
  in the QSO row.

The default macros already send it in this form (`… grid <MYGRID4>.`), so two
ChatterGram stations fill in each other's grid automatically. When typing
a message by hand, send your grid the same way (the word grid, then the
locator) so the other station's ChatterGram picks it up.

### Call sign alert (ding)

A short chime plays when a received message names your call sign, so you
can step away from the screen. It is on by default; turn it off in Settings
(desktop: Audio → Call Sign Alert; Android: Settings → Audio).

- It matches your call as a whole word, in any case, including the
  portable, mobile and prefixed forms `W8MSC/P`, `W8MSC/M` and `VE3/W8MSC`.
  `KW8MSC` or `W8MSCX` don't ding, and neither do your own transmissions.
  With `W8MSC/P` as your own call, plain `W8MSC` dings too.
- **It never plays to the radio**, where it would go out on the air. On the
  desktop you choose its output ("Ding output"); if that is the same device
  as the transmit output (including both on the system default), it stays
  silent and says so once in the message pane. On Android it plays on the
  phone's built-in speaker, and stays silent if the phone speaker is the
  output to the radio.
- The sound is generated by the app (`core/call_alert`); there is no sound
  file.

### Message log

Every message sent and received, and info lines such as pings and logged
QSOs, is appended as plain UTF-8 text with the time in UTC to
`chattergram-messages.txt` in the ADIF log's folder, by default
`~/Documents/ChatterGram/chattergram-messages.txt`. Choose another file under
Settings → Station & Log → Message Log (the name always ends in `.txt`);
File → Show Message Log File opens its folder.

### Position from GPS (`<GPS>`)

The `<GPS>` macro tag inserts your current position as an NMEA 0183 GGA
sentence, for example

    $GPGGA,143005.00,4124.8963,N,08151.6838,W,1,08,0.9,250.0,M,,M,,*hh

(about 75 of the 170 bytes in a message). The position is read only while
some macro uses `<GPS>`, so the app asks for location access only then.

- **Desktop:** Settings → GPS chooses the source. A GPS receiver
  on a serial or USB port (with its baud rate, usually 9600 or 4800) has its
  own GGA sentences passed on as received. "This computer's location" uses
  macOS Location Services or GeoClue on Linux; the app builds the sentence,
  usually without satellites or HDOP and, on Wi-Fi positioning, without
  altitude.
- **Android:** the phone's location, asked for the first time a macro uses
  `<GPS>`.
- With no current position (no fix yet, a GPS receiver silent for 30
  seconds, location off or denied), `<GPS>` inserts nothing and the status
  line says why, as for `<CALL>` without a station.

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

A selected device is never silently replaced by the computer's own
microphone or speakers. If the input device is unplugged, or stops
delivering sound (for instance after the computer slept), the indicator
shows NO INPUT and the app reopens it as soon as it is back. If the output
device is missing, nothing is sent and the radio is not keyed. While the app
is open it keeps the computer from going to sleep on its own (Settings →
Audio → "Keep the computer awake"); the screen saver and display sleep still
work.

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
    build/chattergram-cli decode -v rx-fail-20261220-153000-K1ABC.wav     # why it failed
    build/chattergram-cli devices                                 # list audio devices
    build/chattergram-cli send -c N0CALL "hello over the air"     # play on speakers
    build/chattergram-cli send -c N0CALL -i note.txt              # message from a text file
    build/chattergram-cli send -c N0CALL --ptt cm108 "keyed by the app"   # AIOC
    build/chattergram-cli send -c N0CALL --ptt rts --ptt-port /dev/ttyUSB0 "hi"  # Digirig (Linux)
    build/chattergram-cli send -c N0CALL --ptt rts --ptt-port /dev/cu.usbserial-1 "hi"  # Digirig (macOS)
    build/chattergram-cli listen --json                           # decode from mic until Ctrl-C
    build/chattergram-cli listen --adif log.adif --mycall N0CALL --freq 14.0705
    build/chattergram-cli listen -v --save-failed failed/          # explain and record failures
    build/chattergram-cli listen --save-all recordings/            # record every reception

`-c CALL` (your call sign) is required for `encode` and `send`: there is no
anonymous default. `-c W8MSC/P` sends `W8MSC` in the header. Supported sample rates: 8000, 16000, 32000, 44100, 48000
(WAV files at other rates must be resampled). Run `chattergram-cli --help` for all options.

## Layout

    core/   modem facade (encoder, decoder, events, spectrum), reception
            diagnostics (rx_diagnostics: SNR, level, likely causes) and WAV I/O
    audio/  audio device I/O on miniaudio (no Qt), real-time safe callbacks
    ptt/    push to talk over serial RTS/DTR or CM108 HID GPIO (no Qt)
    app/    Qt Widgets app; modem_worker runs audio + DSP on its own thread,
            macros.cc expands macro tags, rx_view.cc is the Messages pane
    cli/    chattergram-cli
    tools/  build and release scripts; make_icon.py draws the icons of every app
    tests/  round trip tests over simulated channels (noise, frequency offset,
            all rates, modes and channel layouts)

## License

ChatterGram is released under the MIT License, Copyright (c) 2026 Mike Case;
see `LICENSE`. It includes the Rattlegram modem (0BSD) and miniaudio
(MIT No Attribution) and uses Qt under LGPL-3.0; see `THIRD_PARTY_NOTICES.md`.
