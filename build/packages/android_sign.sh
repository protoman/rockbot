#!/usr/bin/env bash
# Signs (or re-signs) release APKs with the release keystore and verifies the result.
# Usage: ./android_sign.sh Rockbot1_Android_2.23.000.apk [more.apk ...]
# The keystore is $ANDROID_KEYSTORE (default ~/.android/my-release-key.keystore); the password comes from
# $ANDROID_KEYSTORE_PASS or is asked on the terminal. Existing signatures are removed first and the APK is
# zip-aligned, so it can be used on an APK that was left unsigned by a non-interactive build.
set -euo pipefail
[ $# -gt 0 ] || { sed -n '2,6p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
KEYSTORE="${ANDROID_KEYSTORE:-$HOME/.android/my-release-key.keystore}"
[ -f "$KEYSTORE" ] || { echo "Keystore not found: $KEYSTORE" >&2; exit 1; }
for tool in apksigner zipalign zip; do
    command -v "$tool" > /dev/null || { echo "Missing tool: $tool (Android build-tools in PATH)" >&2; exit 1; }
done
if [ -z "${ANDROID_KEYSTORE_PASS:-}" ]; then
    read -r -s -p "Keystore password: " ANDROID_KEYSTORE_PASS; echo
    export ANDROID_KEYSTORE_PASS
fi
for apk in "$@"; do
    tmp="$(mktemp -d)"
    cp "$apk" "$tmp/in.apk"
    zip -q -d "$tmp/in.apk" 'META-INF/*' 2>/dev/null || true
    zipalign -f 4 "$tmp/in.apk" "$tmp/aligned.apk"
    apksigner sign --ks "$KEYSTORE" --ks-pass env:ANDROID_KEYSTORE_PASS \
        --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true "$tmp/aligned.apk"
    apksigner verify --print-certs "$tmp/aligned.apk" | grep -E "certificate SHA-256" | head -1
    mv -f "$tmp/aligned.apk" "$apk"
    rm -rf "$tmp"
    echo "Signed: $apk"
done
