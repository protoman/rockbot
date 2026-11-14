#!/usr/bin/env bash
# The pow/log cache of the PSP build (ports/psp/psp_libm_cache.h) on this machine:
#   cache_unit_test   cached results against the real pow/log, bit for bit (ordinary, special and colliding arguments)
#   render            every tracker file of the game rendered with and without the cache (LD_PRELOAD of the same code): the samples must be
#                     identical. Needs libxmp (libxmp-dev).
# Usage: run.sh [music folder] [seconds per file]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
MUSIC="${1:-../../build/games/Rockbot2/music}"
SECONDS_PER_FILE="${2:-60}"
OUT="${TMPDIR:-/tmp}/rockbot_libm_cache_tests"
mkdir -p "$OUT"
g++ -O2 -std=c++11 -o "$OUT/cache_unit_test" cache_unit_test.cpp
"$OUT/cache_unit_test"
g++ -O2 -std=c++11 -o "$OUT/render" render.cpp -lxmp
g++ -O2 -std=c++11 -shared -fPIC -o "$OUT/libcache_preload.so" preload.cpp -ldl
bad=0; n=0
for f in "$MUSIC"/*.mod "$MUSIC"/*.s3m "$MUSIC"/*.xm "$MUSIC"/*.it; do
    [ -f "$f" ] || continue
    a=$("$OUT/render" "$f" "$SECONDS_PER_FILE")
    b=$(LD_PRELOAD="$OUT/libcache_preload.so" "$OUT/render" "$f" "$SECONDS_PER_FILE" 2>"$OUT/stats.txt")
    n=$((n + 1))
    if [ "$a" != "$b" ]; then echo "DIFFERENT: $f ($a / $b)"; bad=$((bad + 1)); else echo "same  $(basename "$f")  $(cat "$OUT/stats.txt")"; fi
done
echo "$n files rendered, $bad different"
[ "$bad" -eq 0 ]
