# ChatterGram: FCC rule review of transmissions

Reviewed commit `e116e70` (Android: FRS and GMRS channel selector; version 0.1.11).
Engineering review against 47 CFR Parts 95 and 97, not legal advice.

The Part 95 FRS/GMRS data rules are written as design requirements for certified
radios with built-in data (95.587(c), 95.1787). Sending modem audio through a voice
radio isn't really covered, so that use is a gray area. But even inside the framework
that does allow data, the app breaks several limits.

## How durations were measured

Built `core/modem.cc` with a small test program that called `encode()` at 48 kHz and
timed the first to the last non-zero sample. One symbol is 0.18 s
(1280 + 160 samples at 8 kHz). A transmission is made of:

- noise symbols (0, 1, 3, 6, 11 or 22)
- 1 Schmidl-Cox symbol
- 1 preamble symbol
- 4 payload symbols (none for a ping)
- 11 fancy-header symbols (only when the fancy header is on)
- 1 silence symbol

| Setting | Ping | Text (any length, 1-170 bytes) |
|---|---|---|
| noise 0 | 0.38 s | 1.10 s |
| noise 1 | 0.56 s | 1.28 s |
| noise 3 | 0.92 s | 1.64 s |
| noise 6 (default) | 1.46 s | 2.18 s |
| noise 22 + fancy header | 6.32 s | 7.04 s |

The PTT lead (default 200 ms) and tail (100 ms) come on top of these times.

Occupied bandwidth is 1,586 Hz (99% power) at any carrier setting. At a 1500 Hz
carrier, the audio spans 703-2289 Hz.

## FRS / GMRS - likely violations (fix these first)

### 1. Text messages always last longer than 1 second
- Rules: 95.587(c)(3) for FRS and 95.1787(a)(2) for GMRS. Each digital data
  transmission must not exceed one second.
- No setting can comply: even with zero noise symbols, a text message lasts 1.10 s.
  Only pings with 3 or fewer noise symbols fit.
- Fix: when the service is FRS or GMRS:
  - block text transmissions entirely
  - allow pings only, and force noise symbols to 3 or fewer
  - turn off the fancy header

### 2. No 30-second spacing between transmissions
- Rules: 95.587(c)(4) and 95.1787(a)(3). No more than one data transmission
  per 30 seconds.
- Places in the code that break it:
  - `app/main_window.cc:61`: `kQueueGapMs = 750`. Split messages go out 0.75 s apart.
  - `queueText()`, `queuePing()` and macros queue transmissions with no rate limit.
  - Repeater mode retransmits automatically.
- Fix: in FRS and GMRS:
  - enforce at least 30 s from the end of the last transmission to the next one
  - do not split long text
  - show a countdown

### 3. GMRS repeater channels 15R-22R carry data on the 467 MHz main channels
- Rules:
  - 95.1773(c): data is limited to the 462 MHz main channels and to the
    462/467 MHz interstitial channels.
  - 95.1787(a)(5): units must not be capable of sending data on the 467 MHz
    main channels.
- Code: `core/band_plans.cc:124` adds 15R-22R, which transmit on 467.550-467.725 MHz.
  The same list is used in `mobile/` through ffi.
- Fix: remove the R channels from the data channel list, or make them receive-only.

### 4. GMRS station identification
- Rule: 95.1751. The FCC call sign must be sent at the end of a transmission or
  series of transmissions, and every 15 minutes. It must be sent by voice in
  English or as audible international Morse code.
- The base37 call sign in the Rattlegram header does not meet this rule.
- Fix: in GMRS, send an automatic Morse ID of the call sign as an audible tone.
  Send it at the end of each transmission or series, and at least every 15 minutes.
  Keep it at 20 wpm or less to match the ham ID tooling.

### 5. Repeater mode can be turned on in every service
- Code: `app/settings_dialog.cc:246-264` and `MainWindow::repeat()`
  (`app/main_window.cc:1137`). Neither checks the service.
- FRS: 95.587(d) says FRS transmitters must not be capable of store-and-forward
  packet operation. "Retransmit every received message" is exactly that.
- GMRS: the app retransmits other stations' data automatically under their call
  sign (`main_window.cc:1156`). Your station never identifies itself, which also
  breaks 95.1751.
- Fix: disable and hide repeater mode for FRS and GMRS, and have `repeat()` ignore
  it in those services as well.

### 6. GMRS data is permitted only from hand-held portable units
- Rule: 95.1731(d) and 95.1787 apply to hand-held portable units only. A mobile or
  base GMRS station has no data permission.
- The app can't tell what radio is attached.
- Fix: show a warning or a confirm step when GMRS is selected.

### 7. Allowed content: location data, or a brief text to one specific unit
- Rules: 95.531(a) for FRS and 95.1731(d) for GMRS.
- Rattlegram messages have no addressee. General calls such as "anyone on
  channel 3?" don't fit.
- This is lower priority than items 1-5. Fix: check the default FRS and GMRS
  macros (`app/macros.cc`, `mobile/lib/macros.dart`) and consider requiring the
  other station's call or name before sending.

## Ham (Part 97)

### 8. Repeater mode retransmits under the originator's call sign
- Rule: 97.119(a). A station must not send unidentified communications or signals,
  or use a call sign not assigned to it. A retransmitting station never sends its
  own call.
- Code: `app/main_window.cc:1156` ("Repeat under the original sender's call sign").
- Fix, either one:
  - Retransmit with your own call in the header and the originator's call in the
    payload, e.g. `de W8MSC rpt N0CALL: ...`.
  - Add a CW ID of your own call at least every 10 minutes and at the end.
- If repeater mode is ever used on HF, also check 97.221 (automatic control of data
  stations is limited on HF).

### 9. IARU Region 1 presets fall outside US amateur bands
- Rule: 97.301. The US 13 cm allocation is 2300-2310 and 2390-2450 MHz. 4 m is not
  a US amateur band.
- Code:
  - `core/band_plans.cc:70`: the 4m presets, 70.12-70.36 MHz
  - `core/band_plans.cc:87`: 13cm presets at 2320.300-2320.312 USB and
    2321.050-2321.150 FM
- A US station that selects the Region 1 plan gets out-of-band presets.
- Fix, any of:
  - warn when the plan is Region 1 and the call sign has a US prefix
    (K, N, W, AA-AL)
  - hide those bands for US call signs
  - label those bands "not available in the US"

### 10. Identification in the digital header (gray area)
- Rule: 97.119(b)(3) requires data ID to use "a specified digital code". The base37
  call sign field is not one of the codes listed in 97.309(a).
- Many digital modes are in the same position and it's rarely enforced.
- Fix: an optional automatic CW ID (20 wpm or less), sent at the end of a
  transmission or series and every 10 minutes.

## Checked and OK

- US (ARRL) presets: all inside US bands and in data or experimental segments.
- FRS/GMRS power and channel table: FRS 2/0.5/2 W, GMRS 5/0.5/50 W. Frequencies
  match 95.563 and 95.1763.
- FRS sending as ANONYMOUS: FRS has no identification requirement. The FRS list has
  no repeater channels.
- Bandwidth: 1.6 kHz of audio fits easily inside every FM channel and every SSB
  passband used.
- Ultrasonic carrier option: the radio's audio path filters it. No rule issue found.

## Suggested work order

1. Items 1-3 and 5: service-gating in `Settings` / `MainWindow` and the Flutter
   `AppState`. These are hard blocks, plus the channel-list change.
2. Item 4: a Morse ID generator in `core/`, shared by the desktop and mobile apps.
   It is reused for items 8 and 10.
3. Items 8 and 9: changes to ham repeater identification and band-plan warnings.
4. Item 6 and item 7: warnings and macro wording.
