#!/usr/bin/env bash
# Fire TV / Android TV package (Amazon Appstore): Rockbot<N>_FireTV_<version>.apk (SDL2; --sdl1: Rockbot<N>_FireTV_SDL1_<version>.apk)
#
#   ./firetv.sh [1|2|3] [--no-sign] [--sdl1]      (3 = both games; asks which game if omitted)
#
# The Fire TV package is not part of ./android.sh's own output (Google Play APK + bundle + symbols): it has the TV launcher entry, no bundle, no
# symbols and the SDL2 build by default. This script is its entry point. It uses the same build engine as android.sh (Pelya's commandergenius tree,
# NDK, Gradle, signing and the package checks), because both builds share one project folder and must not run at the same time.
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
for arg in "$@"; do
    case "$arg" in
        1|2|3|[Aa][Ll][Ll]|--no-sign|--sdl1) ;;
        *) echo "Usage: ./firetv.sh [1|2|3] [--no-sign] [--sdl1]" >&2; exit 1 ;;
    esac
done
exec "$SCRIPT_DIR/android.sh" "$@" --firetv
