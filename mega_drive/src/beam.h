// PC TRAJECTORY_LARGE_BEAM (projectilelib.cpp draw): left cap, one 16px middle
// per growth step, right cap. The MD builds it from 32x32 sprites (sheet
// beam_parts, tools/convert_enemies.py), one animation per piece kind.
// Pure layout so tests/host/beam_test.c can check it.
#ifndef BEAM_H
#define BEAM_H

#define BEAM_STEP        16
#define BEAM_MAX_STEPS   20          // PC: finished once status > RES_W/frame_w
#define BEAM_MAX_PIECES  11

enum { BEAM_LEFT = 0,    // [left cap | middle]
       BEAM_RIGHT,       // [middle | right cap]
       BEAM_MID,         // [middle | middle]
       BEAM_CAPS };      // [left cap | right cap] (not grown yet)

// Pieces of a beam `w` pixels wide (32 + 16*n): x offsets from its left edge.
static inline u8 beam_layout(s16 w, s16 *off, u8 *kind)
{
    if (w <= 32) { off[0] = 0; kind[0] = BEAM_CAPS; return 1; }
    u8 n = 0;
    off[n] = 0;      kind[n++] = BEAM_LEFT;
    off[n] = w - 32; kind[n++] = BEAM_RIGHT;
    for (s16 pos = 32; pos < w - 32 && n < BEAM_MAX_PIECES; pos += 32) {
        off[n] = (pos < w - 48) ? pos : w - 48;   // never over a cap
        kind[n++] = BEAM_MID;
    }
    return n;
}

#endif
