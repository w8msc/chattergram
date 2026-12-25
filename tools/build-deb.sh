#!/bin/sh
# Builds Debian packages of the desktop app and CLI into build-deb/:
#   chattergram_<version>_<distro>_amd64.deb
#
#   tools/build-deb.sh                 one package per supported distribution,
#                                      each built inside its own Docker image
#   tools/build-deb.sh debian:12       only that image
#   tools/build-deb.sh --here TAG      build on this machine, name it TAG
#
# A .deb must be built on the distribution it is for: Qt's package names
# changed between Debian 12 and Debian 13 / Ubuntu 24.04 (t64), and
# dpkg-shlibdeps writes the dependencies it finds where it was built.
# Linux Mint 22 uses the Ubuntu 24.04 package.
set -e
cd "$(dirname "$0")/.."
src=$(pwd)
out=build-deb

if [ "$1" = "--here" ]; then
	tag=$2
	# The tree may belong to another user (container); git needs to read it.
	git config --global --get-all safe.directory 2>/dev/null | grep -qx "$src" ||
		git config --global --add safe.directory "$src"
	b=$out/build-$tag
	cmake -S . -B "$b" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
		-DCHATTERGRAM_DEB_SUFFIX="$tag"
	cmake --build "$b" -j"$(nproc)"
	(cd "$b" && QT_QPA_PLATFORM=offscreen ctest --output-on-failure)
	(cd "$b" && cpack -G DEB)
	mv "$b"/chattergram_*.deb "$out/"
	exit 0
fi

images=${*:-debian:12 debian:13 ubuntu:24.04}
mkdir -p "$out"
for image in $images; do
	tag=$(echo "$image" | tr -d ':.')   # debian:12 -> debian12
	echo "=== $image"
	docker run --rm -v "$src:/src" -w /src -e DEBIAN_FRONTEND=noninteractive "$image" sh -c "
		apt-get update -qq &&
		apt-get install -y -qq --no-install-recommends ca-certificates git cmake make g++ \
			dpkg-dev file qt6-base-dev qt6-positioning-dev >/dev/null &&
		tools/build-deb.sh --here $tag; rc=\$?
		chown -R $(id -u):$(id -g) $out; exit \$rc"
done
ls -l "$out"/*.deb
