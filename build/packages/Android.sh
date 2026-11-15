#!/usr/bin/env bash
# Android APK. Native build by default (commandergenius/NDK/Gradle on this machine, see
# android_build.sh); set ANDROID_BUILD=docker to use the Docker build (../../build-android.sh).
# Usage: ./Android.sh [1|2|3] [--no-sign] [--firetv]     (3 = both games; asks which game if omitted)
# SDL2 is the default for --firetv; --sdl1 builds Fire TV with SDL 1.2, --sdl2 builds the phone package with SDL2 (no touch controls yet). Native build only.
# --firetv builds the Fire TV (Amazon Appstore) package Rockbot<N>_FireTV_<version>.apk instead (native build only).
# Creates Rockbot<N>_Android_<version>.apk (signed when the keystore password is available,
# see android_build.sh).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"
source "$SCRIPT_DIR/common.sh"

game="" ; extra=() ; kind="Android" ; sdl2_opt=""
for arg in "$@"; do
    case "$arg" in
        1|2|3|[Aa][Ll][Ll]) game="$arg" ;;
        --firetv) kind="FireTV"; extra+=("$arg") ;;
        --sdl2) sdl2_opt=yes; extra+=("$arg") ;;
        --sdl1) sdl2_opt=no; extra+=("$arg") ;;
        *) extra+=("$arg") ;;
    esac
done
choose_game "$game" || exit 1

# same rule as android_build.sh: SDL2 is the default for Fire TV, SDL 1.2 for the phone package
if [ -z "$sdl2_opt" ]; then if [ "$kind" = "FireTV" ]; then sdl2_opt=yes; else sdl2_opt=no; fi; fi
if [ "$kind" = "FireTV" ]; then [ "$sdl2_opt" = yes ] || kind="FireTV_SDL1"; else [ "$sdl2_opt" = yes ] && kind="Android_SDL2"; fi
if [ "${ANDROID_BUILD:-native}" = "docker" ]; then
    [ "$kind" != "Android" ] && { echo "--firetv and --sdl2 need the native build (the Docker image builds the Google Play package with SDL 1.2 only)" >&2; exit 1; }
    ../../build-android.sh "$version_number" release "${extra[@]+"${extra[@]}"}"
else
    ./android_build.sh "$version_number" "${extra[@]+"${extra[@]}"}"
fi
suffix=""
for a in "${extra[@]+"${extra[@]}"}"; do [ "$a" = "--no-sign" ] && suffix="_UNSIGNED"; done   # --no-sign: android_build.sh names the file ..._UNSIGNED.apk
echo "Package: $PWD/Rockbot${version_number}_${kind}_${VERSIONNAME}${suffix}.apk"
