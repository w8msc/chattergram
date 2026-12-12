#!/bin/sh
# Builds the C++ modem and audio (core/, audio/, mobile/native/) for the iOS
# app as one static library, $BUILT_PRODUCTS_DIR/libchattergram_ios.a, which
# the Runner target links with -force_load. Run by the Xcode build phase
# "Build ChatterGram native" (mobile/ios/Runner.xcodeproj), which provides
# PLATFORM_NAME, ARCHS, SDKROOT, IPHONEOS_DEPLOYMENT_TARGET and
# BUILT_PRODUCTS_DIR. The CMake build lives in build-ios/ at the top of the
# repo, so it survives Xcode's "clean".
set -e
: "${PLATFORM_NAME:?run from Xcode (mobile/ios/Runner.xcodeproj)}"
root=$(cd "$(dirname "$0")/.." && pwd)
# Xcode runs scripts with a minimal PATH; CMake usually comes from Homebrew.
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

# Xcode's ARCHS is space separated, CMake wants a list.
archs=$(echo "$ARCHS" | tr ' ' ';')
dir="$root/build-ios/$PLATFORM_NAME-$(echo "$ARCHS" | tr ' ' '-')"

generator="Unix Makefiles"
command -v ninja >/dev/null 2>&1 && generator=Ninja

# Xcode exports variables (e.g. CC, LD, CFLAGS from build settings) that
# would leak into CMake's compiler checks; start from a clean set.
env -i PATH="$PATH" HOME="$HOME" DEVELOPER_DIR="$DEVELOPER_DIR" \
	cmake -S "$root/mobile/native" -B "$dir" -G "$generator" \
	-DCMAKE_SYSTEM_NAME=iOS \
	-DCMAKE_OSX_SYSROOT="$SDKROOT" \
	-DCMAKE_OSX_ARCHITECTURES="$archs" \
	-DCMAKE_OSX_DEPLOYMENT_TARGET="$IPHONEOS_DEPLOYMENT_TARGET" \
	-DCMAKE_BUILD_TYPE=Release >/dev/null
env -i PATH="$PATH" HOME="$HOME" DEVELOPER_DIR="$DEVELOPER_DIR" \
	cmake --build "$dir" --target chattergram_ffi -j "$(sysctl -n hw.ncpu)"

mkdir -p "$BUILT_PRODUCTS_DIR"
out="$BUILT_PRODUCTS_DIR/libchattergram_ios.a"
ZERO_AR_DATE=1 libtool -static -no_warning_for_no_symbols -o "$out.tmp" \
	"$dir/libchattergram_ffi.a" \
	"$dir/chattergram/libchattergram_core.a" \
	"$dir/chattergram/libchattergram_audio.a"
# Replace only when changed, so Xcode doesn't relink for nothing.
if cmp -s "$out.tmp" "$out"; then rm "$out.tmp"; else mv "$out.tmp" "$out"; fi
