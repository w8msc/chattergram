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
- [iPhone (build it yourself)](#iphone-build-it-yourself)
- [After installing](#after-installing)

**iPhone (iOS):** there is no download yet. Collaborators with a Mac can
build it and install it on their own iPhone with their own Apple ID; see
[iPhone (build it yourself)](#iphone-build-it-yourself). So far it
has only run in the iOS simulator, not on a real iPhone, so reports are
welcome.

**Windows:** not available yet; planned for the future.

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

ChatterGram then appears in the menu under Ham Radio. `apt` also installs
`extra-xdg-menus`, which adds that group to the menu; without it, or on a
desktop that doesn't use it, ChatterGram is listed under Other. To update,
install a newer `.deb` the same way. To remove it:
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

## iPhone (build it yourself)

For collaborators on the repository. There is no iPhone download: you build
the app on your own Mac and put it on your own iPhone, signed with your own
Apple ID. **A free Apple ID is enough**; you don't need the paid Apple
Developer Program. Nothing personal goes into the repository: your
signing settings stay in `mobile/ios/Flutter/Local.xcconfig`, which git
ignores.

You need:

- A **Mac**. This can't be done on Windows or Linux.
- An iPhone with **iOS 15 or newer** and a USB cable that carries data.
- An Apple ID; a free one is enough.
- A GitHub account with access to the repository, which is private: accept
  the invitation GitHub emailed you, or ask the owner for one.
- About an hour the first time, mostly downloads, and plenty of free disk
  space (Xcode and its iOS files take tens of GB).

### With a free Apple ID: what to expect

- **The app stops opening after 7 days.** Plug the phone in and run the
  install command again to renew it; your settings and log are kept.
- At most 3 apps installed this way per phone.
- Only on phones you plug into your Mac; you can't send the app to anyone.

The paid program ($99 a year) makes installs last a year and allows
TestFlight for other testers; the steps below are the same with a paid
team.

### 1. Install the tools (once)

1. Install **Xcode** from the Mac App Store and open it once. Accept the
   license and let it finish installing; if it offers platforms to download,
   include **iOS**.
2. Install **Homebrew** (https://brew.sh), then in Terminal:

       brew install cmake gh
       brew install --cask flutter

   If you already have Flutter, it must be **3.50 or newer**: check with
   `flutter --version`, update with `flutter upgrade`.
3. Point the command line tools at Xcode and get its iOS files:

       sudo xcode-select -s /Applications/Xcode.app
       sudo xcodebuild -license accept
       xcodebuild -runFirstLaunch
       xcodebuild -downloadPlatform iOS

4. Run `flutter doctor`. The **Flutter** and **Xcode** lines should have a
   check mark. Ignore anything about Android or Chrome. If it says CocoaPods
   is missing, you can ignore that too; this app doesn't use it.

### 2. Get the source (once)

The repository is private, so sign in to GitHub first (`gh auth login`:
choose GitHub.com, HTTPS and the web browser):

    gh auth login
    gh repo clone w8msc/chattergram
    cd chattergram

Use the `main` branch, which is what you get. The older `ios` branch has been
merged and is out of date; if you still have it checked out, run
`git switch main` and `git pull`. Don't use GitHub's "Download ZIP": the
version number comes from git. Run all the commands below in this folder.

### 3. Sign in to Xcode and make a certificate (once)

1. Xcode → **Settings → Accounts**, click **+**, choose **Apple ID** and
   sign in.
2. Select your account, click **Manage Certificates**, then **+** →
   **Apple Development**, and close the window.

### 4. Write your signing settings (once)

In the `chattergram` folder, with your own call sign instead of W1AW:

    tools/build-ios.sh setup W1AW

This finds your team ID in the certificate and writes
`mobile/ios/Flutter/Local.xcconfig` with it and a bundle ID of your own,
`org.chattergram.ChatterGram.w1aw`: with a free Apple ID, a bundle ID can
belong to only one person, so everybody signs under their own. If you have
more than one team, the command lists them; run it again with the one to
use, e.g. `tools/build-ios.sh setup W1AW ABCDE12345`. To change anything
later, edit the file or run `setup` again.

### 5. Prepare the iPhone (once)

1. Connect it to the Mac with the cable, unlock it and tap **Trust**.
2. Turn on **Settings → Privacy & Security → Developer Mode** (it appears
   after the phone has been connected to Xcode; if it is missing, open
   Xcode → **Window → Devices and Simulators** with the phone connected).
   The phone restarts; confirm Developer Mode after the restart.

### 6. Build and install

With the phone connected and unlocked, and the Mac online:

    tools/build-ios.sh install

The first build takes a few minutes. If macOS asks whether `codesign` may use
a key in your keychain, enter your Mac password and choose **Always Allow**.
Xcode registers your phone with your Apple ID and makes the signing profile on
the way. If several phones are connected, give the one to use (its identifier
is listed by `xcrun devicectl list devices`):
`tools/build-ios.sh install <identifier>`.

The first time, iOS won't open an app from a new developer: open
**Settings → General → VPN & Device Management**, tap your Apple ID under
Developer App and tap **Trust** (the phone must be online for this). Then
open ChatterGram, accept the operator notice, allow the microphone and set
your call sign.

### 7. Try it and tell us how it went

Nobody has run ChatterGram on a real iPhone yet, so your results matter. Test
with another phone or a computer running ChatterGram, a foot or so apart in a
quiet room: send a few messages each way, some short and some close to 170
bytes (long ones have the least error protection, so they fail first). If you
see "Decoding failed", try another volume; too loud fails as well as too
quiet.

Open an [issue](https://github.com/w8msc/chattergram/issues) with:

- the iPhone model, the iOS version, and the ChatterGram version (⋮ → About)
- whether it installed and opened, and any error message
- whether the iPhone receives, and whether the other device receives it
- how often "Decoding failed" shows, and the volume and distance used

### Updating and renewing

With the phone connected and unlocked:

    git pull
    tools/build-ios.sh install

With a free Apple ID, do this every 7 days. If the app has already stopped
opening, the same commands bring it back. Don't delete the app first: that
erases its settings and log.

### If something goes wrong

- **"No profiles for … were found" or "Failed to register bundle
  identifier":** the bundle ID is taken; set another one in
  `Local.xcconfig` (e.g. add `.2`) and install again.
- **"Maximum number of apps for free development profiles":** delete
  another app you installed this way, or wait for it to expire.
- **"No Apple Development certificate found":** do step 3 again, then
  `setup`.
- **"No signing team set up":** run the `setup` command in step 4 first.
- **"Several teams found":** run `setup` again with the team ID to use, as
  in step 4.
- **"iOS … is not installed", or no matching destination:** the iOS files are
  missing or older than the phone's iOS. Update Xcode, then run
  `xcodebuild -downloadPlatform iOS`.
- **`cmake: command not found`:** `brew install cmake`, then install again.
- **"No iPhone found":** unlock the phone, check the cable and that you
  tapped Trust; `xcrun devicectl list devices` should show it.
- **Developer Mode is missing from Settings:** connect the phone and open
  Xcode's **Devices and Simulators** window once.

Without an iPhone, `tools/build-ios.sh simulator run` runs the app in the
iOS simulator (no Apple ID needed), but the simulator can't show how a real
iPhone's microphone treats the signal.

## After installing

1. **Allow the microphone** when asked (Android, iPhone and macOS). The app listens to the radio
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
