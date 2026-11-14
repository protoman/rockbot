#ifndef SDL2_FAST_ALPHA_H
#define SDL2_FAST_ALPHA_H

// Faster "colour key + constant alpha" blits between two 32-bit surfaces, for the SDL2 builds on slow CPUs (PSP, Vita).
//
// SDL2 has no special blitter for a surface with a colour key and BLEND + alpha modulation, and it ignores SDL_SetSurfaceRLE for it,
// so such a blit (the translucent foregrounds, the fades, the shadows, ...) runs through SDL_Blit_Slow: every pixel is unpacked into
// four channels, blended with divisions and packed again. fast_blend.h does the same in a few integer operations per pixel (about
// 5 to 7 times faster than SDL2 on an x86 PC; the gap is larger on a CPU without SIMD).
//
// Hardware-safe by construction, since it has to work on devices that cannot be tested here:
//  * it only takes blits it knows exactly: 32-bit surfaces of the same format whose channels are whole bytes, BLEND mode, an alpha
//    modulation between 1 and 254, no colour modulation, no RLE; everything else returns false and goes through SDL as before;
//  * static layers (the translucent foreground clouds, mostly colour key) can be registered by the game: the stretches of visible pixels
//    of every row are worked out once and the blit draws only those, instead of scanning the key pixels again every frame. A layer
//    is only used while its pixels, size, pitch and colour key are the ones it was registered with, and it is dropped when the
//    surface is freed; a surface the game changes afterwards must not be registered (or must be registered again);
//  * the first time a pixel format is seen, a small self-check compares this code with SDL_BlitSurface on synthetic surfaces of that
//    very format (with and without colour key, opaque and translucent source pixels); if they differ by more than a few levels the
//    fast path is switched off for the format and a line is logged.
//
// SDL2_FAST_ALPHA_LOG(fmt, ...) may be defined before including this header to route the messages.

#include <stddef.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <vector>
#include <SDL2/SDL.h>
#include "fast_blend.h"

#ifndef SDL2_FAST_ALPHA_LOG
#define SDL2_FAST_ALPHA_LOG(...) ((void)0)
#endif

namespace sdl2_fast_alpha {

struct FormatInfo {
    Uint32 amask;   // 0 when the format has no alpha lane
    int ashift;     // position of the alpha lane
    Uint32 keep;    // bits that belong to no channel (the padding lane of XRGB8888): left as they are
};

inline bool lane_shift(Uint32 mask, int &shift)
{
    for (int s = 0; s < 32; s += 8) {
        if (mask == (0xFFu << s)) {
            shift = s;
            return true;
        }
    }
    return false;
}

inline bool format_info(const SDL_PixelFormat *f, FormatInfo &out)
{
    if (f == NULL || f->BytesPerPixel != 4 || f->BitsPerPixel != 32) {
        return false;
    }
    int s = 0;
    if (!lane_shift(f->Rmask, s) || !lane_shift(f->Gmask, s) || !lane_shift(f->Bmask, s)) {
        return false;
    }
    out.amask = f->Amask;
    out.ashift = 0;
    if (f->Amask != 0 && !lane_shift(f->Amask, out.ashift)) {
        return false;
    }
    out.keep = ~(f->Rmask | f->Gmask | f->Bmask | f->Amask);
    return true;
}

// ---- static layers: precomputed stretches of visible (non-key) pixels, row by row ---------------------------------------------------
struct Span {
    uint16_t x, n;   // first pixel and length of a run of pixels that are not the colour key
};

struct StaticLayer {
    SDL_Surface *surface;
    const void *pixels;         // what the table was built from: a different buffer, size, pitch or key makes it stale
    int w, h, pitch;
    Uint32 key_rgb;
    std::vector<int> row_first; // h + 1 entries: the spans of row y are spans[row_first[y] .. row_first[y + 1])
    std::vector<Span> spans;
};

enum { MAX_STATIC_LAYERS = 8 };

inline std::vector<StaticLayer> &static_layers()
{
    static std::vector<StaticLayer> layers;
    return layers;
}

inline StaticLayer *find_static_layer(const SDL_Surface *surface)
{
    std::vector<StaticLayer> &layers = static_layers();
    for (size_t i = 0; i < layers.size(); i++) {
        if (layers[i].surface == surface) {
            return &layers[i];
        }
    }
    return NULL;
}

inline void unregister_static(SDL_Surface *surface)
{
    std::vector<StaticLayer> &layers = static_layers();
    for (size_t i = 0; i < layers.size(); i++) {
        if (layers[i].surface == surface) {
            layers.erase(layers.begin() + i);
            return;
        }
    }
}

// the table of a 32-bit surface that has a colour key; 'key_rgb' is the key without its alpha lane
inline void build_spans(const SDL_Surface *surface, Uint32 key_rgb, Uint32 amask, StaticLayer &out)
{
    out.surface = (SDL_Surface *)surface;
    out.pixels = surface->pixels;
    out.w = surface->w;
    out.h = surface->h;
    out.pitch = surface->pitch;
    out.key_rgb = key_rgb;
    out.row_first.assign((size_t)surface->h + 1, 0);
    out.spans.clear();
    const Uint32 rgb = ~amask;
    for (int y = 0; y < surface->h; y++) {
        out.row_first[y] = (int)out.spans.size();
        const Uint32 *row = (const Uint32 *)((const Uint8 *)surface->pixels + (size_t)y * surface->pitch);
        int x = 0;
        while (x < surface->w) {
            while (x < surface->w && (row[x] & rgb) == key_rgb) {
                x++;
            }
            const int start = x;
            while (x < surface->w && (row[x] & rgb) != key_rgb) {
                x++;
            }
            if (x > start) {
                Span sp = {(uint16_t)start, (uint16_t)(x - start)};
                out.spans.push_back(sp);
            }
        }
    }
    out.row_first[surface->h] = (int)out.spans.size();
}

// ROCKBOT_NO_STATIC_LAYERS=1 in the environment (desktop) turns the tables of visible stretches off (blits scan the key pixels as before), to
// compare pictures with and without them (tests/replay/compare_frames.sh)
inline bool static_layers_disabled_by_environment()
{
    static int cached = -1;
    if (cached < 0) {
        const char *v = getenv("ROCKBOT_NO_STATIC_LAYERS");
        cached = (v != NULL && v[0] != 0 && v[0] != '0') ? 1 : 0;
    }
    return cached == 1;
}

// Registers (or refreshes) a surface that the game will not draw on any more. Returns true when a table is in use afterwards.
inline bool register_static(SDL_Surface *surface, bool log_it = true)
{
    FormatInfo info;
    Uint32 key = 0;
    if (static_layers_disabled_by_environment()) {
        unregister_static(surface);
        return false;
    }
    if (surface == NULL || surface->pixels == NULL || surface->w <= 0 || surface->h <= 0 || surface->w > 65535
        || (surface->flags & SDL_RLEACCEL) != 0 || format_info(surface->format, info) == false
        || SDL_GetColorKey(surface, &key) != 0) {
        unregister_static(surface);
        return false;
    }
    const Uint32 key_rgb = key & ~info.amask;
    StaticLayer *known = find_static_layer(surface);
    if (known != NULL) {
        if (known->pixels == surface->pixels && known->w == surface->w && known->h == surface->h && known->pitch == surface->pitch
            && known->key_rgb == key_rgb) {
            return true; // nothing changed since the table was built
        }
        build_spans(surface, key_rgb, info.amask, *known);
        return true;
    }
    std::vector<StaticLayer> &layers = static_layers();
    if (layers.size() >= MAX_STATIC_LAYERS) {
        return false;
    }
    layers.push_back(StaticLayer());
    build_spans(surface, key_rgb, info.amask, layers.back());
    if (log_it) {
        SDL2_FAST_ALPHA_LOG("static layer registered: %dx%d, %u stretches of visible pixels", surface->w, surface->h, (unsigned)layers.back().spans.size());
    }
    return true;
}

// The table of 'src' if it is still valid for the way it is drawn now, else NULL (the caller scans the pixels)
inline const StaticLayer *valid_static_layer(const SDL_Surface *src, bool use_key, Uint32 key_rgb)
{
    if (use_key == false || static_layers().empty()) {
        return NULL;
    }
    const StaticLayer *layer = find_static_layer(src);
    if (layer == NULL || layer->pixels != src->pixels || layer->w != src->w || layer->h != src->h || layer->pitch != src->pitch
        || layer->key_rgb != key_rgb) {
        return NULL;
    }
    return layer;
}

// The blit itself. The caller has checked everything (see try_blit). Returns true when the blit was handled (also when nothing of
// it is visible).
inline bool blit_core(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect, Uint8 alpha, const FormatInfo &info)
{
    fast_blend::BlitArea area;
    if (fast_blend::clip_blit(src->w, src->h, srcrect != NULL, srcrect ? srcrect->x : 0, srcrect ? srcrect->y : 0,
                              srcrect ? srcrect->w : 0, srcrect ? srcrect->h : 0, dstrect->x, dstrect->y,
                              dst->clip_rect.x, dst->clip_rect.y, dst->clip_rect.w, dst->clip_rect.h, area) == false) {
        dstrect->w = 0;
        dstrect->h = 0;
        return true;
    }
    Uint32 key = 0;
    const bool use_key = (SDL_GetColorKey(src, &key) == 0);
    const Uint32 key_rgb = key & ~info.amask;
    const StaticLayer *layer = valid_static_layer(src, use_key, key_rgb);
    for (int y = 0; y < area.h; y++) {
        const Uint32 *s = (const Uint32 *)((const Uint8 *)src->pixels + (size_t)(area.sy + y) * src->pitch) + area.sx;
        Uint32 *d = (Uint32 *)((Uint8 *)dst->pixels + (size_t)(area.dy + y) * dst->pitch) + area.dx;
        if (layer == NULL) {
            fast_blend::blend32_row(d, s, area.w, alpha, info.amask, info.ashift, info.keep, use_key, key_rgb);
            continue;
        }
        // only the visible stretches of this source row, cut to the part of the row that is drawn
        const int last = layer->row_first[area.sy + y + 1];
        for (int i = layer->row_first[area.sy + y]; i < last; i++) {
            int from = layer->spans[i].x - area.sx;
            int to = from + layer->spans[i].n;
            if (from < 0) { from = 0; }
            if (to > area.w) { to = area.w; }
            if (to > from) {
                fast_blend::blend32_row(d + from, s + from, to - from, alpha, info.amask, info.ashift, info.keep, false, key_rgb);
            }
        }
    }
    dstrect->x = (int)area.dx;
    dstrect->y = (int)area.dy;
    dstrect->w = area.w;
    dstrect->h = area.h;
    return true;
}

// the conditions under which this code may replace SDL_BlitSurface (see the header comment)
inline bool eligible(SDL_Surface *src, SDL_Surface *dst, const SDL_Rect *dstrect, Uint8 &alpha, FormatInfo &info)
{
    if (src == NULL || dst == NULL || src == dst || dstrect == NULL || src->pixels == NULL || dst->pixels == NULL) {
        return false;
    }
    if ((src->flags & SDL_RLEACCEL) != 0 || (dst->flags & SDL_RLEACCEL) != 0) {
        return false;
    }
    const SDL_PixelFormat *sf = src->format;
    const SDL_PixelFormat *df = dst->format;
    if (sf->Rmask != df->Rmask || sf->Gmask != df->Gmask || sf->Bmask != df->Bmask || sf->Amask != df->Amask) {
        return false;
    }
    if (format_info(df, info) == false) {
        return false;
    }
    SDL_BlendMode mode = SDL_BLENDMODE_NONE;
    Uint8 r = 255, g = 255, b = 255;
    alpha = 255;
    if (SDL_GetSurfaceBlendMode(src, &mode) != 0 || mode != SDL_BLENDMODE_BLEND
        || SDL_GetSurfaceAlphaMod(src, &alpha) != 0 || alpha == 0 || alpha == 255
        || SDL_GetSurfaceColorMod(src, &r, &g, &b) != 0 || r != 255 || g != 255 || b != 255) {
        return false;
    }
    return true;
}

// Compares blit_core with SDL_BlitSurface on synthetic surfaces of the given format. Called once per format.
inline bool self_check(Uint32 pixel_format)
{
    int mismatches = 0, worst = 0;
    Uint32 seed = 12345u;
    for (int variant = 0; variant < 4 && mismatches == 0; variant++) {
        const bool use_key = (variant & 1) != 0;
        const Uint8 alpha = (variant & 2) ? 200 : 77;
        SDL_Surface *src = SDL_CreateRGBSurfaceWithFormat(0, 19, 11, 32, pixel_format);
        SDL_Surface *ref = SDL_CreateRGBSurfaceWithFormat(0, 23, 17, 32, pixel_format);
        SDL_Surface *mine = SDL_CreateRGBSurfaceWithFormat(0, 23, 17, 32, pixel_format);
        if (src == NULL || ref == NULL || mine == NULL) {
            if (src) SDL_FreeSurface(src);
            if (ref) SDL_FreeSurface(ref);
            if (mine) SDL_FreeSurface(mine);
            return false;
        }
        FormatInfo info;
        if (format_info(src->format, info) == false) {
            SDL_FreeSurface(src); SDL_FreeSurface(ref); SDL_FreeSurface(mine);
            return false;
        }
        const Uint32 key_pixel = SDL_MapRGB(src->format, 255, 0, 255);
        for (int y = 0; y < src->h; y++) {
            for (int x = 0; x < src->w; x++) {
                seed = seed * 1664525u + 1013904223u;
                Uint32 p;
                if ((seed >> 24) % 4 == 0) {
                    p = key_pixel;                                   // a key-coloured pixel
                } else if (info.amask != 0 && (seed >> 20) % 7 == 0) {
                    p = SDL_MapRGBA(src->format, (seed >> 4) & 255, (seed >> 12) & 255, (seed >> 16) & 255, (seed >> 8) & 255); // per-pixel alpha
                } else {
                    p = SDL_MapRGB(src->format, (seed >> 4) & 255, (seed >> 12) & 255, (seed >> 16) & 255);
                }
                ((Uint32 *)((Uint8 *)src->pixels + y * src->pitch))[x] = p;
            }
        }
        for (int y = 0; y < ref->h; y++) {
            for (int x = 0; x < ref->w; x++) {
                seed = seed * 1664525u + 1013904223u;
                const Uint32 p = SDL_MapRGB(ref->format, (seed >> 4) & 255, (seed >> 12) & 255, (seed >> 16) & 255);
                ((Uint32 *)((Uint8 *)ref->pixels + y * ref->pitch))[x] = p;
                ((Uint32 *)((Uint8 *)mine->pixels + y * mine->pitch))[x] = p;
            }
        }
        SDL_SetColorKey(src, use_key ? SDL_TRUE : SDL_FALSE, key_pixel);
        SDL_SetSurfaceBlendMode(src, SDL_BLENDMODE_BLEND);
        SDL_SetSurfaceAlphaMod(src, alpha);
        SDL_Rect r1 = {3, 2, 0, 0}, r2 = {3, 2, 0, 0};
        SDL_BlitSurface(src, NULL, ref, &r1);
        blit_core(src, NULL, mine, &r2, alpha, info);
        if (use_key) { // the table of visible stretches must give exactly the same words as the plain scan (here with a clipped source area)
            SDL_Surface *tab = SDL_CreateRGBSurfaceWithFormat(0, 23, 17, 32, pixel_format);
            SDL_Surface *plain = SDL_CreateRGBSurfaceWithFormat(0, 23, 17, 32, pixel_format);
            if (tab != NULL && plain != NULL) {
                memcpy(plain->pixels, ref->pixels, (size_t)ref->pitch * ref->h); // any equal start will do for both
                memcpy(tab->pixels, plain->pixels, (size_t)plain->pitch * plain->h);
                SDL_Rect area = {2, 1, 14, 8}, t1 = {5, 4, 0, 0}, t2 = {5, 4, 0, 0};
                blit_core(src, &area, plain, &t1, alpha, info);
                register_static(src, false); // refused (ROCKBOT_NO_STATIC_LAYERS set): then this blit is the plain scan again, nothing to compare
                blit_core(src, &area, tab, &t2, alpha, info);
                unregister_static(src);
                if (memcmp(tab->pixels, plain->pixels, (size_t)plain->pitch * plain->h) != 0) {
                    mismatches++;
                }
            } else {
                mismatches++;
            }
            if (tab) SDL_FreeSurface(tab);
            if (plain) SDL_FreeSurface(plain);
        }
        for (int y = 0; y < ref->h; y++) {
            for (int x = 0; x < ref->w; x++) {
                const Uint32 a = ((Uint32 *)((Uint8 *)ref->pixels + y * ref->pitch))[x];
                const Uint32 b = ((Uint32 *)((Uint8 *)mine->pixels + y * mine->pitch))[x];
                for (int shift = 0; shift < 32; shift += 8) {
                    if ((info.keep >> shift & 0xFF) == 0xFF) {
                        continue; // padding lane
                    }
                    const int diff = (int)((a >> shift) & 0xFF) - (int)((b >> shift) & 0xFF);
                    const int ad = diff < 0 ? -diff : diff;
                    if (ad > worst) { worst = ad; }
                    if (ad > 3) { mismatches++; }
                }
            }
        }
        SDL_FreeSurface(src);
        SDL_FreeSurface(ref);
        SDL_FreeSurface(mine);
    }
    SDL2_FAST_ALPHA_LOG("fast alpha blit self-check for pixel format 0x%08X: %s (largest difference to SDL: %d)", (unsigned)pixel_format,
                        mismatches == 0 ? "ok, enabled" : "DIFFERENT FROM SDL, disabled", worst);
    return mismatches == 0;
}

// ROCKBOT_NO_FAST_ALPHA=1 in the environment (desktop) turns the fast path off, to compare speed and pixels with SDL's own blit
inline bool disabled_by_environment()
{
    static int cached = -1;
    if (cached < 0) {
        const char *v = getenv("ROCKBOT_NO_FAST_ALPHA");
        cached = (v != NULL && v[0] != 0 && v[0] != '0') ? 1 : 0;
    }
    return cached == 1;
}

// per format: 0 = not checked yet, 1 = fine, 2 = disabled
inline bool checked_ok(Uint32 pixel_format)
{
    static Uint32 formats[6] = {0, 0, 0, 0, 0, 0};
    static int state[6] = {0, 0, 0, 0, 0, 0};
    if (disabled_by_environment()) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        if (state[i] != 0 && formats[i] == pixel_format) {
            return state[i] == 1;
        }
    }
    for (int i = 0; i < 6; i++) {
        if (state[i] == 0) {
            formats[i] = pixel_format;
            state[i] = self_check(pixel_format) ? 1 : 2;
            return state[i] == 1;
        }
    }
    return false; // more formats than expected: leave it to SDL
}

// Drop-in for SDL_BlitSurface: true = done here, false = the caller must call SDL_BlitSurface.
inline bool try_blit(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
    Uint8 alpha = 255;
    FormatInfo info;
    if (eligible(src, dst, dstrect, alpha, info) == false) {
        return false;
    }
    if (checked_ok(dst->format->format) == false) {
        return false;
    }
    return blit_core(src, srcrect, dst, dstrect, alpha, info);
}

} // namespace sdl2_fast_alpha

#endif
