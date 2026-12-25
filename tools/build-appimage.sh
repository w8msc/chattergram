#!/bin/sh
# Builds the Linux desktop app as an AppImage (one file that runs on most
# distributions, Qt included): build-linux/ChatterGram-<version>-x86_64.AppImage
#
#   tools/build-appimage.sh            build here (needs Qt 6.4+, see BUILD.md)
#   tools/build-appimage.sh --docker   build inside Debian 12 (needs Docker)
#
# Build on the oldest system to support: an AppImage needs a glibc at least
# as new as the one it was built with. Debian 12 (glibc 2.36, Qt 6.4) is
# the oldest the app supports, so releases are built there (also by
# .github/workflows/release.yml). Users of Ubuntu 22.04 and later need
# libfuse2 (libfuse2t64) to run any AppImage. Audio libraries (ALSA, PulseAudio, JACK)
# are not bundled: miniaudio loads the system's own at runtime.
set -e
cd "$(dirname "$0")/.."
src=$(pwd)

if [ "$1" = "--docker" ]; then
	exec docker run --rm -v "$src:/src" -w /src -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
		debian:12 sh -c 'tools/build-appimage.sh --install-deps && tools/build-appimage.sh &&
			chown -R "$HOST_UID:$HOST_GID" build-linux'
fi
if [ "$1" = "--install-deps" ]; then
	apt-get update -qq
	DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
		ca-certificates curl file git cmake make g++ \
		qt6-base-dev qt6-base-dev-tools qt6-qpa-plugins qt6-positioning-dev libqt6positioning6-plugins \
		libgl-dev >/dev/null
	exit 0
fi

# The source tree may belong to another user (a container or CI checkout);
# git refuses to read it then, and tools/version.sh needs git.
git config --global --get-all safe.directory | grep -qx "$src" ||
	git config --global --add safe.directory "$src"
version=$(tools/version.sh)

out=build-linux
rm -rf "$out/AppDir"
mkdir -p "$out/tools"
cmake -S . -B "$out/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$out/build" -j"$(nproc)"
(cd "$out/build" && QT_QPA_PLATFORM=offscreen ctest --output-on-failure)
DESTDIR="$(pwd)/$out/AppDir" cmake --install "$out/build"

# linuxdeploy collects the libraries and Qt plugins and writes the AppImage.
for tool in linuxdeploy/linuxdeploy/linuxdeploy-x86_64.AppImage \
		linuxdeploy/linuxdeploy-plugin-qt/linuxdeploy-plugin-qt-x86_64.AppImage; do
	file=$out/tools/${tool##*/}
	if [ ! -x "$file" ]; then
		repo=${tool%/*}
		curl -fsSL -o "$file" "https://github.com/$repo/releases/download/continuous/${tool##*/}"
		chmod +x "$file"
	fi
done
qmake=$(command -v qmake6 || echo /usr/lib/qt6/bin/qmake)
cd "$out"
# APPIMAGE_EXTRACT_AND_RUN: containers have no FUSE to mount AppImages.
export APPIMAGE_EXTRACT_AND_RUN=1 QMAKE="$qmake" OUTPUT="ChatterGram-$version-x86_64.AppImage"
tools/linuxdeploy-x86_64.AppImage --appdir AppDir \
	--desktop-file AppDir/usr/share/applications/org.chattergram.ChatterGram.desktop \
	--icon-file AppDir/usr/share/icons/hicolor/256x256/apps/org.chattergram.ChatterGram.png \
	--plugin qt
# License files of the bundled libraries: linuxdeploy misses those it finds
# under /lib (Debian registers some there, some under /usr/lib).
for lib in AppDir/usr/lib/*.so*; do
	pkg=$(dpkg-query -S "/usr/lib/x86_64-linux-gnu/${lib##*/}" "/lib/x86_64-linux-gnu/${lib##*/}" 2>/dev/null | head -1 | cut -d: -f1) || true
	[ -n "$pkg" ] && [ -f "/usr/share/doc/$pkg/copyright" ] || continue
	mkdir -p "AppDir/usr/share/doc/$pkg"
	cp "/usr/share/doc/$pkg/copyright" "AppDir/usr/share/doc/$pkg/"
done
tools/linuxdeploy-x86_64.AppImage --appdir AppDir --output appimage
echo "Built $out/ChatterGram-$version-x86_64.AppImage"
