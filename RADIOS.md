# Radios

Radios tested with ChatterGram, how to connect them, and recommended settings.

## Contents

- [Connection methods](#connection-methods)
  - [Air gap](#air-gap)
  - [AIOC](#aioc)
  - [DigiRig](#digirig)
  - [Custom TTL wiring](#custom-ttl-wiring)
  - [Mini-DIN data port](#mini-din-data-port)
- [Tested radios](#tested-radios)
  - [Baofeng Mini 5](#baofeng-mini-5)
  - [Kenwood TM-V71A](#kenwood-tm-v71a)
  - [Wouxun KG-Q10H](#wouxun-kg-q10h)
  - [Yaesu FT-65R](#yaesu-ft-65r)
  - [Yaesu FTM-100DR](#yaesu-ftm-100dr)
- [K1 connector pinout](#k1-connector-pinout)
  - [Seating the plug fully](#seating-the-plug-fully)
- [Setting levels](#setting-levels)
- [Adding a radio](#adding-a-radio)
- [Sources](#sources)

## Connection methods

| Method | Extra hardware | Keys the radio | Desktop and CLI | Android |
|---|---|---|---|---|
| Air gap | None | By hand or VOX | Yes | Yes (**the only reliable method now**) |
| AIOC 🚧 | AIOC, USB-C cable | CM108 or serial DTR | Yes | No PTT yet |
| DigiRig | DigiRig, radio cable | Serial RTS | Yes | No PTT yet |
| Custom TTL | USB serial adapter, sound card, parts | Serial RTS or DTR | Yes | No PTT yet |

The Android app has no PTT control, so it can only key a radio by hand or with
the radio's VOX.

For the wired methods, select the interface's sound card as both the input and
output device, and set the method under Settings → PTT. Start with the default
key-up delay (200 ms) and tail (100 ms). If the start of a message is cut off,
raise the key-up delay. On Linux see
[Push to talk in the README](README.md#push-to-talk-ptt) for the permissions
serial ports and CM108 devices need.

Test with the radio on low power and a dummy load or a clear frequency.

### Air gap

No cable: the speaker of one device plays into the microphone of the other.

1. Set PTT to **None (use the radio's VOX)**. This is the default.
2. Receive: hold the computer's or phone's microphone near the radio's speaker.
3. Transmit: hold the radio's microphone near the computer's or phone's
   speaker. Key the radio by hand, or turn on its VOX.
4. With VOX, keep **Leading noise** at 1 second (the default) or more: it
   gives VOX time to key up before the message starts. If the radio drops out
   or misses the start, use a more sensitive VOX level or longer noise.

On a desktop, turn off any noise suppression, echo cancellation or automatic
gain in the system's audio settings. The Android app already opens the
microphone unprocessed.

### AIOC

> 🚧 **Work in progress on all radios.** Use the [air gap](#air-gap) for
> anything that has to work. Results so far: receive works; transmit works
> only with the radio's VOX and the plug pushed fully in, and the right
> levels are still being found.

The [All-In-One-Cable](https://github.com/skuep/AIOC) plugs into a K1 socket
and provides a sound card and PTT over one USB-C cable.

1. With the radio off, push the AIOC fully into the K1 socket.
2. Connect it to the computer with a USB-C cable, then turn on the radio.
3. Select the AIOC as input and output device, at **48000 Hz** (its preferred
   rate).
   Push the AIOC fully into the radio: a plug that isn't fully seated can
   receive but not transmit (see [Seating the plug fully](#seating-the-plug-fully)).
4. Under Settings → PTT choose one of:

| PTT method | Port | Notes |
|---|---|---|
| **CM108 USB audio, HID GPIO** (recommended) | The AIOC | GPIO 3. Needs firmware 1.2.0 or later |
| **Serial port, DTR line** | macOS `/dev/cu.usbmodem*`, Linux `/dev/ttyACM*` | The AIOC keys on DTR high with RTS low. **RTS line** does not work |

From the command line:

    build/chattergram-cli send -c N0CALL --ptt cm108 "hello"

If USB disconnects or PTT sticks on transmit, RF is probably getting into the
USB cable, a known AIOC issue with handheld antennas. Lower the power, try a
tiger tail (counterpoise) or balanced antenna, or put ferrites on the cable.

Hardware 1.2 needs firmware 1.4.0 or later.

### DigiRig

[Digirig Mobile](https://digirig.net) is a sound card and a USB serial port in
one. Its RTS line switches the radio's PTT to ground.

1. With the radio off, connect the **audio** socket to the radio. For K1
   radios use Digirig's audio/PTT cable (black K1 plug), which carries audio
   and PTT. It needs Digirig Mobile **1.6 or later**, in any configuration.
2. Connect USB to the computer, then turn on the radio.
3. Select the DigiRig's sound card as input and output device.
4. Under Settings → PTT choose **Serial port, RTS line** and the DigiRig's
   port (often `/dev/cu.usbserial-*` on macOS, `/dev/ttyUSB*` on Linux).

From the command line:

    build/chattergram-cli send -c N0CALL --ptt rts --ptt-port /dev/cu.usbserial-1 "hello"

Wiring of Digirig's K1 audio/PTT cable, for making your own:

| DigiRig audio plug (3.5 mm TRRS) | Signal | K1 contact |
|---|---|---|
| Tip | Audio from radio | 2.5 mm tip |
| Ring 1 | Audio to radio | 3.5 mm ring |
| Ring 2 | PTT | 3.5 mm sleeve |
| Sleeve | Ground | 2.5 mm sleeve |

- The green K1 cable goes in the serial socket and is for programming the
  radio. It is not used by ChatterGram.
- Cables for other products (e.g. BTECH APRS-K1) are wired differently, even
  where the plugs fit.
- Digirig Mobile 1.5 has no PTT on its audio socket. It needs a solder jumper
  changed to bring RTS PTT out on the tip of its serial socket.

### Custom TTL wiring

A USB serial adapter for PTT plus a USB sound card for audio.

> **Untested.** This circuit has not been built and tested with ChatterGram
> yet. Check it with a multimeter before connecting a radio.

**PTT.** On TTL adapters RTS and DTR are *active low*: the pin goes to 0 V when
the app keys. Do not wire the pin straight to the radio, whose PTT line may be
at a different voltage. Do not drive an NPN transistor from it either: that
inverts the signal and transmits while idle. An optocoupler (e.g. PC817) has
the right sense and keeps the two sides isolated:

                    470 Ω
    adapter 3.3 V ──/\/\/──┐            ┌── radio PTT (K1 3.5 mm sleeve)
                          [LED]  ⇒  [transistor]
    adapter RTS  ──────────┘            └── radio ground (K1 2.5 mm sleeve)

    LED: anode to the resistor, cathode to RTS.
    Transistor: collector to PTT, emitter to ground.

Use a 3.3 V adapter with RTS (or DTR) broken out, and choose **Serial port,
RTS line** (or **DTR line**). Many adapters bring out only one of the two.

**Audio.** Do not connect a headphone or line output straight to the mic input:
it is far too strong.

| From | Through | To |
|---|---|---|
| Sound card output (tip) | 1 µF in series, then a 100 kΩ / 10 kΩ divider to ground | K1 3.5 mm ring (mic) |
| K1 2.5 mm tip (speaker) | 100 kΩ / 10 kΩ divider to ground, then 1 µF in series | Sound card mic input |
| Sound card ground | – | K1 2.5 mm sleeve (ground) |

In each divider the 100 kΩ is in series and the 10 kΩ goes from its far end to
ground. These values are a starting point. If hum or RF is a problem, use a
600:600 Ω audio isolation transformer in each audio line.

**Before connecting the radio:**

- With the app closed and USB plugged in, PTT to ground must be open.
- Opening the port can pulse RTS and DTR. ChatterGram drops them at once, but
  the radio may key briefly, so have it off or on a dummy load.
- Leave the adapter's TXD and RXD unconnected. TXD shares a contact with PTT
  on K1 radios.
- Never connect anything to the 3.5 mm tip (supply from the radio), and never
  join the two sleeves except through the PTT switch.

### Mini-DIN data port

Most mobile radios (Kenwood, Yaesu, Icom, and others) have a 6-pin mini-DIN
DATA jack for packet. It carries receive audio, transmit audio and PTT, and
leaves the microphone alone, so it is the cleanest connection.

> **Unverified pinout.** This is the common Kenwood layout. Check it against
> the radio's manual before wiring anything yourself; ready-made cables
> (Digirig, SignaLink) avoid the question.

| Pin | Signal | Use |
|---|---|---|
| 1 | PKD | Audio to the radio (transmit) |
| 2 | GND | Ground |
| 3 | PKS | PTT: ground it to transmit |
| 4 | PR9 | Receive audio for 9600 baud (unfiltered) |
| 5 | PR1 | Receive audio for 1200 baud (normal filtering) |
| 6 | SQC | Squelch status (not needed) |

- Set the radio's data speed to **1200** and use PR1 for receive: the
  ChatterGram signal is about 1.6 kHz wide and sits in the voice band.
- Choose the band the DATA jack uses in the radio's menu.
- Keying through PKS usually mutes the microphone while transmitting.

## Tested radios

✅ works · ❌ tried, does not work · 🚧 work in progress, not reliable yet · – not tested · n/a
doesn't fit this radio. Only results from real tests go in this table.

> **Right now the only reliable method is the air gap.** The AIOC is a work
> in progress on every radio: its K1 plug has to be seated exactly (see
> [Seating the plug fully](#seating-the-plug-fully)), its PTT has not keyed a
> tested radio usefully, and transmit levels with VOX are still being worked
> out.

| Radio | Air gap RX | Air gap TX | AIOC | DigiRig | Custom TTL |
|---|:---:|:---:|:---:|:---:|:---:|
| [Baofeng Mini 5](#baofeng-mini-5) | ✅ | ✅ | 🚧 TX with VOX | – | – |
| [Kenwood TM-V71A](#kenwood-tm-v71a) | – | – | n/a | – | n/a |
| [Wouxun KG-Q10H](#wouxun-kg-q10h) | – | – | 🚧 VOX only | – | – |
| [Yaesu FT-65R](#yaesu-ft-65r) | – | – | n/a | – | n/a |
| [Yaesu FTM-100DR](#yaesu-ftm-100dr) | – | – | n/a | – | n/a |

### Baofeng Mini 5

- Connector: K1 (recessed socket)
- AIOC: 🚧 work in progress; use the air gap
- Tested with: ChatterGram 0.1.34-dev, desktop (macOS), 2026-12-08;
  ChatterGram 0.1.40, desktop (Linux Mint 22, PipeWire), 2026-12-11

| Connection | RX | TX | PTT method | Notes |
|---|:---:|:---:|---|---|
| Air gap | ✅ | ✅ | By hand / VOX | |
| AIOC | ✅ | ✅ | VOX | Works with VOX at 1 and the AIOC output at 80% (Linux, below) |
| AIOC | – | ❌ | CM108 | The radio keys (LED red), but the other radio hears nothing |

With the AIOC, use the radio's VOX: set ChatterGram's PTT method to **None
(use the radio's VOX)** and turn VOX on in the radio. The recessed socket may
keep the AIOC from seating fully (see Digirig's forum, "UV-5R Mini Cable
Fit", and [Seating the plug fully](#seating-the-plug-fully)); the CM108 result
above (keys, but no audio) is what a partly seated plug looks like.

**Transmit level for VOX.** On Linux (2026-12-11), with the AIOC output set in
the system's sound settings (PipeWire sink "All-In-One-Cable Mono") and the
AIOC's own mixer ("AIOC Audio Out Volume") at 100% throughout:

| Radio VOX | AIOC output | Result |
|---|---|---|
| 5 | 40% (−23.9 dB) | Does not key |
| 5 | 75% (−7.5 dB) | Does not key |
| 5 | 100% (0 dB) | Keys, but the receiving radio gets decode errors (overdriven) |
| **1** | **80% (−5.8 dB)** | **Keys and decodes** |

VOX level 1 is the most sensitive setting on this radio, which lets the
output stay below the level that overdrives it. Receive worked at every
level. The AIOC guide suggests 30–50% output with hardware PTT; with VOX the
radio needs more to key.

| Setting | Value |
|---|---|
| VOX level | **1** (most sensitive) |
| PTT method | None (VOX) |
| Output level (Linux, AIOC) | **80%** (100% overdrives; 75% and below don't key at VOX 5) |
| Leading noise | Default (1 second) |
| SQL | TODO |
| Roger beep | TODO |

### Kenwood TM-V71A

> **Untested.** Nothing below has been tried with ChatterGram yet; it is the
> expected setup.

- Connector: 6-pin mini-DIN DATA jack on the rear (see
  [Mini-DIN data port](#mini-din-data-port)). The AIOC does not fit.
- Interface: Digirig Mobile with its mini-DIN data cable (PTT: serial RTS),
  or a SignaLink USB (PTT: None, it keys the radio itself), or a CM108
  interface with a mini-DIN cable (PTT: CM108).
- Mobile radio: start on low power.

| Connection | RX | TX | PTT method | Notes |
|---|:---:|:---:|---|---|
| DigiRig (mini-DIN) | – | – | RTS | |
| SignaLink USB (mini-DIN) | – | – | None (interface's VOX) | |
| CM108 interface (mini-DIN) | – | – | CM108 | |

| Setting | Value |
|---|---|
| Data band (menu) | The band (A or B) tuned to the ChatterGram frequency |
| Data speed (menu) | 1200 |
| Roger beep, tones | Off |
| Key-up delay / tail | 200 ms / 100 ms to start |
| Computer volume | Start low; the data input expects a small signal |

### Wouxun KG-Q10H

- Connector: K1
- AIOC: 🚧 work in progress; use the air gap. On 2026-12-11 (Android) VOX
  keyed the radio only with the AIOC pressed in hard and the phone's media
  volume near full; at 12 of 15 it no longer keyed with VOX at 5
- Tested with: ChatterGram 0.1.34-dev, desktop (macOS), 2026-12-08

| Connection | RX | TX | PTT method | Notes |
|---|:---:|:---:|---|---|
| AIOC | ✅ | ✅ | VOX | Received messages decode. Transmit works with the radio's VOX |
| AIOC | – | ❌ | CM108 | The AIOC's LED shows PTT on, but the radio does not key |

The AIOC fits this radio's socket very tightly: on 2026-12-11 (Android, AIOC
selected under Settings → Audio) transmit worked only while the AIOC was
pressed hard against the radio; receive worked without. See [Seating the plug
fully](#seating-the-plug-fully).

Until then, use the radio's VOX: set ChatterGram's PTT method to **None (use
the radio's VOX)** and turn VOX on in the radio. The CM108 PTT failure above
may have the same cause (PTT is on the 3.5 mm plug) and needs a retest with
the AIOC fully seated. Digirig lists the KG-Q10H as compatible only with
Digirig Mobile 1.6 or later, which may also point to a fit or wiring
difference.

| Setting | Value |
|---|---|
| VOX level | 5 (works) |
| PTT method | None (VOX) |
| Leading noise | Default (1 second) |
| SQL | TODO |
| Roger beep | TODO |

### Yaesu FT-65R

> **Untested.** Nothing below has been tried with ChatterGram yet; it is the
> expected setup.

- Connector: Yaesu speaker-mic jack, a 3.5 mm + 2.5 mm pair with 7.5 mm
  spacing and Yaesu's own wiring. It is **not K1**: the AIOC and K1 cables
  don't fit. No official pinout found.
- Interface: Digirig Mobile with Digirig's FT-65R cable (also for FT-25R,
  FT-4XR, FT-4VR). PTT: **Serial port, RTS line**.
- Known problem: on some units the Digirig cable passes audio but doesn't
  key the radio (reported with Japanese-made FT-65s, older cables, and a
  2.5 mm plug tip that doesn't reach the contact). Users fall back to the
  radio's **VOX** with ChatterGram's PTT method set to **None**.

| Connection | RX | TX | PTT method | Notes |
|---|:---:|:---:|---|---|
| Air gap | – | – | By hand / VOX | |
| DigiRig (FT-65R cable) | – | – | RTS | VOX if RTS doesn't key it |

| Setting | Value |
|---|---|
| Mode | Analog FM |
| VOX | Off with RTS PTT; on (try level 5) as the fallback |
| Roger beep | Off |
| Key-up delay / tail | 200 ms / 100 ms to start |
| Computer volume | Start low |

### Yaesu FTM-100DR

> **Untested.** Nothing below has been tried with ChatterGram yet; it is the
> expected setup.

- Connector: 6-pin mini-DIN DATA jack on the rear (see
  [Mini-DIN data port](#mini-din-data-port); check the pin table in the
  FTM-100DR manual). The AIOC does not fit.
- Interface: as for the [Kenwood TM-V71A](#kenwood-tm-v71a): Digirig Mobile
  (PTT: serial RTS), SignaLink USB (PTT: None) or a CM108 interface (PTT:
  CM108), each with a mini-DIN data cable.
- Mobile radio: start on low power.

| Connection | RX | TX | PTT method | Notes |
|---|:---:|:---:|---|---|
| DigiRig (mini-DIN) | – | – | RTS | |
| SignaLink USB (mini-DIN) | – | – | None (interface's VOX) | |
| CM108 interface (mini-DIN) | – | – | CM108 | |

| Setting | Value |
|---|---|
| APRS modem (Set-up menu) | **Off**: needed before a sound-card interface works through the DATA jack |
| Mode | Analog **FM**, not C4FM digital; automatic mode select (AMS) off |
| Data band | The band tuned to the ChatterGram frequency |
| Data speed | 1200 (factory default on related Yaesu models) |
| Roger beep, tones | Off |
| Key-up delay / tail | 200 ms / 100 ms to start |
| Computer volume | Start low: Yaesu data inputs expect a very small signal at 1200 |

## K1 connector pinout

The two-pin Kenwood-style plug used by most Baofeng handhelds. Other makers use
plugs that look alike with different wiring: check before connecting.

| Contact | 3.5 mm plug | 2.5 mm plug |
|---|---|---|
| **Tip** | +V from the radio: leave unconnected | Speaker + (audio from radio) |
| **Ring** | Mic + (audio to radio) | Data from the radio (programming) |
| **Sleeve** | PTT, mic −, and data to the radio | Ground, speaker − |

The radio transmits when the 3.5 mm sleeve is connected to the 2.5 mm sleeve,
so **the 3.5 mm sleeve is not ground.** Tying it to ground keys the radio
continuously.

### Seating the plug fully

K1 adapters such as the AIOC have very little tolerance: **both plugs must be
pushed all the way into the radio.** A plug that is almost in still makes
some contacts and not others, which looks like a software or level problem:

- **Receive works, transmit does not:** the speaker contacts (2.5 mm plug)
  touch, the mic and PTT contacts (3.5 mm plug) don't. The radio never hears
  the audio, so VOX doesn't trigger, however loud the computer or phone is.
- **The radio keys but sends nothing:** PTT touches, mic + does not.
- **PTT does nothing** although the AIOC's LED shows it on.

Check by pressing the adapter firmly against the radio while transmitting: if
it works only then, the plug isn't seated. A recessed socket, the radio's case
or a belt clip can stop the adapter's body before the plugs are fully in. A
short K1 extension cable (male to female) between radio and adapter usually
fits; otherwise remove what blocks it, or hold the adapter in with a strap.
This applies to every radio with a K1 socket.

## Setting levels

Starting points, to be adjusted per radio:

- **Receive:** start with the radio's volume at about a third and raise it
  until messages decode. If the audio is distorted, turn it down.
- **Transmit:** start with a low computer volume and raise it until another
  station decodes you reliably. Overdriving distorts the signal, so the
  loudest setting is not the best one.
- **Roger beep:** turn it off. It adds a tone after each message.
- **Wide or narrow:** use the same bandwidth on both radios.
- **Squelch:** if the starts of messages are lost, lower it or open it.
- **Processing:** turn off compander, scrambler and noise reduction.
- **VOX:** turn it off when using AIOC, DigiRig or TTL PTT.

## Adding a radio

Add a row to [Tested radios](#tested-radios) and a line to
[Contents](#contents), then copy this section and fill it in. Keep radios in
alphabetical order by manufacturer, then by model, in all three places.

    ### Maker Model

    - Connector: K1 / other
    - Tested with: ChatterGram version, desktop / Android / CLI

    | Connection | RX | TX | PTT method | Notes |
    |---|:---:|:---:|---|---|
    | Air gap | – | – | By hand / VOX | |
    | AIOC | – | – | CM108 / DTR | |
    | DigiRig | – | – | RTS | |
    | Custom TTL | – | – | RTS / DTR | |

    | Setting | Value |
    |---|---|
    | SQL | |
    | Roger beep | |
    | Radio volume | |
    | Computer volume | |
    | VOX level | |
    | Leading noise | |
    | Key-up delay / tail | |

## Sources

- K1 pinout: [Miklor](https://www.miklor.com/COM/UV_Technical.php)
- AIOC: [project README](https://github.com/skuep/AIOC)
- Mini-DIN radios: [Masters Communications FAQ](https://masterscommunications.com/products/radio-adapter/faq/radios-with-mini-din6.html)
  (FTM-100 APRS modem), [FTM-100DR manual](https://www.manualslib.com/manual/1112963/Yaesu-Ftm-100dr.html)
- FT-65R: [Digirig FT-65R cable](https://digirig.net/product/yaesu-ft65r-cable-for-digirig-mobile/),
  [PTT problems thread](https://forum.digirig.net/t/ptt-not-working-for-yaesu-ft-65-or-ft-4x-not-a-digirig-problem-or-digirig-cable-problem/2389)
- Digirig: [K1 cable wiring](https://forum.digirig.net/t/btech-aprs-k1-audio-cable/2621),
  [cable compatibility](https://digirig.net/product/baofeng-cables/),
  [hardware PTT](https://digirig.net/vhf-uhf-digital-modes-with-budget-hts/)
