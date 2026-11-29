#!/bin/sh
# Builds the ChatterGram Android app (Flutter, mobile/) and, with "install",
# puts it on the phone connected over USB (USB debugging on). The version
# comes from git through tools/version.sh, like the desktop app's. See
# README, "Android".
#
#   tools/build-android.sh            # build build-android/ChatterGram-<version>.apk
#   tools/build-android.sh install    # build and install with adb
set -e
cd "$(dirname "$0")/.."
# Android Studio's default SDK folder differs between macOS and Linux.
if [ "$(uname)" = Darwin ]; then
	sdk=$HOME/Library/Android/sdk
else
	sdk=$HOME/Android/Sdk
fi
export ANDROID_HOME=${ANDROID_HOME:-$sdk}

# e.g. 0.1.18 (or 0.1.19-dev with uncommitted changes) and versionCode 10018,
# which grows with every commit.
version=$(tools/version.sh)
code=$(tools/version.sh --code)

(cd mobile && flutter build apk --release --target-platform android-arm64 \
	--build-name "$version" --build-number "$code" --dart-define=CHATTERGRAM_VERSION="$version")

mkdir -p build-android
apk=build-android/ChatterGram-$version.apk
cp mobile/build/app/outputs/flutter-apk/app-release.apk "$apk"
echo "Built $apk"

if [ "$1" = install ]; then
	# -d: the phone on USB, even while an emulator is running.
	"$ANDROID_HOME/platform-tools/adb" -d install -r "$apk"
fi
