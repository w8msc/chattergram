# ChatterGram: notes for Claude Code

Text messages over audio for **amateur radio (ham) only**, over-the-air
compatible with Rattlegram. The README explains features and layout,
BUILD.md building and INSTALL.md installing; this file holds the
conventions to follow on every machine.

## Layout in one breath

- `core/` C++ modem facade (Rattlegram DSP in `dsp/`, copied verbatim), WAV,
  ADIF writer, ham band plans. No Qt.
- `audio/` miniaudio device I/O, `ptt/` serial RTS/DTR and CM108 PTT. No Qt.
- `app/` Qt Widgets desktop app (Linux, macOS), `cli/` `chattergram-cli`.
- `mobile/` Flutter (Dart) Android app. `mobile/native/` is a C interface
  (`chattergram_ffi`) over the same `core/` and `audio/`, used through
  `dart:ffi`. Shared logic (band plans, ADIF records, payload splitting) comes
  from C++ so the desktop and phone can't disagree: add it to `core/` and
  expose it there rather than re-implementing it in Dart.
- `chattergram-fcc-review.md`: the FCC rule review behind the decisions below.

## Build and test

    cmake -S . -B build && cmake --build build -j
    QT_QPA_PLATFORM=offscreen ctest --test-dir build      # desktop, CLI, core
    cmake -S mobile/native -B build-ffi && cmake --build build-ffi -j   # for Dart FFI tests
    (cd mobile && flutter analyze && flutter test)
    tools/build-android.sh [install]                       # APK; install = USB phone
    tools/build-deb.sh                                     # Linux .debs (Docker)
    tools/build-appimage.sh --docker                       # Linux AppImage (Debian 12)
    tools/build-flatpak.sh                                 # Linux Flatpak bundle (Docker)

Releases: `.github/workflows/release.yml`, run by hand from the Actions tab,
asks for the new version and publishes the .deb packages, AppImage, Flatpak, the macOS .dmg (signed ad hoc) and the signed Android APK as a
prerelease tagged `v<version>`. The repo stays
private and no public release is made until the owner says so (the Android
release signing key is undecided). Linux releases publish `.deb`,
AppImage and Flatpak (a bundle on the release; Flathub waits for a public
repo).

All tests must pass and `flutter analyze` must be clean before handing over
a change. Format Dart with `dart format lib test`. Flutter 3.50 moved Material
widgets: import `package:material_ui/material_ui.dart`, not
`package:flutter/material.dart`.

The desktop app must keep building with **Qt 6.4** (Debian 12 / Ubuntu 24.04
packages): guard newer APIs with `QT_VERSION_CHECK`.

## Conventions

- **Version: never edit it by hand; it changes only with a release.** The
  owner picks the version when running the release workflow, which tags the
  commit `v<version>`; `tools/version.sh` reads the latest tag (`0.1.40`
  at the tagged commit, `0.1.40-dev` after it or with uncommitted changes).
  Commits alone never change it. The Android versionCode
  (`tools/version.sh --code`) still counts commits, since phones need it to
  grow with every install. CMake and `tools/build-android.sh` both use it;
  the `version:` in `mobile/pubspec.yaml` is a placeholder. App stores need
  a numeric version: use `tools/version.sh --number` for iOS
  `CFBundleShortVersionString`.
- **Rebuild and reinstall after app changes**, so the person testing runs the
  current build (see "Per machine" below), and say which version is installed.
- **Commit and push only when asked.** Pull before starting work
  (`git pull --rebase`) and push when done: other machines work on this repo.
- **Every change reaches `main` through a pull request**, docs included:
  work on a short branch named for the change (e.g. `qso-grid-from-messages`),
  push it, open a PR, and report when CI (`.github/workflows/ci.yml`, the
  required check `test`) passes. Never push to `main` directly. The owner
  merges; don't merge unless told to. Releases run only from `main`. The
  branch rules are in `.github/ruleset-main.json`; GitHub enforces them
  only once the repo is public (Free plan), applied with
  `gh api -X POST repos/w8msc/chattergram/rulesets --input .github/ruleset-main.json`.
- **App ID: `org.chattergram.ChatterGram` on every platform**; don't change
  it. The owner owns the matching domain, chattergram.org (registered
  2026-12-12), which Flathub verification needs (a token at
  `https://chattergram.org/.well-known/org.flathub.VerifiedApps.txt`).
  Personal iOS builds add a suffix (INSTALL.md, "iPhone").
- **Keep desktop and Android in step.** Station rules, macros (tags and
  defaults), call sign handling and QSO logging behave the same in both.

## Product rules (from the FCC review; don't undo without being asked)

- Ham only. FRS, GMRS and repeater mode (retransmitting others' messages)
  were removed on purpose; don't reintroduce them.
- No anonymous transmissions: transmitting is locked until the call sign is
  set. The grid square is optional (owner's decision, 2026-12-08), but one
  that is set must have at least 4 characters; `chattergram-cli encode`
  and `send` require `-c CALL`. "ANONYMOUS" is not accepted as a call sign.
- Call signs are always upper case as they are typed (desktop
  `force_upper_case`, Dart `callSignFormatters`).
- Only the US (ARRL) band plan is offered; every preset must lie inside a US
  amateur allocation (checked by `band_plan_tests`). IARU Region 1 is shown
  greyed out "(coming later)".
- Open items, deferred by the owner: a notification that spoken (verbal)
  identification is required; band plans for other regions.

## Working from several machines

- One agent per checkout. For parallel work on one machine use separate git
  worktrees.
- Split work by area to avoid conflicts (e.g. the Mac does the iOS port on a
  branch such as `ios`; Linux does desktop and Android) and merge into `main`
  when it works.
- Machine-specific paths and devices belong in that machine's own Claude
  memory, not here.

## Per machine

- **Linux:** the desktop app is installed for the menu with
  `cmake -S . -B build -DCMAKE_INSTALL_PREFIX=$HOME/.local` and
  `cmake --install build` (a leftover root-owned `build/install_manifest.txt`
  makes that end with a harmless error). The Android phone is installed with
  `tools/build-android.sh install`.
- **macOS:** the desktop app builds as `build/app/ChatterGram.app` (Homebrew
  Qt: `-DCMAKE_PREFIX_PATH=$(brew --prefix qt)`). The iOS app (in progress,
  `mobile/ios/`) builds with `tools/build-ios.sh` (BUILD.md, "iOS"); the
  simulator is an iPhone 18 Pro. On iOS the C++ is linked statically into
  the app (`tools/build-ios-native.sh`, run from the Xcode build phase) and
  loaded with `DynamicLibrary.process()`; `AppDelegate.swift` owns the
  AVAudioSession (play and record, measurement mode) and miniaudio is told
  not to change it.
  iOS signing is personal: each person's team and bundle ID go in
  `mobile/ios/Flutter/Local.xcconfig` (`tools/build-ios.sh setup CALL`,
  git-ignored). Never commit a `DEVELOPMENT_TEAM` or a personal bundle ID
  into `project.pbxproj`; if Xcode's Signing tab writes one there, revert it.
