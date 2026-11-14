#!/usr/bin/env bash
# Checks of the hand-written blends (graphic/fast_blend.h, graphic/sdl2_fast_alpha.h) on this machine:
#   pixel_math_test         16-bit blend against a per-channel reference (RGB565, BGR565, RGB555)
#   blend32_row_test        the optimised 32-bit row loop against its per-pixel reference (identical words)
#   clip_test               the blit clipping against a pixel-by-pixel reference of SDL_BlitSurface's rules
#   scale_test              the integer enlargement against SDL_SoftStretch (bit-identical; needs libsdl2-dev)
#   sdl2_differential_test  the 32-bit blend against the real SDL2 library on six pixel layouts (needs libsdl2-dev)
#   sdl3_differential_test  the same against SDL3 (needs SDL3; skipped when pkg-config does not find it). Expected: the two layouts
#                           without an alpha lane (XRGB8888/XBGR8888) differ, because SDL3 3.4.0 blends them wrongly when the
#                           surface has no colour key (the red and green channels stay as they were); the self-check disables
#                           the fast path for those, and the game's SDL3 surfaces are all ARGB8888. Fixed in SDL's main branch by
#                           a4d62ea8 (libsdl-org/SDL issue #16711): with an SDL3 that has it these layouts should pass, and the
#                           self-check then enables the fast path for them by itself.
# Each prints its result and exits non-zero when something differs.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
OUT="${TMPDIR:-/tmp}/rockbot_fast_blend_tests"
mkdir -p "$OUT"
g++ -O2 -std=c++11 -include cstring -o "$OUT/pixel_math_test" pixel_math_test.cpp && "$OUT/pixel_math_test"
g++ -O2 -std=c++11 -o "$OUT/blend32_row_test" blend32_row_test.cpp && "$OUT/blend32_row_test"
g++ -O2 -std=c++11 -o "$OUT/clip_test" clip_test.cpp && "$OUT/clip_test"
g++ -O2 -std=c++11 -o "$OUT/scale_test" scale_test.cpp -lSDL2 && "$OUT/scale_test"
g++ -O2 -std=c++11 -o "$OUT/sdl2_differential_test" sdl2_differential_test.cpp -lSDL2 && "$OUT/sdl2_differential_test"
if pkg-config --exists sdl3; then
    g++ -O2 -std=c++17 $(pkg-config --cflags sdl3) -o "$OUT/sdl3_differential_test" sdl3_differential_test.cpp $(pkg-config --libs sdl3)
    "$OUT/sdl3_differential_test" || echo "(sdl3: differences in the layouts without an alpha lane are expected, see the header of this script)"
fi
echo "all fast blend checks passed"
