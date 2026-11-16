#!/usr/bin/env bash
# Source code of both games: Rockbot_Source_<version>.tar.gz (one folder, rockbot-<version>/, with every file tracked by git as it is in the working
# tree now: the code, the game data in build/games, the editor, the ports and the docs; no .git, no build trees, no packages).
# Usage: ./source.sh        (not per game: release_all.sh runs it once)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"
source "$SCRIPT_DIR/common.sh"

VERSION="$(get_version)"
sync_version_header
NAME="rockbot-$VERSION"
OUT="$PWD/Rockbot_Source_$VERSION.tar.gz"

cd "$SCRIPT_DIR/../.."
rm -f "$OUT"
# git lists the tracked files (minus the old unpacked package build/packages/RockBot_Android_*); a tracked file that was deleted in the working tree is skipped
git ls-files -z | grep -zv '^build/packages/RockBot_Android_' | tar --null -T - --ignore-failed-read --sort=name --owner=0 --group=0 --numeric-owner \
    --transform "s,^,$NAME/," -czf "$OUT"
echo "Files: $(tar -tzf "$OUT" | grep -vc '/$')"
echo "Package: $OUT"
