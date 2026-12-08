# Radios

Radios tested with ChatterGram, how to connect them, and recommended settings.

## Contents

- [Tested radios](#tested-radios)
  - [Baofeng Mini 5](#baofeng-mini-5)
  - [Wouxun KG-Q10H](#wouxun-kg-q10h)
- [Connection methods](#connection-methods)
  - [Air gap](#air-gap)
  - [AIOC](#aioc)
  - [DigiRig](#digirig)
  - [Custom TTL wiring](#custom-ttl-wiring)
- [K1 connector pinout](#k1-connector-pinout)
- [Setting levels](#setting-levels)
- [Adding a radio](#adding-a-radio)
- [Sources](#sources)

## Tested radios

✅ works · ❌ tried, does not work · – not tested. Only results from real tests
go in this table.

| Radio | Air gap RX | Air gap TX | AIOC | DigiRig | Custom TTL |
|---|:---:|:---:|:---:|:---:|:---:|
| [Baofeng Mini 5](#baofeng-mini-5) | ✅ | ✅ | ✅ TX with VOX | – | – |
| [Wouxun KG-Q10H](#wouxun-kg-q10h) | – | – | ✅ VOX only | – | – |

### Baofeng Mini 5

- Connector: K1 (recessed socket)
- Tested with: ChatterGram 0.1.34-dev, desktop (macOS), 2026-12-08

| Connection | RX | TX | PTT method | Notes |
|---|:---:|:---:|---|---|
| Air gap | ✅ | ✅ | By hand / VOX | |
| AIOC | – | ✅ | VOX | Transmit works with the radio's VOX |
| AIOC | – | ❌ | CM108 | The radio keys (LED red), but the other radio hears nothing |

With the AIOC, use the radio's VOX: set ChatterGram's PTT method to **None
(use the radio's VOX)** and turn VOX on in the radio. The recessed socket may
keep the AIOC from seating fully (see Digirig's forum, "UV-5R Mini Cable
Fit").

| Setting | Value |
|---|---|
| VOX level | 5 (works) |
| PTT method | None (VOX) |
| SQL | TODO |
| Roger beep | TODO |

### Wouxun KG-Q10H

- Connector: K1
- Tested with: ChatterGram 0.1.34-dev, desktop (macOS), 2026-12-08

| Connection | RX | TX | PTT method | Notes |
|---|:---:|:---:|---|---|
| AIOC | ✅ | ✅ | VOX | Received messages decode. Transmit works with the radio's VOX |
| AIOC | – | ❌ | CM108 | The AIOC's LED shows PTT on, but the radio does not key |

The AIOC does not key this radio, so use the radio's VOX: set ChatterGram's
PTT method to **None (use the radio's VOX)** and turn VOX on in the radio.
Why the AIOC's PTT doesn't key it is not known yet. Digirig lists the KG-Q10H
as compatible only with Digirig Mobile 1.6 or later, which suggests this radio
needs different PTT wiring than a Baofeng.

| Setting | Value |
|---|---|
| VOX level | 5 (works) |
| PTT method | None (VOX) |
| Leading noise | Default (1 second) |
| SQL | TODO |
| Roger beep | TODO |

## Connection methods

| Method | Extra hardware | Keys the radio | Desktop and CLI | Android |
|---|---|---|---|---|
| Air gap | None | By hand or VOX | Yes | Yes |
| AIOC | AIOC, USB-C cable | CM108 or serial DTR | Yes | No PTT yet |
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

The [All-In-One-Cable](https://github.com/skuep/AIOC) plugs into a K1 socket
and provides a sound card and PTT over one USB-C cable.

1. With the radio off, push the AIOC fully into the K1 socket.
2. Connect it to the computer with a USB-C cable, then turn on the radio.
3. Select the AIOC as input and output device, at **48000 Hz** (its preferred
   rate).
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
[Contents](#contents), then copy this section and fill it in:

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
- Digirig: [K1 cable wiring](https://forum.digirig.net/t/btech-aprs-k1-audio-cable/2621),
  [cable compatibility](https://digirig.net/product/baofeng-cables/),
  [hardware PTT](https://digirig.net/vhf-uhf-digital-modes-with-budget-hts/)
