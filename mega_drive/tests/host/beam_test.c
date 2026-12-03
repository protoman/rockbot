/* Host test: the LARGE BEAM pieces cover the whole beam with no gap, and no
 * piece paints a middle over a cap (report 2026-12-03: DESTRIN's beam stayed
 * a single 48px blob on the tank). */
#include <genesis.h>
#include <stdio.h>
#include "beam.h"

int main(void)
{
    for (int step = 0; step <= BEAM_MAX_STEPS; step++) {
        const int w = BEAM_STEP * (2 + step);
        s16 off[BEAM_MAX_PIECES];
        u8 kind[BEAM_MAX_PIECES];
        const u8 n = beam_layout((s16)w, off, kind);
        unsigned char cover[400] = {0};      /* 1 middle, 2 left cap, 4 right cap */
        for (u8 i = 0; i < n; i++) {
            const int a = (kind[i] == BEAM_LEFT || kind[i] == BEAM_CAPS) ? 2 : 1;
            const int b = (kind[i] == BEAM_RIGHT || kind[i] == BEAM_CAPS) ? 4 : 1;
            for (int x = 0; x < 32; x++) {
                if (off[i] + x < 0 || off[i] + x >= w) {
                    printf("  FAIL  width %d: piece outside the beam\n", w);
                    return 1;
                }
                cover[off[i] + x] |= (x < 16) ? a : b;
            }
        }
        for (int x = 0; x < w; x++) {
            const int want = (x < 16) ? 2 : (x >= w - 16) ? 4 : 1;
            if (cover[x] != want) {
                printf("  FAIL  width %d: column %d is %d, want %d\n", w, x, cover[x], want);
                return 1;
            }
        }
    }
    printf("  ok    every width 32..%d is caps + middles\n",
           BEAM_STEP * (2 + BEAM_MAX_STEPS));
    return 0;
}
