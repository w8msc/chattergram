#!/bin/sh
# Creates the Android release signing key, keeps a private record of it and
# stores it in the repository's GitHub Actions secrets. Run it once, yourself:
# the passwords are generated here and never printed.
#
#   tools/create-android-key.sh [folder]     default: ~/chattergram-signing
#
# The folder (mode 700) gets:
#   chattergram-release.jks   the key (PKCS12)
#   chattergram-release.txt   every value put into the GitHub secrets (mode 600)
# Copy both into a password safe and keep an offline backup: if the key is
# lost, installed copies of the app can never be updated.
set -eu

dir=${1:-$HOME/chattergram-signing}
repo=w8msc/chattergram
alias=chattergram
keystore=$dir/chattergram-release.jks
record=$dir/chattergram-release.txt

if [ -e "$keystore" ] || [ -e "$record" ]; then
	echo "A key already exists in $dir; not replacing it." >&2
	exit 1
fi
gh auth status >/dev/null 2>&1 || { echo "Log in first: gh auth login" >&2; exit 1; }

umask 077
mkdir -p "$dir"
chmod 700 "$dir"

# PKCS12 keystores use one password for the store and the key.
password=$(openssl rand -base64 33 | tr -d '/+=\n' | cut -c1-32)

keytool -genkeypair -v -storetype PKCS12 -keystore "$keystore" \
	-alias "$alias" -keyalg RSA -keysize 4096 -validity 12000 \
	-storepass "$password" -keypass "$password" \
	-dname "CN=ChatterGram, O=Mike Case" >/dev/null 2>&1

base64 -w0 "$keystore" >"$dir/keystore.b64"
fingerprint=$(keytool -list -v -keystore "$keystore" -storepass "$password" -alias "$alias" |
	sed -n 's/^[[:space:]]*SHA256: //p')

cat >"$record" <<EOF
ChatterGram Android release signing key
Created: $(date -u +%Y-%m-%dT%H:%MZ)
Keystore file: chattergram-release.jks (PKCS12, RSA 4096, valid about 32 years)
Certificate: CN=ChatterGram, O=Mike Case
SHA-256 fingerprint: $fingerprint

GitHub Actions secrets in $repo:
ANDROID_KEY_ALIAS=$alias
ANDROID_KEYSTORE_PASSWORD=$password
ANDROID_KEY_PASSWORD=$password
ANDROID_KEYSTORE_BASE64=(the keystore file in base64, below)

$(cat "$dir/keystore.b64")
EOF
chmod 600 "$record"

printf %s "$alias" | gh secret set ANDROID_KEY_ALIAS -R "$repo"
printf %s "$password" | gh secret set ANDROID_KEYSTORE_PASSWORD -R "$repo"
printf %s "$password" | gh secret set ANDROID_KEY_PASSWORD -R "$repo"
gh secret set ANDROID_KEYSTORE_BASE64 -R "$repo" <"$dir/keystore.b64"
rm -f "$dir/keystore.b64"

echo
echo "Key created and GitHub secrets set."
echo "SHA-256 fingerprint: $fingerprint"
echo "Saved in $dir:"
echo "  $keystore"
echo "  $record"
echo "Copy both into your password safe and an offline backup."
