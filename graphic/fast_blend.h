#ifndef FAST_BLEND_H
#define FAST_BLEND_H

// Alpha blend of 16-bit pixels (RGB565 / RGB555 layouts) with a colour key, for software blits.
//
// SDL 1.2's generic path for "colour key + surface alpha" unpacks every channel of every pixel, divides and packs again; on the PS3's
// PPU that made a full-screen translucent foreground cost a good part of a frame. The three channels are blended at once here:
// the pixel is spread to a 32-bit word with a gap between the fields (green moved to the upper half), so that one multiplication
// per source and per destination handles all of them, then it is folded back. Alpha has 5 bits (0..32), the result is floored
// like (s*a + d*(32-a)) >> 5 done per channel. Pure integer code, no SDL types: it can be tested on any machine.

#include <stddef.h>
#include <stdint.h>

namespace fast_blend {

// Mask of the spread layout for a 16-bit pixel format, 0 when the format is not RGB565/RGB555 (red and blue on the sides, green in the
// middle), in which case the caller must use another path.
inline uint32_t spread_mask(uint32_t rmask, uint32_t gmask, uint32_t bmask)
{
    const uint32_t rb = rmask | bmask;
    if ((gmask == 0x07E0 && rb == 0xF81F) || (gmask == 0x03E0 && rb == 0x7C1F)) {
        return (gmask << 16) | rb;
    }
    return 0;
}

// one pixel: a5 in 1..31 (0 = nothing to draw, 32 = plain copy are the caller's business)
inline uint16_t blend_pixel(uint16_t src, uint16_t dst, uint32_t mask, uint32_t a5)
{
    const uint32_t s = ((uint32_t)src | ((uint32_t)src << 16)) & mask;
    const uint32_t d = ((uint32_t)dst | ((uint32_t)dst << 16)) & mask;
    const uint32_t r = ((s * a5 + d * (32 - a5)) >> 5) & mask;
    return (uint16_t)(r | (r >> 16));
}

// a row of 'count' pixels; pixels equal to 'key' are skipped when 'use_key' is true
inline void blend_row(uint16_t *dst, const uint16_t *src, int count, uint32_t mask, uint32_t a5, bool use_key, uint16_t key)
{
    if (use_key) {
        for (int x = 0; x < count; x++) {
            const uint16_t sp = src[x];
            if (sp != key) {
                dst[x] = blend_pixel(sp, dst[x], mask, a5);
            }
        }
    } else {
        for (int x = 0; x < count; x++) {
            dst[x] = blend_pixel(src[x], dst[x], mask, a5);
        }
    }
}

// a row of plain copies with a colour key (alpha 100 %)
inline void copy_row_keyed(uint16_t *dst, const uint16_t *src, int count, bool use_key, uint16_t key)
{
    if (use_key) {
        for (int x = 0; x < count; x++) {
            if (src[x] != key) {
                dst[x] = src[x];
            }
        }
    } else {
        for (int x = 0; x < count; x++) {
            dst[x] = src[x];
        }
    }
}

// ---- 32-bit surfaces (the SDL2 builds: ARGB8888, ABGR8888, ...): four 8-bit lanes --------------------------------------------------
// Every lane is blended on its own, so the order of the channels does not matter. Two multiplications handle two lanes each (the even
// and the odd bytes of the word). 'a' is the surface alpha 1..254; the multiplier a + (a >> 7) goes from 1 to 255 and its complement
// from 255 to 1, so a lane never overflows its 16-bit field. A source pixel counts as opaque (its alpha lane as 255) unless it has a
// per-pixel alpha, in which case SDL2's own rule is followed: srcA = pixelA * a / 255, c = sc*srcA/255 + (255-srcA)*dc/255, and
// dstA = srcA + (255-srcA)*dA/255.

// source pixel with alpha 255 (or without an alpha lane): 's' must already carry 0xFF in its alpha lane
inline uint32_t blend32_opaque_pixel(uint32_t s, uint32_t d, uint32_t a)
{
    const uint32_t m = a + (a >> 7);
    const uint32_t im = 256 - m;
    const uint32_t even = (s & 0x00FF00FFu) * m + (d & 0x00FF00FFu) * im;
    const uint32_t odd = ((s >> 8) & 0x00FF00FFu) * m + ((d >> 8) & 0x00FF00FFu) * im;
    return ((even >> 8) & 0x00FF00FFu) | (odd & 0xFF00FF00u);
}

// any source pixel: amask = alpha lane of the format (0 = none), ashift = its bit position
inline uint32_t blend32_pixel(uint32_t s, uint32_t d, uint32_t a, uint32_t amask, int ashift)
{
    if (amask == 0) {
        return blend32_opaque_pixel(s, d, a);
    }
    const uint32_t pa = (s & amask) >> ashift;
    if (pa == 255) {
        return blend32_opaque_pixel(s, d, a);
    }
    const uint32_t sa = (pa * a) / 255;
    if (sa == 0) {
        return d;
    }
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const uint32_t sc = (s >> shift) & 0xFF;
        const uint32_t dc = (d >> shift) & 0xFF;
        const uint32_t c = (shift == ashift) ? (sa + ((255 - sa) * dc) / 255) : ((sc * sa) / 255 + ((255 - sa) * dc) / 255);
        out |= (c > 255 ? 255 : c) << shift;
    }
    return out;
}

// Per-pixel reference of blend32_row (kept for the tests: blend32_row must give exactly the same words).
inline void blend32_row_reference(uint32_t *dst, const uint32_t *src, int count, uint32_t a, uint32_t amask, int ashift,
                                  uint32_t keep, bool use_key, uint32_t key_rgb)
{
    const uint32_t rgb = ~amask;
    for (int x = 0; x < count; x++) {
        const uint32_t p = src[x];
        if (use_key && (p & rgb) == key_rgb) {
            continue;
        }
        const uint32_t d = dst[x];
        dst[x] = (blend32_pixel(p, d, a, amask, ashift) & ~keep) | (d & keep);
    }
}

// a row of 'count' pixels. keep = bits of the destination word that are not touched (a padding lane of a format without alpha).
// Pixels whose colour (the word without the alpha lane) equals key_rgb are skipped when use_key is true.
// Same result as blend32_row_reference, with the weights worked out once per row, a tight loop that runs over the stretches of key
// pixels (the translucent foregrounds are mostly transparent) and the opaque-source-pixel blend written inline (a callgrind profile of the
// Valkyrie stage had this blit at 43 % of all instructions, about 20 per pixel).
inline void blend32_row(uint32_t *dst, const uint32_t *src, int count, uint32_t a, uint32_t amask, int ashift,
                        uint32_t keep, bool use_key, uint32_t key_rgb)
{
    const uint32_t rgb = ~amask;
    const uint32_t m = a + (a >> 7);
    const uint32_t im = 256 - m;
    const uint32_t take = ~keep;
    int x = 0;
    while (x < count) {
        const uint32_t p = src[x];
        if (use_key && (p & rgb) == key_rgb) {
            do {
                x++;
            } while (x < count && (src[x] & rgb) == key_rgb);
            continue;
        }
        const uint32_t d = dst[x];
        if (amask == 0 || (p & amask) == amask) { // the source pixel is opaque: plain weighted mean of every lane
            const uint32_t even = (p & 0x00FF00FFu) * m + (d & 0x00FF00FFu) * im;
            const uint32_t odd = ((p >> 8) & 0x00FF00FFu) * m + ((d >> 8) & 0x00FF00FFu) * im;
            dst[x] = ((((even >> 8) & 0x00FF00FFu) | (odd & 0xFF00FF00u)) & take) | (d & keep);
        } else {
            dst[x] = (blend32_pixel(p, d, a, amask, ashift) & take) | (d & keep);
        }
        x++;
    }
}

// ---- nearest-neighbour enlargement by a whole factor (the final 320x240 -> 960x720 of the PS3, the PC window scale) ----------------------
// Same result as SDL_SoftStretch / SDL_BlitScaled with nearest neighbour (source pixel = destination pixel / factor), for 16- and 32-bit
// pixels: the first output row of each source row is written pixel by pixel, the other rows of the group are copies of it. Only for a
// destination rectangle that lies inside the destination image (the caller falls back to SDL otherwise).
inline bool scale_nearest_int(const uint8_t *src, int src_pitch, int src_w, int src_h, int bytes_per_pixel,
                              uint8_t *dst, int dst_pitch, int dst_w, int dst_h, int dst_x, int dst_y, int factor)
{
    if (factor < 1 || (bytes_per_pixel != 2 && bytes_per_pixel != 4) || dst_x < 0 || dst_y < 0
        || dst_x + src_w * factor > dst_w || dst_y + src_h * factor > dst_h) {
        return false;
    }
    const size_t row_bytes = (size_t)src_w * factor * bytes_per_pixel;
    for (int y = 0; y < src_h; y++) {
        uint8_t *out = dst + (size_t)(dst_y + y * factor) * dst_pitch + (size_t)dst_x * bytes_per_pixel;
        if (bytes_per_pixel == 2) {
            const uint16_t *in = (const uint16_t *)(src + (size_t)y * src_pitch);
            uint16_t *o = (uint16_t *)out;
            for (int x = 0; x < src_w; x++) {
                const uint16_t p = in[x];
                for (int k = 0; k < factor; k++) {
                    *o++ = p;
                }
            }
        } else {
            const uint32_t *in = (const uint32_t *)(src + (size_t)y * src_pitch);
            uint32_t *o = (uint32_t *)out;
            for (int x = 0; x < src_w; x++) {
                const uint32_t p = in[x];
                for (int k = 0; k < factor; k++) {
                    *o++ = p;
                }
            }
        }
        for (int k = 1; k < factor; k++) {
            uint8_t *copy = out + (size_t)k * dst_pitch;
            for (size_t i = 0; i < row_bytes; i++) {
                copy[i] = out[i];
            }
        }
    }
    return true;
}

// Geometry of SDL_BlitSurface: the part of the source to read (srcrect, or the whole surface), clipped to the source, then to the
// destination's clip rectangle. Returns false when nothing is left to draw. Same rules as SDL 1.2's SDL_UpperBlit.
struct BlitArea {
    int sx, sy;   // first source pixel
    int dx, dy;   // where it goes in the destination
    int w, h;     // size of the area
};

inline bool clip_blit(int src_w, int src_h, bool has_srcrect, int rx, int ry, int rw, int rh,
                      int dst_x, int dst_y, int clip_x, int clip_y, int clip_w, int clip_h, BlitArea &out)
{
    int srcx = 0, srcy = 0, w = src_w, h = src_h;
    if (has_srcrect) {
        srcx = rx; srcy = ry; w = rw; h = rh;
        if (srcx < 0) { w += srcx; dst_x -= srcx; srcx = 0; }
        if (srcy < 0) { h += srcy; dst_y -= srcy; srcy = 0; }
        if (srcx + w > src_w) { w = src_w - srcx; }
        if (srcy + h > src_h) { h = src_h - srcy; }
    }
    int d = clip_x - dst_x;
    if (d > 0) { w -= d; dst_x += d; srcx += d; }
    d = dst_x + w - clip_x - clip_w;
    if (d > 0) { w -= d; }
    d = clip_y - dst_y;
    if (d > 0) { h -= d; dst_y += d; srcy += d; }
    d = dst_y + h - clip_y - clip_h;
    if (d > 0) { h -= d; }
    out.sx = srcx; out.sy = srcy; out.dx = dst_x; out.dy = dst_y; out.w = w; out.h = h;
    return w > 0 && h > 0;
}

} // namespace fast_blend

#endif
