// blend32_row (the optimised row loop) against blend32_row_reference (the per-pixel version): the words must be identical, for
// formats with and without an alpha lane, with and without a colour key, with stretches of key pixels and per-pixel alpha.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdint.h>
#include "../../graphic/fast_blend.h"

static uint32_t seed = 987654321u;
static uint32_t rnd() { seed = seed * 1664525u + 1013904223u; return seed >> 3 ^ seed << 11; }

int main()
{
    struct Layout { uint32_t amask; int ashift; uint32_t keep; };
    const Layout layouts[] = {
        {0xFF000000u, 24, 0},            // ARGB8888
        {0x000000FFu, 0, 0},             // RGBA8888
        {0, 0, 0xFF000000u},             // XRGB8888 (padding lane kept)
        {0, 0, 0x000000FFu},             // RGBX8888
    };
    const uint32_t alphas[] = {1, 63, 77, 127, 128, 191, 200, 254};
    long rows = 0, bad = 0;
    for (size_t li = 0; li < sizeof(layouts) / sizeof(layouts[0]); li++) {
        const Layout &L = layouts[li];
        for (size_t ai = 0; ai < sizeof(alphas) / sizeof(alphas[0]); ai++) {
            for (int use_key = 0; use_key < 2; use_key++) {
                for (int iter = 0; iter < 400; iter++) {
                    const int n = 1 + rnd() % 70;
                    const uint32_t key_rgb = 0x004B7D7Du << 0;
                    uint32_t src[80], d1[80], d2[80];
                    const int mode = rnd() % 3; // 0 = mostly key, 1 = mixed, 2 = no key
                    for (int i = 0; i < n; i++) {
                        uint32_t p = rnd();
                        const uint32_t r = rnd() % 10;
                        if (mode == 0 ? (r < 7) : (mode == 1 ? (r < 3) : false)) {
                            p = key_rgb; // colour of the key ...
                        }
                        if (L.amask != 0) {
                            const uint32_t lane = rnd() % 4 == 0 ? (rnd() & 0xFF) : 0xFF; // ... and mostly opaque, sometimes per-pixel alpha
                            p = (p & ~L.amask) | ((lane << L.ashift) & L.amask);
                        }
                        src[i] = p;
                        d1[i] = d2[i] = rnd();
                    }
                    fast_blend::blend32_row(d1, src, n, alphas[ai], L.amask, L.ashift, L.keep, use_key != 0, key_rgb);
                    fast_blend::blend32_row_reference(d2, src, n, alphas[ai], L.amask, L.ashift, L.keep, use_key != 0, key_rgb);
                    rows++;
                    if (memcmp(d1, d2, n * sizeof(uint32_t)) != 0) {
                        bad++;
                    }
                }
            }
        }
    }
    printf("blend32_row_test: %ld rows, %ld different -> %s\n", rows, bad, bad == 0 ? "ok" : "FAILED");
    return bad == 0 ? 0 : 1;
}
