# Installing ChatterGram

> ⚠️ **ChatterGram is experimental software.** It is still being developed
> and tested, may have bugs, and may change without notice. It is provided
> as is, without warranty of any kind; use it at your own risk.

ChatterGram is for licensed amateur radio operators. Downloads are on the
[Releases page](https://github.com/w8msc/chattergram/releases). These
instructions are for using the app; to build it yourself, start with "Get the source first" in the
[README](README.md).

- [Android](#android)
- [Linux](#linux)
- [macOS](#macos)
- [After installing](#after-installing)

**Windows and iPhone (iOS):** not available yet; versions for both are
planned for the future.

## Android

You need a phone with **Android 7 or newer** and a 64-bit processor (almost
every phone made since about 2017). ChatterGram is not in the Google Play
Store; you install it straight from GitHub.

### 1. Download

1. On the phone, open the
   [Releases page](https://github.com/w8msc/chattergram/releases) in Chrome.
2. Under the newest release, open **Assets** and tap
   `ChatterGram-<version>.apk`.
3. Chrome may warn that *this type of file can harm your device*. Tap
   **Download anyway**.

### 2. Allow the install

When the download finishes, tap **Open** (or find the file in the **Files** or
**My Files** app, under Downloads).

The first time, Android asks whether to allow installing apps from this
source:

- **Pixel and most phones:** tap **Settings**, turn on **Allow from this
  source**, then go back.
- **Samsung:** tap **Settings**, turn on **Allow permission**, then go back.

Then tap **Install**. You only allow this once for Chrome (or Files); you can
turn it off again afterwards under Settings → Apps → Special app access →
Install unknown apps.

### 3. If Google Play Protect warns you

Play Protect may say the app is from an *unknown developer* or offer to scan
it. Tap **More details** → **Install anyway** (or **Scan app**, then
**Install**). The app does not send any data off the phone: audio is
processed on the phone and never leaves it.

Google is adding developer verification to Android. On phones that have it,
apps from developers who are not registered with Google need a one-time
"advanced" setting before they can be installed, which includes a 24-hour
waiting period. If your phone asks for this, follow its steps once; later
updates install normally.

### 4. Updating

Download the newer APK from the Releases page and install it the same way.
It installs over the old version and keeps your settings and messages.

If Android says *App not installed* or *package conflicts with an existing
package*, the copy on your phone was signed differently (for example, a test
build). Uninstall it first; this deletes its settings and messages.

### 5. Uninstalling

Press and hold the ChatterGram icon → **App info** → **Uninstall**. This
deletes your settings, messages and log; share the ADIF log first (⋮ → Share
ADIF log) if you want to keep it.

## Linux

Three formats are offered for 64-bit PCs (x86_64). Choose one.

### Debian or Ubuntu: `.deb` package (recommended)

Download the package for your system:

| Your system | File |
|---|---|
| Debian 12 (bookworm) | `chattergram_<version>_debian12_amd64.deb` |
| Debian 13 (trixie) | `chattergram_<version>_debian13_amd64.deb` |
| Ubuntu 24.04, Linux Mint 22 | `chattergram_<version>_ubuntu2404_amd64.deb` |

Install it from a terminal (`apt` also installs the Qt libraries it needs):

    sudo apt install ./chattergram_<version>_debian12_amd64.deb

ChatterGram then appears in the menu under Internet (or Ham Radio). To
update, install a newer `.deb` the same way. To remove it:
`sudo apt remove chattergram`.

### Any distribution: AppImage

No install needed:

    chmod +x ChatterGram-<version>-x86_64.AppImage
    ./ChatterGram-<version>-x86_64.AppImage

Some distributions need FUSE 2 for AppImages (`sudo apt install libfuse2t64`
on Ubuntu 24.04, `libfuse2` on Debian 12).

### Any distribution: Flatpak

Flatpak must be installed, with the Flathub repository added
(see <https://flathub.org/setup>). Then:

    flatpak install --user ./ChatterGram-<version>-x86_64.flatpak
    flatpak run org.chattergram.ChatterGram

The first install also downloads the KDE runtime from Flathub. To remove it:
`flatpak uninstall org.chattergram.ChatterGram`.

### Radio interfaces on Linux

To key a radio through a serial port (Digirig, AIOC in serial mode), add
yourself to the `dialout` group and log out and back in:

    sudo usermod -aG dialout $USER

CM108-style PTT (AIOC in its default mode) needs access to the `hidraw`
device; see [RADIOS.md](RADIOS.md).

## macOS

One download, `ChatterGram-<version>.dmg`, runs on Apple Silicon and Intel
Macs with **macOS 12 (Monterey) or newer**.

1. Open the `.dmg` and drag **ChatterGram** onto **Applications**.
2. Open ChatterGram from Applications. The app is not signed by Apple, so
   macOS blocks the first start with a message that it *could not verify*
   the app. Click **Done** (not Move to Trash).
3. Open **System Settings → Privacy & Security**, scroll down to the message
   about ChatterGram and click **Open Anyway**, then confirm with your
   password. After that it opens normally.

To update, drag the newer version onto Applications and replace the old
one; settings are kept. To remove it, drag ChatterGram from Applications
to the Trash.

For radio interfaces, macOS names serial ports `/dev/cu.usbserial-*` (or
`/dev/cu.usbmodem*` for the AIOC); see [RADIOS.md](RADIOS.md).

## After installing

1. **Allow the microphone** when asked (Android and macOS). The app listens to the radio
   through it.
2. **Read the operator notice.** You are responsible for following your
   license's rules; you can reread it later from the Help menu.
3. **Set your call sign** under Settings → Station (desktop: Settings →
   Station & Log). Sending stays locked
   until it is set. The grid square is optional.
4. **Connect a radio.** The simplest way, and the most reliable today, is the
   *air gap*: hold the phone or computer near the radio, so the radio's
   speaker reaches the microphone and the speaker reaches the radio's
   microphone (with VOX or by pressing PTT). Cables such as the AIOC are a work
   in progress. [RADIOS.md](RADIOS.md) has settings for tested radios.

ChatterGram is compatible with Rattlegram, so you can exchange messages with
Rattlegram users.
