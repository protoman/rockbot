#!/usr/bin/env bash
# Compiles and runs the tests of ports/android/touch_controls.* on this machine (needs libsdl2-dev). The pictures go to $OUT (default
# $TMPDIR/rockbot_touch_controls): touch_off.bmp and touch_pressed.bmp (a 2400x1080 screen with the 4:3 game in the middle).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
OUT="${1:-${TMPDIR:-/tmp}/rockbot_touch_controls}"
mkdir -p "$OUT"
g++ -O1 -std=c++11 -Wall -Wextra -DSDL2 -DROCKBOT_TOUCH_TEST -o "$OUT/touch_test" test.cpp ../../ports/android/touch_controls.cpp $(sdl2-config --cflags --libs)
"$OUT/touch_test" "$OUT"
