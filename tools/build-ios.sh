#!/bin/sh
# Builds the ChatterGram iOS app (Flutter, mobile/) on a Mac with Xcode. The
# version comes from git through tools/version.sh, like the other builds;
# iOS wants a numeric version, so CFBundleShortVersionString is
# "version.sh --number" and the full string (e.g. 0.2.3-dev) is shown in
# About. The C++ modem is built by the Xcode project
# (tools/build-ios-native.sh). See INSTALL.md, "iPhone (build it yourself)".
#
#   tools/build-ios.sh                    # simulator app (no signing needed)
#   tools/build-ios.sh simulator run      # build and run in the booted simulator
#   tools/build-ios.sh device             # unsigned iPhone build, to check it compiles
#   tools/build-ios.sh setup CALL [TEAM]  # write your signing settings (once)
#   tools/build-ios.sh install [DEVICE]   # signed release build onto a USB iPhone
set -e
cd "$(dirname "$0")/.."

local_cfg=mobile/ios/Flutter/Local.xcconfig

version=$(tools/version.sh)
number=$(tools/version.sh --number)
code=$(tools/version.sh --code)
flags="--build-name $number --build-number $code --dart-define=CHATTERGRAM_VERSION=$version"

# The Apple team IDs of the signing certificates in the login keychain. The
# team ID is the certificate subject's OU; Xcode creates the certificate
# (Settings → Accounts → Manage Certificates → + → Apple Development).
teams() {
	security find-certificate -a -c "Apple Development" -p 2>/dev/null |
		awk '/BEGIN CERT/{c=""} {c=c $0 "\n"} /END CERT/{print c | "openssl x509 -noout -subject -nameopt multiline"; close("openssl x509 -noout -subject -nameopt multiline")}' |
		sed -n 's/^ *organizationalUnitName *= *//p' | sort -u
}

# The first iPhone or iPad connected by USB or network (not a simulator).
physical_device() {
	json=$(mktemp)
	xcrun devicectl list devices --json-output "$json" >/dev/null 2>&1 || true
	python3 -I - "$json" <<'EOF'
import json, sys
try:
    devices = json.load(open(sys.argv[1]))["result"]["devices"]
except Exception:
    devices = []
for d in devices:
    p = d.get("properties", {})
    hw, conn = p.get("hardware", {}), p.get("connection", {})
    if hw.get("reality") == "physical" and hw.get("platform") == "iOS" \
            and conn.get("pairingState") == "paired":
        print(d["identifier"])
        break
EOF
	rm -f "$json"
}

case "${1:-simulator}" in
simulator)
	if [ "$2" = run ]; then
		(cd mobile && flutter run -d "$(xcrun simctl list devices booted | sed -n 's/.*(\([0-9A-F-]\{36\}\)) (Booted).*/\1/p' | head -1)" $flags)
	else
		(cd mobile && flutter build ios --simulator --debug $flags)
		echo "Built mobile/build/ios/iphonesimulator/Runner.app"
	fi
	;;
device)
	(cd mobile && flutter build ios --release --no-codesign $flags)
	echo "Built mobile/build/ios/iphoneos/Runner.app (unsigned)"
	;;
setup)
	call=$(echo "${2:-}" | tr '[:lower:]' '[:upper:]' | tr -cd 'A-Z0-9')
	if [ -z "$call" ]; then
		echo "usage: $0 setup CALL [TEAM_ID]" >&2
		exit 2
	fi
	team=${3:-}
	if [ -z "$team" ]; then
		found=$(teams)
		count=$(printf '%s' "$found" | grep -c . || true)
		if [ "$count" -eq 0 ]; then
			echo "No Apple Development certificate found. In Xcode: Settings → Accounts," >&2
			echo "add your Apple ID, then Manage Certificates → + → Apple Development." >&2
			exit 1
		elif [ "$count" -gt 1 ]; then
			echo "Several teams found; run again with the one to use:" >&2
			printf '%s\n' "$found" >&2
			exit 1
		fi
		team=$found
	fi
	# A free (personal team) Apple ID can't use a bundle ID someone else has
	# registered, so each person signs the app under their own.
	bundle="org.chattergram.ChatterGram.$(echo "$call" | tr '[:upper:]' '[:lower:]')"
	cat >"$local_cfg" <<EOF
// Personal iOS signing settings, written by tools/build-ios.sh setup.
// Not committed (mobile/ios/.gitignore). See INSTALL.md, "iPhone".
DEVELOPMENT_TEAM = $team
CHATTERGRAM_BUNDLE_ID = $bundle
EOF
	echo "Wrote $local_cfg: team $team, bundle ID $bundle"
	;;
install)
	if ! grep -q '^DEVELOPMENT_TEAM *= *[A-Z0-9]' "$local_cfg" 2>/dev/null; then
		echo "No signing team set up: run $0 setup CALL first (INSTALL.md, \"iPhone\")." >&2
		exit 1
	fi
	dev=${2:-$(physical_device)}
	if [ -z "$dev" ]; then
		echo "No iPhone found. Connect it by USB, unlock it, tap Trust, and turn on" >&2
		echo "Settings → Privacy & Security → Developer Mode." >&2
		exit 1
	fi
	# Build with the phone connected: Xcode registers it with the team and
	# makes the provisioning profile as part of the build.
	(cd mobile && flutter build ios --release $flags)
	xcrun devicectl device install app --device "$dev" mobile/build/ios/iphoneos/Runner.app
	echo "Installed ChatterGram $version. With a free Apple ID it opens for 7 days;"
	echo "run this again to renew it (settings and log are kept)."
	;;
*)
	echo "usage: $0 [simulator [run] | device | setup CALL [TEAM] | install [DEVICE]]" >&2
	exit 2
	;;
esac
