#!/bin/sh
# Builds, tests and packages the ChatterGram macOS app with Qt inside it:
# build-macos/ChatterGram.app and build-macos/ChatterGram-<version>.dmg.
#
#   tools/build-macos.sh            # build, test and package
#   tools/build-macos.sh install    # ... and copy the app to /Applications
#
# Environment (all optional):
#   QT_DIR                     Qt to use, e.g. ~/Qt/6.8.3/macos (default: Homebrew's).
#                              Homebrew's libraries only run on the macOS version they
#                              were built for; use Qt from qt.io to support older ones.
#   ARCHS                      e.g. "arm64;x86_64" (needs a universal Qt)
#   MACOS_MIN                  oldest macOS our own code targets (default 12.0, the
#                              oldest Qt 6.8 supports); the bundle's real minimum is
#                              the newest of all its parts, Qt included, and is printed
#   CHATTERGRAM_SIGN_IDENTITY  "Developer ID Application: ..." (default: ad-hoc)
#   CHATTERGRAM_NOTARY_PROFILE notarytool keychain profile; needs a Developer ID
set -e
cd "$(dirname "$0")/.."
root=$(pwd)
qt=${QT_DIR:-$(brew --prefix qt)}
identity=${CHATTERGRAM_SIGN_IDENTITY:--}
MACOS_MIN=${MACOS_MIN:-12.0}
version=$(tools/version.sh)
out=$root/build-macos
app=$out/ChatterGram.app
dmg=$out/ChatterGram-$version.dmg

if [ -n "$CHATTERGRAM_NOTARY_PROFILE" ] && [ "$identity" = - ]; then
	echo "Notarizing needs CHATTERGRAM_SIGN_IDENTITY" >&2
	exit 1
fi

cmake -S . -B "$out/cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt" \
	-DCMAKE_OSX_ARCHITECTURES="$ARCHS" -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOS_MIN"
cmake --build "$out/cmake" -j "$(sysctl -n hw.ncpu)"
QT_QPA_PLATFORM=offscreen ctest --test-dir "$out/cmake" --output-on-failure

rm -rf "$app"
cp -R "$out/cmake/app/ChatterGram.app" "$app"

# Only the plugins the app needs: macdeployqt's defaults drag in Qt PDF, QML
# and the virtual keyboard.
plugins=$("$qt/bin/qtpaths" --query QT_INSTALL_PLUGINS)
# position/libqtposition_cl: Core Location, the Mac's own position for <GPS>.
for p in platforms/libqcocoa.dylib styles/libqmacstyle.dylib position/libqtposition_cl.dylib; do
	[ -f "$plugins/$p" ] || continue # Qt built without Positioning
	mkdir -p "$app/Contents/PlugIns/$(dirname $p)"
	cp -L "$plugins/$p" "$app/Contents/PlugIns/$p"
done
chmod -R u+w "$app"
log=$out/macdeployqt.log
set --
for f in "$app"/Contents/PlugIns/*/*.dylib; do
	set -- "$@" -executable="$f"
done
"$qt/bin/macdeployqt" "$app" -no-plugins "$@" >"$log" 2>&1 ||
	{ cat "$log" >&2; exit 1; }
# macdeployqt exits 0 even when it can't find a library.
if grep -q '^ERROR' "$log"; then
	cat "$log" >&2
	exit 1
fi
printf '[Paths]\nPlugins = PlugIns\n' >"$app/Contents/Resources/qt.conf"
chmod -R u+w "$app"

# Every Mach-O file in the bundle.
machos() {
	find "$app/Contents" -type f | while IFS= read -r f; do
		if file -b "$f" | grep -q Mach-O; then echo "$f"; fi
	done
}

# Leave no paths to this machine's Qt: macdeployqt misses some library IDs, and
# absolute rpaths would load Homebrew's copies instead of the bundled ones.
machos | while IFS= read -r f; do
	id=$(otool -D "$f" | sed -n 2p)
	case "$id" in
	/opt/* | /usr/local/* | /Users/*) install_name_tool -id "@rpath/$(basename "$id")" "$f" ;;
	esac
	otool -l "$f" | awk '/LC_RPATH/ { r = 1 } r && $1 == "path" { print $2; r = 0 }' | sort -u |
		while IFS= read -r r; do
			case "$r" in /*) install_name_tool -delete_rpath "$r" "$f" ;; esac
		done
done
install_name_tool -add_rpath @executable_path/../Frameworks \
	"$app/Contents/MacOS/ChatterGram" 2>/dev/null || true # usually there already

if machos | while IFS= read -r f; do
	otool -L "$f" | tail -n +2 | grep -E '^[[:space:]]+(/opt/homebrew|/usr/local|/Users)/' || true
done | grep .; then
	echo "The bundle still refers to libraries outside itself" >&2
	exit 1
fi

# The app runs only where all of its libraries do: say so in Info.plist, so
# an older macOS shows a clear message instead of failing at launch.
minos=$(machos | while IFS= read -r f; do
	vtool -show-build "$f" | awk '$1 == "minos" || $1 == "version" && v { print $2 } /LC_VERSION_MIN/ { v = 1 }'
done | sort -V | tail -1)
plutil -replace LSMinimumSystemVersion -string "$minos" "$app/Contents/Info.plist"

# Sign inside out. The hardened runtime is for Developer ID only: with an
# ad-hoc signature its library validation would refuse the bundled Qt.
sign() {
	if [ "$identity" = - ]; then
		codesign --force --sign - "$1"
	elif [ "$1" = "$app" ]; then
		codesign --force --sign "$identity" --options runtime --timestamp \
			--entitlements app/chattergram.entitlements "$1"
	else
		codesign --force --sign "$identity" --options runtime --timestamp "$1"
	fi
}
find "$app/Contents" -type f -name '*.dylib' | while IFS= read -r f; do sign "$f"; done
for f in "$app"/Contents/Frameworks/*.framework; do sign "$f"; done
sign "$app"
codesign --verify --deep --strict "$app"

stage=$out/dmg
rm -rf "$stage" "$dmg"
mkdir "$stage"
cp -R "$app" "$stage/"
ln -s /Applications "$stage/Applications"
hdiutil create -quiet -volname ChatterGram -srcfolder "$stage" -format UDZO "$dmg"
rm -rf "$stage"
if [ "$identity" != - ]; then
	codesign --force --sign "$identity" --timestamp "$dmg"
fi
if [ -n "$CHATTERGRAM_NOTARY_PROFILE" ]; then
	xcrun notarytool submit "$dmg" --keychain-profile "$CHATTERGRAM_NOTARY_PROFILE" --wait
	xcrun stapler staple "$dmg"
fi

echo "Built $dmg"
echo "Runs on macOS $minos or later ($(lipo -archs "$app/Contents/MacOS/ChatterGram"))"
if [ "$1" = install ]; then
	rm -rf /Applications/ChatterGram.app
	cp -R "$app" /Applications/
	echo "Installed ChatterGram $version in /Applications"
fi
