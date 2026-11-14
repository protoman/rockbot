#!/usr/bin/env bash
# Fails (exit 1) when an Android package (.apk or .aab) does not carry the game data.
# The app opens its data zip from the package; without it, it tries to download data_<version>.zip and shows
# "Failed connecting to data_<version>.zip" (the first start just closes).
#
# Usage: check_android_data.sh <package.apk|package.aab> <version name, e.g. 2.23.002> <game 1|2>
#
# Checks: the zip is in the package (assets/ in an APK, base/assets/ in a bundle), it is at least 1 MB, it is a valid zip and it holds
# games/Rockbot<N>/ (so a zip of the other game, or an empty one, is refused too).
set -euo pipefail
PKG="${1:?package (.apk or .aab)}"; VERSION="${2:?version name}"; GAME="${3:?game number (1 or 2)}"
[ -s "$PKG" ] || { echo "ERROR: $PKG does not exist or is empty" >&2; exit 1; }
case "$PKG" in
    *.aab) ENTRY="base/assets/data_${VERSION}.zip" ;;
    *)     ENTRY="assets/data_${VERSION}.zip" ;;
esac
LIST="$(unzip -l "$PKG")"   # into a variable: "unzip | grep -q" under pipefail fails when grep stops reading early
if ! grep -q " ${ENTRY}\$" <<< "$LIST"; then
    echo "ERROR: $(basename "$PKG") does not contain ${ENTRY}: the app would fail with 'Failed connecting to data_${VERSION}.zip'" >&2
    exit 1
fi
TMP="$(mktemp)"; trap 'rm -f "$TMP"' EXIT
unzip -p "$PKG" "$ENTRY" > "$TMP"
SIZE="$(stat -c %s "$TMP")"
if [ "$SIZE" -lt 1000000 ]; then
    echo "ERROR: ${ENTRY} in $(basename "$PKG") is only ${SIZE} bytes: the game data is missing from it" >&2
    exit 1
fi
if ! unzip -tq "$TMP" > /dev/null 2>&1; then
    echo "ERROR: ${ENTRY} in $(basename "$PKG") is not a valid zip file" >&2
    exit 1
fi
INNER="$(unzip -l "$TMP")"
if ! grep -q " games/Rockbot${GAME}/" <<< "$INNER"; then
    echo "ERROR: ${ENTRY} in $(basename "$PKG") has no games/Rockbot${GAME}/ folder" >&2
    exit 1
fi
echo "Game data check ok: $(basename "$PKG") has ${ENTRY} (${SIZE} bytes, games/Rockbot${GAME}/)"
