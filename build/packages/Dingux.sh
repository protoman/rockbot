#!/usr/bin/env bash
# Builds the Dingux package (CMake + Buildroot SDK) and zips it.
# Usage: ./Dingux.sh [1|2|3]     (3 = both games; asks which game if omitted)
# SDK location: see ../../build-dingux.sh (env OPEN_DINGUX_SDK).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"
source "$SCRIPT_DIR/common.sh"
choose_game "${1:-}" || exit 1
GAME_DIR=Rockbot$version_number
OUT_ZIP="$PWD/Rockbot${version_number}_Dingux_$VERSIONNAME.zip"

# Produces ../rockbot_dingux.dge
../../build-dingux.sh

rm -rf ./Dingux
mkdir -p "./Dingux/$GAME_DIR/games"

cp ../rockbot_dingux.dge "./Dingux/$GAME_DIR/"
rsync -r --exclude=.svn ../fonts "./Dingux/$GAME_DIR/"
rsync -r --exclude=.svn ../shared "./Dingux/$GAME_DIR/"
rsync -r --exclude=.svn "../games/Rockbot$version_number" "./Dingux/$GAME_DIR/games"

cp "./Dingux/$GAME_DIR/games/Rockbot$version_number/images/icon_32px.png" "./Dingux/$GAME_DIR/rockbot.png"
find "./Dingux/$GAME_DIR" \( -name 'game*.sav' -o -name 'config*.sav' -o -name 'errors.log' \) -delete # errors.log: a log of a run on this PC, not for the device

# Strip the staged copy (the build tree keeps the debug info).
STRIP=$(ls ${OPEN_DINGUX_SDK:-/mnt/ExtraData/Devel/SDK/opendingux}/usr/bin/mipsel-linux-strip 2>/dev/null | head -1 || true)
[ -n "$STRIP" ] && "$STRIP" "./Dingux/$GAME_DIR/rockbot_dingux.dge" || true

# gmenu2x entry: copy it into the card's local/home/.gmenu2x/sections/games/ (the exec path is the one the Dingoo sees: /media/mmcblk0p1/...)
mkdir -p "./Dingux/$GAME_DIR/gmenu2x_link"
printf 'title=Rockbot %s\ndescription=Rockbot %s - Mega Man style platformer\nicon=/media/mmcblk0p1/local/games/Rockbot%s/rockbot.png\nexec=/media/mmcblk0p1/local/games/Rockbot%s/rockbot_dingux.dge\nclock=336\n' "$version_number" "$version_number" "$version_number" "$version_number" > "./Dingux/$GAME_DIR/gmenu2x_link/$GAME_DIR"

rm -f "$OUT_ZIP"
( cd Dingux && zip -qr "$OUT_ZIP" "$GAME_DIR" )
echo "Package: $OUT_ZIP"
