#!/usr/bin/env bash
# Checks that an Android package (.apk) can be installed. Fails (exit 1, "NOT INSTALLABLE") when it
#   - is not a valid zip, or has no AndroidManifest.xml / classes.dex / libapplication.so,
#   - is not signed, or the signature does not verify (Android refuses an unsigned APK: "the package looks invalid"),
#   - is not signed with the v2 or v3 scheme (Android 11+ refuses a v1-only APK that targets API 30+),
#   - is not zip-aligned,
#   - has another version name than the one expected.
# Usage: ./check_android_apk.sh <file.apk> [--version M.NN.PPP] [--allow-unsigned]
# --allow-unsigned: for a build made with --no-sign: the APK may be unsigned (it prints that it cannot be installed until it is signed
# with ./android_sign.sh), everything else is still checked.
set -uo pipefail

APK="${1:-}"
[ -n "$APK" ] || { sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
shift
VERSION=""; ALLOW_UNSIGNED=false
while [ $# -gt 0 ]; do
    case "$1" in
        --version) VERSION="${2:-}"; shift 2 ;;
        --allow-unsigned) ALLOW_UNSIGNED=true; shift ;;
        *) echo "Usage: $0 <file.apk> [--version M.NN.PPP] [--allow-unsigned]" >&2; exit 1 ;;
    esac
done
NAME="$(basename "$APK")"
fail() { echo "ERROR: $NAME is NOT INSTALLABLE: $1" >&2; exit 1; }

[ -s "$APK" ] || fail "the file is missing or empty"

# apksigner / zipalign / aapt2: from PATH, otherwise from the newest build-tools of the Android SDK (as android_sign.sh does)
if ! command -v apksigner > /dev/null || ! command -v zipalign > /dev/null || ! command -v aapt2 > /dev/null; then
    for sdk in "${ANDROID_HOME:-}" "${ANDROID_BASE:+$ANDROID_BASE/SDK}" /mnt/SamsungEXT4/development/SDK/Android/SDK /mnt/ExtraData/Devel/SDK/Android/SDK; do
        [ -n "$sdk" ] || continue
        bt="$(ls -d "$sdk"/build-tools/*/ 2>/dev/null | sort -V | while read -r d; do [ -x "${d}apksigner" ] && [ -x "${d}zipalign" ] && [ -x "${d}aapt2" ] && echo "${d%/}"; done | tail -1)"
        if [ -n "$bt" ]; then PATH="$bt:$PATH"; break; fi
    done
fi
for tool in apksigner zipalign aapt2 unzip; do
    command -v "$tool" > /dev/null || { echo "ERROR: the check needs $tool (set ANDROID_HOME to the Android SDK folder)" >&2; exit 1; }
done

# 1. a valid zip with what an Android game package needs
unzip -tq "$APK" > /dev/null 2>&1 || fail "not a valid zip file (broken or cut short)"
LIST="$(unzip -Z1 "$APK" 2>/dev/null)"
grep -qx "AndroidManifest.xml" <<< "$LIST" || fail "no AndroidManifest.xml inside"
grep -q "^classes.*\.dex$" <<< "$LIST" || fail "no classes.dex inside"
grep -q "^lib/[^/]*/libapplication\.so$" <<< "$LIST" || fail "no lib/<abi>/libapplication.so inside (the game library)"

# 2. the manifest is readable and has the expected version
BADGING="$(aapt2 dump badging "$APK" 2>&1)" || fail "aapt2 cannot read the manifest: $(head -n 1 <<< "$BADGING")"
PKG_LINE="$(grep -m1 '^package:' <<< "$BADGING")"
[ -n "$PKG_LINE" ] || fail "the manifest has no package"
GOT_VERSION="$(sed -n "s/.*versionName='\([^']*\)'.*/\1/p" <<< "$PKG_LINE")"
if [ -n "$VERSION" ] && [ "$GOT_VERSION" != "$VERSION" ]; then
    fail "the version name is '$GOT_VERSION', expected '$VERSION'"
fi

# 3. zip alignment (Android maps uncompressed files straight from the package)
ALIGN="$(zipalign -c 4 "$APK" 2>&1)" || fail "not zip-aligned (run zipalign -f 4 first): $(tail -n 1 <<< "$ALIGN")"

# 4. the signature
SIGNED=true
VERIFY="$(apksigner verify --verbose "$APK" 2>&1)" || SIGNED=false
if ! $SIGNED; then
    # no signature at all (what --no-sign makes), or one that does not verify
    if $ALLOW_UNSIGNED && grep -qE "Missing META-INF|no signature|No JAR signature|Missing signature" <<< "$VERIFY"; then
        echo "NOTE: $NAME is built (version ${GOT_VERSION:-?}) but UNSIGNED, so Android will refuse to install it (\"the package looks invalid\")." >&2
        echo "      Sign it first: ./android_sign.sh $APK" >&2
        exit 0
    fi
    if grep -qE "Missing META-INF|no signature|No JAR signature|Missing signature" <<< "$VERIFY"; then
        fail "it is not signed (Android refuses an unsigned package: \"the package looks invalid\"). Sign it with ./android_sign.sh $APK"
    fi
    fail "the signature does not verify: $(grep -m1 -E "ERROR|DOES NOT VERIFY" <<< "$VERIFY")"
fi
grep -qE "Verified using v[23](\.[0-9])? scheme.*: true" <<< "$VERIFY" || fail "signed only with the old v1 scheme (Android 11+ needs v2 or v3)"

echo "Android package check ok: $NAME (version ${GOT_VERSION:-?}, signed, zip-aligned)"
