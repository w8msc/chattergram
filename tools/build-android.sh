#!/bin/sh
# Builds the ChatterGram Android app (Flutter, mobile/) and, with "install",
# puts it on the phone connected over USB (USB debugging on). The version
# comes from CMakeLists.txt, like the desktop app's. See README, "Android".
#
#   tools/build-android.sh            # build build-android/ChatterGram-<version>.apk
#   tools/build-android.sh install    # build and install with adb
set -e
cd "$(dirname "$0")/.."
export ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk}

version=$(sed -n 's/^project(chattergram VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
# versionCode must grow with every release: 0.1.1 -> 101.
code=$(echo "$version" | awk -F. '{ print $1 * 10000 + $2 * 100 + $3 }')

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
