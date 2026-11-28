#!/bin/sh
# Prints ChatterGram's version, derived from git so that several machines
# can work on the project without editing (and conflicting on) a version
# number. The single source for CMake (desktop, CLI, Qt-for-Android) and
# tools/build-android.sh (Flutter app).
#
#   tools/version.sh           0.1.18      (or 0.1.19-dev with uncommitted changes)
#   tools/version.sh --number  0.1.18      (numeric part only, for CMake's project())
#   tools/version.sh --code    10018       (Android versionCode, always increasing)
#
# MAJOR.MINOR is set here by hand. PATCH is the number of commits on HEAD plus
# PATCH_OFFSET (which keeps the numbers continuous with the hand-made versions
# up to 0.1.17). Uncommitted changes to tracked files build as the next number
# with "-dev", e.g. work on top of 0.1.18 shows as 0.1.19-dev.
set -e
MAJOR=0
MINOR=1
PATCH_OFFSET=3

cd "$(dirname "$0")/.."
suffix=
if count=$(git rev-list --count HEAD 2>/dev/null); then
	patch=$((count + PATCH_OFFSET))
	if [ -n "$(git status --porcelain --untracked-files=no 2>/dev/null)" ]; then
		patch=$((patch + 1))
		suffix=-dev
	fi
else
	patch=0 # not a git checkout (e.g. a source archive)
fi

case "$1" in
	--number) echo "$MAJOR.$MINOR.$patch" ;;
	--code) echo $((MAJOR * 1000000 + MINOR * 10000 + patch)) ;;
	*) echo "$MAJOR.$MINOR.$patch$suffix" ;;
esac
