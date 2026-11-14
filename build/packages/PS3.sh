#!/usr/bin/env bash
# Builds RockBot for the PlayStation 3 (CMake + ps3dev/PSL1GHT) and creates:
#   - Rockbot<N>_PS3_<version>.pkg   installer for a PS3 with custom firmware / HEN
#                                     (copy it to a USB drive: Install Package Files)
# No zip: for RPCS3 use the staged folder res/ps3/PS3_GAME (rpcs3 res/ps3/PS3_GAME/USRDIR/EBOOT.BIN).
# Usage: ./PS3.sh [1|2|3]     (3 = both games; asks which game if omitted)
# PS3DEV selects the SDK (see ../../ports/ps3/build.sh).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"
source "$SCRIPT_DIR/common.sh"
choose_game "${1:-}" || exit 1

OUT_PKG="$PWD/Rockbot${version_number}_PS3_$VERSIONNAME.pkg"

# Compiles, stages res/ps3/PS3_GAME and builds the .pkg
../../ports/ps3/build.sh "$version_number" --pkg

BUILD_DIR="$SCRIPT_DIR/../../res/ps3"
if [ ! -f "$BUILD_DIR/Rockbot${version_number}.pkg" ]; then
    echo "error: the installer was not produced" >&2
    exit 1
fi
cp "$BUILD_DIR/Rockbot${version_number}.pkg" "$OUT_PKG"


echo "Installer: $OUT_PKG"
