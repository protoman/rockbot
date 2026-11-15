#!/usr/bin/env bash
# Signs (or re-signs) release APKs and Google Play bundles (.aab, with jarsigner) with the release keystore and verifies the result.
# Usage: ./android_sign.sh Rockbot1_Android_2.23.000.apk [more.apk|more.aab ...]
# The keystore is $ANDROID_KEYSTORE (default ~/.android/my-release-key.keystore); the password comes from
# $ANDROID_KEYSTORE_PASS, KWallet (apk-keystore in the folder Rockbot, see common.sh) or is asked on the terminal. Existing signatures are removed first and the APK is
# zip-aligned, so it can be used on an APK that was left unsigned by a non-interactive build.
set -euo pipefail
[ $# -gt 0 ] || { sed -n '2,6p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
KEYSTORE="${ANDROID_KEYSTORE:-$HOME/.android/my-release-key.keystore}"
[ -f "$KEYSTORE" ] || { echo "Keystore not found: $KEYSTORE" >&2; exit 1; }
# apksigner/zipalign: from PATH, otherwise from the newest build-tools of the Android SDK (same folders as
# android_build.sh; override with ANDROID_BASE or ANDROID_HOME).
if ! command -v apksigner > /dev/null || ! command -v zipalign > /dev/null; then
    bt=""
    for sdk in "${ANDROID_HOME:-}" "${ANDROID_BASE:+$ANDROID_BASE/SDK}" /mnt/SamsungEXT4/development/SDK/Android/SDK /mnt/ExtraData/Devel/SDK/Android/SDK; do
        [ -n "$sdk" ] || continue
        cand="$(ls -d "$sdk"/build-tools/*/ 2>/dev/null | sort -V | while read -r d; do [ -x "${d}apksigner" ] && [ -x "${d}zipalign" ] && echo "${d%/}"; done | tail -1)"
        if [ -n "$cand" ]; then bt="$cand"; break; fi
    done
    [ -n "$bt" ] || { echo "apksigner/zipalign not found in PATH or in the Android SDK (set ANDROID_HOME to the SDK folder)" >&2; exit 1; }
    echo "Using $bt"
    export PATH="$bt:$PATH"
fi
for tool in apksigner zipalign zip java; do
    command -v "$tool" > /dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"
if ! android_keystore_password; then
    read -r -s -p "Keystore password: " ANDROID_KEYSTORE_PASS; echo
    export ANDROID_KEYSTORE_PASS
fi
for apk in "$@"; do
    case "$apk" in
        *.aab)
            sign_aab "$apk" "$KEYSTORE"
            # ..._UNSIGNED.aab (android_build.sh --no-sign) gets its normal name once it is signed
            if [ "${apk%_UNSIGNED.aab}.aab" != "$apk" ]; then mv -f "$apk" "${apk%_UNSIGNED.aab}.aab"; echo "Renamed to ${apk%_UNSIGNED.aab}.aab"; fi
            continue ;;
    esac
    tmp="$(mktemp -d)"
    cp "$apk" "$tmp/in.apk"
    zip -q -d "$tmp/in.apk" 'META-INF/*' 2>/dev/null || true
    zipalign -f 4 "$tmp/in.apk" "$tmp/aligned.apk"
    apksigner sign --ks "$KEYSTORE" --ks-pass env:ANDROID_KEYSTORE_PASS \
        --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true "$tmp/aligned.apk"
    apksigner verify --print-certs "$tmp/aligned.apk" | grep -E "certificate SHA-256" | head -1
    # a file named ..._UNSIGNED.apk (made by android_build.sh --no-sign) gets its normal name once it is signed
    out="${apk%_UNSIGNED.apk}.apk"
    mv -f "$tmp/aligned.apk" "$out"
    [ "$out" = "$apk" ] || rm -f "$apk"
    rm -rf "$tmp"
    echo "Signed: $out"
    "$(dirname "${BASH_SOURCE[0]}")/check_android_apk.sh" "$out" || exit 1
done
