#!/bin/sh
# Builds the Flatpak bundle of the desktop app and CLI:
#   build-flatpak/ChatterGram-<version>-x86_64.flatpak
# from flatpak/org.chattergram.ChatterGram.yml, inside a Debian 13 Docker
# container (needs Docker; the container runs privileged because
# flatpak-builder sandboxes the build). The KDE runtime and SDK are
# downloaded from Flathub once and kept in the Docker volume
# chattergram-flatpak (docker volume rm chattergram-flatpak frees the space).
#
# Install the bundle with: flatpak install --user ChatterGram-<version>-x86_64.flatpak
set -e
cd "$(dirname "$0")/.."
src=$(pwd)
out=build-flatpak

if [ "$1" = "--inside" ]; then
	git config --global --add safe.directory "$src"
	version=$(tools/version.sh)
	flatpak remote-add --system --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
	flatpak-builder --system --install-deps-from=flathub --force-clean --disable-rofiles-fuse \
		--state-dir="$out/state" --repo="$out/repo" \
		"$out/build" flatpak/org.chattergram.ChatterGram.yml
	flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
		"$out/repo" "$out/ChatterGram-$version-x86_64.flatpak" org.chattergram.ChatterGram
	echo "Built $out/ChatterGram-$version-x86_64.flatpak"
	exit 0
fi

mkdir -p "$out"
docker run --rm --privileged -v chattergram-flatpak:/var/lib/flatpak -v "$src:/src" -w /src -e DEBIAN_FRONTEND=noninteractive debian:13 sh -c "
	apt-get update -qq &&
	apt-get install -y -qq --no-install-recommends ca-certificates git flatpak flatpak-builder elfutils >/dev/null &&
	tools/build-flatpak.sh --inside; rc=\$?
	chown -R $(id -u):$(id -g) $out; exit \$rc"
