#!/bin/sh
# Prints ChatterGram's version. It changes only when a release is made: a
# release is a git tag v<MAJOR>.<MINOR>.<PATCH>, created by the release
# workflow (.github/workflows/release.yml) with the version the owner chose.
# The single source for CMake (desktop, CLI), the Linux packages and
# tools/build-android.sh (Flutter app). Never edit a version by hand.
#
#   tools/version.sh           0.1.40      at the commit tagged v0.1.40
#                              0.1.40-dev  after it, or with uncommitted changes
#   tools/version.sh --number  0.1.40      (numeric part only, for CMake's project())
#   tools/version.sh --code    10040       (Android versionCode, always increasing)
#
# The Android versionCode must grow with every build a phone installs, also
# between releases, so it counts commits (plus PATCH_OFFSET, which keeps it
# above the codes of earlier builds) and not releases.
set -e
PATCH_OFFSET=10003

cd "$(dirname "$0")/.."
match='v[0-9]*.[0-9]*.[0-9]*'
dirty=
if [ -n "$(git status --porcelain --untracked-files=no 2>/dev/null)" ]; then
	dirty=1
fi

if [ "$1" = "--code" ]; then
	count=$(git rev-list --count HEAD 2>/dev/null || echo 0)
	echo $((count + PATCH_OFFSET + ${dirty:-0}))
	exit 0
fi

# Latest release tag reachable from HEAD; none (no tags, or not a git
# checkout) gives 0.0.0.
tag=$(git describe --tags --abbrev=0 --match "$match" 2>/dev/null || echo v0.0.0)
number=${tag#v}
suffix=-dev
if [ -z "$dirty" ] && git describe --tags --exact-match --match "$match" HEAD >/dev/null 2>&1; then
	suffix=
fi

case "$1" in
	--number) echo "$number" ;;
	*) echo "$number$suffix" ;;
esac
