#!/usr/bin/env bash
# Checks of the hand-written blends (graphic/fast_blend.h, graphic/sdl2_fast_alpha.h) on this machine:
#   pixel_math_test         16-bit blend against a per-channel reference (RGB565, BGR565, RGB555)
#   clip_test               the blit clipping against a pixel-by-pixel reference of SDL_BlitSurface's rules
#   sdl2_differential_test  the 32-bit blend against the real SDL2 library on six pixel layouts (needs libsdl2-dev)
# Each prints its result and exits non-zero when something differs.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
OUT="${TMPDIR:-/tmp}/rockbot_fast_blend_tests"
mkdir -p "$OUT"
g++ -O2 -std=c++11 -include cstring -o "$OUT/pixel_math_test" pixel_math_test.cpp && "$OUT/pixel_math_test"
g++ -O2 -std=c++11 -o "$OUT/clip_test" clip_test.cpp && "$OUT/clip_test"
g++ -O2 -std=c++11 -o "$OUT/sdl2_differential_test" sdl2_differential_test.cpp -lSDL2 && "$OUT/sdl2_differential_test"
echo "all fast blend checks passed"
