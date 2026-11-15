#include "touch_controls.h"

#ifdef ROCKBOT_TOUCH_CONTROLS

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace touch {

// ---------------------------------------------------------------------------------------------------------------------------------
// layout: the formulas of the SDL 1.2 overlay (Pelya's SDL_touchscreenkeyboard.c defaults for 5 buttons and his default size 1:
// a button is 7/8 of the screen height divided by 3, the D-pad twice that) with the multipliers of android_game_services.cpp.
// ---------------------------------------------------------------------------------------------------------------------------------

static const float SIZE_MULTI[3] = { 1.0f, 1.2f, 1.4f };        // small, medium, big (float, like the SDL 1.2 code: the same truncation)
static const double SPACING_MULTI[4] = { 0.8, 1.0, 1.2, 1.4 }; // the SDL 1.2 code used 0.8 for level 3 too (an oversight)

static Rect shrink(const Rect &s)
{
    // Pelya's buttonDrawSize 2: the drawn button is 2/(2+3) of the touch area, centred
    Rect d;
    d.w = s.w * 2 / 5;
    d.h = s.h * 2 / 5;
    d.x = s.x + s.w / 2 - d.w / 2;
    d.y = s.y + s.h / 2 - d.h / 2;
    return d;
}

Layout compute_layout(int screen_w, int screen_h, int size_level, int spacing_level)
{
    if (size_level < 0 || size_level > 2) {
        size_level = 1;
    }
    if (spacing_level < 0 || spacing_level > 3) {
        spacing_level = 1;
    }
    const float m = SIZE_MULTI[size_level];
    const double sp = SPACING_MULTI[spacing_level];

    const int s = screen_h * 7 / 8 / 3;       // button size before the multiplier
    const int bw = (int)(s * m);
    const int bh = bw;
    const int spacer_w = bw / 5;
    const int spacer_h = bh / 5;
    const int dw = (int)(2 * s * m);

    Layout L;
    for (int i = 0; i < CTRL_COUNT; i++) {
        L.hit[i].x = L.hit[i].y = L.hit[i].w = L.hit[i].h = 0;
    }
    L.hit[CTRL_START] = { -spacer_w, -spacer_h, bw, bh };
    L.hit[CTRL_DPAD] = { -bw / 2, screen_h - dw + spacer_h * 2, dw, dw };
    L.hit[CTRL_R] = { screen_w - bw, -spacer_h, bw, bh };
    L.hit[CTRL_JUMP] = { L.hit[CTRL_R].x, screen_h - bh + spacer_h, bw, bh };
    L.hit[CTRL_ATTACK] = { L.hit[CTRL_JUMP].x - (int)(bw * sp), L.hit[CTRL_JUMP].y, bw, bh };
    L.hit[CTRL_SHIELD] = { L.hit[CTRL_JUMP].x, L.hit[CTRL_JUMP].y - (int)(bh * sp), bw, bh };
    L.hit[CTRL_DASH] = { L.hit[CTRL_ATTACK].x, L.hit[CTRL_SHIELD].y, bw, bh };

    for (int i = 0; i < CTRL_COUNT; i++) {
        L.draw[i] = shrink(L.hit[i]);
    }
    const Rect &d = L.hit[CTRL_DPAD];
    L.dpad_extended = { d.x + d.w / 2 - d.w, d.y + d.h / 2 - d.h, d.w * 2, d.h * 2 };
    return L;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// finger tracking
// ---------------------------------------------------------------------------------------------------------------------------------

controls::controls()
    : _screen_w(1920), _screen_h(1080), _size_level(1), _spacing_level(1), _visible(true),
      _texture_renderer(NULL), _texture_key_w(0), _texture_key_h(0)
{
    for (int i = 0; i < OUT_COUNT; i++) {
        _out[i] = false;
    }
    for (int i = 0; i < CTRL_COUNT; i++) {
        _tex_button[i] = NULL;
    }
    for (int i = 0; i < 4; i++) {
        _tex_dpad_end[i] = NULL;
    }
    relayout();
}

controls::~controls()
{
    free_textures();
}

void controls::relayout()
{
    _layout = compute_layout(_screen_w, _screen_h, _size_level, _spacing_level);
    free_textures();
}

void controls::set_screen(int width, int height)
{
    if (width <= 0 || height <= 0 || (width == _screen_w && height == _screen_h)) {
        return;
    }
    _screen_w = width;
    _screen_h = height;
    relayout();
}

void controls::set_options(int size_level, int spacing_level)
{
    if (size_level == _size_level && spacing_level == _spacing_level) {
        return;
    }
    _size_level = size_level;
    _spacing_level = spacing_level;
    relayout();
}

void controls::set_visible(bool visible)
{
    _visible = visible;
}

Control controls::hit_test(int x, int y) const
{
    for (int c = CTRL_JUMP; c <= CTRL_R; c++) { // buttons first, in Pelya's order (0..5); where they overlap the first one wins
        if (_layout.hit[c].contains(x, y)) {
            return (Control)c;
        }
    }
    if (_layout.hit[CTRL_DPAD].contains(x, y)) {
        return CTRL_DPAD;
    }
    return CTRL_NONE;
}

static Output button_output(Control c)
{
    switch (c) {
    case CTRL_JUMP: return OUT_JUMP;
    case CTRL_ATTACK: return OUT_ATTACK;
    case CTRL_SHIELD: return OUT_SHIELD;
    case CTRL_DASH: return OUT_DASH;
    case CTRL_START: return OUT_START;
    default: return OUT_R;
    }
}

void controls::recompute_outputs()
{
    bool now[OUT_COUNT];
    for (int i = 0; i < OUT_COUNT; i++) {
        now[i] = false;
    }
    for (std::map<SDL_FingerID, Control>::const_iterator it = _fingers.begin(); it != _fingers.end(); ++it) {
        const Control c = it->second;
        if (c == CTRL_NONE) {
            continue;
        }
        if (c != CTRL_DPAD) {
            now[button_output(c)] = true;
            continue;
        }
        const Rect &d = _layout.hit[CTRL_DPAD];
        const SDL_Point p = _positions[it->first];
        const int dx = p.x - (d.x + d.w / 2);
        const int dy = p.y - (d.y + d.h / 2);
        if (std::abs(dx) < d.w / 20 && std::abs(dy) < d.h / 20) {
            continue; // dead zone in the middle
        }
        // 8 directions: a direction is on when the finger is within 67.5 degrees of its axis (tan 22.5 = 0.4142)
        const int ax = std::abs(dx), ay = std::abs(dy);
        if (ax * 1000 >= ay * 414) {
            now[dx < 0 ? OUT_LEFT : OUT_RIGHT] = true;
        }
        if (ay * 1000 >= ax * 414) {
            now[dy < 0 ? OUT_UP : OUT_DOWN] = true;
        }
    }
    for (int i = 0; i < OUT_COUNT; i++) {
        if (now[i] != _out[i]) {
            _out[i] = now[i];
            Change ch = { (Output)i, now[i] };
            _changes.push_back(ch);
        }
    }
}

bool controls::handle_event(const SDL_Event &event)
{
    if (event.type != SDL_FINGERDOWN && event.type != SDL_FINGERMOTION && event.type != SDL_FINGERUP) {
        return false;
    }
    const size_t before = _changes.size();
    const SDL_FingerID id = event.tfinger.fingerId;
    const SDL_Point p = { (int)(event.tfinger.x * _screen_w), (int)(event.tfinger.y * _screen_h) };

    if (event.type == SDL_FINGERUP) {
        _fingers.erase(id);
        _positions.erase(id);
    } else {
        _positions[id] = p;
        std::map<SDL_FingerID, Control>::iterator it = _fingers.find(id);
        if (event.type == SDL_FINGERDOWN || it == _fingers.end()) {
            _fingers[id] = hit_test(p.x, p.y);
        } else if (it->second != CTRL_DPAD) {
            // a finger sliding over the buttons: it holds the one under it (it never slides into the D-pad)
            if (it->second == CTRL_NONE || !_layout.hit[it->second].contains(p.x, p.y)) {
                Control c = hit_test(p.x, p.y);
                it->second = (c == CTRL_DPAD) ? CTRL_NONE : c;
            }
        }
    }
    recompute_outputs();
    return _changes.size() != before;
}

std::vector<Change> controls::take_changes()
{
    std::vector<Change> out;
    out.swap(_changes);
    return out;
}

void controls::release_all()
{
    _fingers.clear();
    _positions.clear();
    recompute_outputs();
}

// ---------------------------------------------------------------------------------------------------------------------------------
// drawing: the shapes are painted into small textures with signed distance functions (no image files)
// ---------------------------------------------------------------------------------------------------------------------------------

namespace {

struct Color { float r, g, b; };

// "source over" of a colour with coverage a on a pixel (straight alpha)
void blend(float px[4], const Color &c, float a)
{
    if (a <= 0.0f) {
        return;
    }
    const float out_a = a + px[3] * (1.0f - a);
    for (int i = 0; i < 3; i++) {
        const float src = (i == 0 ? c.r : (i == 1 ? c.g : c.b));
        px[i] = (src * a + px[i] * px[3] * (1.0f - a)) / out_a;
    }
    px[3] = out_a;
}

float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// coverage of a shape from its signed distance (in the -1..1 square of a texture of n pixels)
float coverage(float d, int n) { return clamp01(0.5f - d * (float)n * 0.5f); }

float dist_segment(float x, float y, float ax, float ay, float bx, float by)
{
    const float vx = bx - ax, vy = by - ay;
    const float wx = x - ax, wy = y - ay;
    const float len2 = vx * vx + vy * vy;
    const float t = len2 > 0.0f ? clamp01((wx * vx + wy * vy) / len2) : 0.0f;
    const float dx = wx - t * vx, dy = wy - t * vy;
    return std::sqrt(dx * dx + dy * dy);
}

float round_box(float x, float y, float hx, float hy, float r)
{
    const float qx = std::fabs(x) - (hx - r), qy = std::fabs(y) - (hy - r);
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

typedef std::array<float, 4> Segment;

// the symbols (strokes in the -1..1 square)
std::vector<Segment> symbol(Control c)
{
    std::vector<Segment> s;
    switch (c) {
    case CTRL_JUMP: // arrow up
        s.push_back({ 0.0f, 0.38f, 0.0f, -0.36f });
        s.push_back({ -0.28f, -0.08f, 0.0f, -0.38f });
        s.push_back({ 0.28f, -0.08f, 0.0f, -0.38f });
        break;
    case CTRL_SHIELD: // shield outline
        s.push_back({ -0.30f, -0.32f, 0.30f, -0.32f });
        s.push_back({ 0.30f, -0.32f, 0.30f, 0.04f });
        s.push_back({ 0.30f, 0.04f, 0.0f, 0.38f });
        s.push_back({ 0.0f, 0.38f, -0.30f, 0.04f });
        s.push_back({ -0.30f, 0.04f, -0.30f, -0.32f });
        break;
    case CTRL_DASH: // two chevrons to the right
        s.push_back({ -0.34f, -0.28f, -0.08f, 0.0f });
        s.push_back({ -0.08f, 0.0f, -0.34f, 0.28f });
        s.push_back({ 0.06f, -0.28f, 0.32f, 0.0f });
        s.push_back({ 0.32f, 0.0f, 0.06f, 0.28f });
        break;
    case CTRL_START: // pause bars
        s.push_back({ -0.16f, -0.30f, -0.16f, 0.30f });
        s.push_back({ 0.16f, -0.30f, 0.16f, 0.30f });
        break;
    case CTRL_R: // the letter R
        s.push_back({ -0.20f, -0.34f, -0.20f, 0.34f });
        s.push_back({ -0.20f, -0.34f, 0.08f, -0.34f });
        s.push_back({ 0.08f, -0.34f, 0.24f, -0.22f });
        s.push_back({ 0.24f, -0.22f, 0.24f, -0.08f });
        s.push_back({ 0.24f, -0.08f, 0.08f, 0.04f });
        s.push_back({ 0.08f, 0.04f, -0.20f, 0.04f });
        s.push_back({ 0.02f, 0.04f, 0.26f, 0.34f });
        break;
    default: // attack: no strokes, a dot is painted
        break;
    }
    return s;
}

Color tint(Control c)
{
    switch (c) {
    case CTRL_JUMP: return { 0.35f, 0.85f, 0.50f };
    case CTRL_ATTACK: return { 0.95f, 0.38f, 0.38f };
    case CTRL_SHIELD: return { 0.40f, 0.60f, 0.98f };
    case CTRL_DASH: return { 0.98f, 0.82f, 0.30f };
    default: return { 0.85f, 0.85f, 0.88f };
    }
}

SDL_Texture *to_texture(SDL_Renderer *renderer, SDL_Surface *surface)
{
    SDL_Texture *t = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (t != NULL) {
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    return t;
}

SDL_Surface *new_surface(int n)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, n, n, 32, SDL_PIXELFORMAT_ARGB8888);
    if (s != NULL) {
        SDL_FillRect(s, NULL, 0);
    }
    return s;
}

void put_pixel(SDL_Surface *s, int x, int y, const float px[4])
{
    const Uint32 a = (Uint32)(clamp01(px[3]) * 255.0f + 0.5f);
    const Uint32 r = (Uint32)(clamp01(px[0]) * 255.0f + 0.5f);
    const Uint32 g = (Uint32)(clamp01(px[1]) * 255.0f + 0.5f);
    const Uint32 b = (Uint32)(clamp01(px[2]) * 255.0f + 0.5f);
    *(Uint32 *)((Uint8 *)s->pixels + y * s->pitch + x * 4) = (a << 24) | (r << 16) | (g << 8) | b;
}

// a round button: tinted disc, white ring, dark symbol
SDL_Texture *paint_button(SDL_Renderer *renderer, Control c, int n)
{
    SDL_Surface *s = new_surface(n);
    if (s == NULL) {
        return NULL;
    }
    const std::vector<Segment> strokes = symbol(c);
    const Color fill = tint(c), white = { 1.0f, 1.0f, 1.0f }, dark = { 0.08f, 0.08f, 0.12f };
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            const float u = ((x + 0.5f) / n) * 2.0f - 1.0f, v = ((y + 0.5f) / n) * 2.0f - 1.0f;
            const float r = std::sqrt(u * u + v * v);
            float px[4] = { 0, 0, 0, 0 };
            blend(px, fill, 0.55f * coverage(r - 0.96f, n));
            blend(px, white, 0.95f * coverage(std::fabs(r - 0.90f) - 0.05f, n));
            float d = 10.0f;
            for (size_t i = 0; i < strokes.size(); i++) {
                d = std::min(d, dist_segment(u, v, strokes[i][0], strokes[i][1], strokes[i][2], strokes[i][3]));
            }
            if (c == CTRL_ATTACK) {
                d = std::min(d, r - 0.20f + 0.07f); // a filled dot (the stroke width is taken off again below)
            }
            if (d < 9.0f) {
                blend(px, dark, 0.92f * coverage(d - 0.07f, n));
            }
            put_pixel(s, x, y, px);
        }
    }
    return to_texture(renderer, s);
}

// the D-pad: a rounded cross with an arrow at each end
SDL_Texture *paint_dpad(SDL_Renderer *renderer, int n)
{
    SDL_Surface *s = new_surface(n);
    if (s == NULL) {
        return NULL;
    }
    const Color white = { 1.0f, 1.0f, 1.0f }, grey = { 0.85f, 0.85f, 0.90f }, dark = { 0.08f, 0.08f, 0.12f };
    std::vector<Segment> arrows;
    arrows.push_back({ -0.13f, -0.66f, 0.0f, -0.80f });
    arrows.push_back({ 0.13f, -0.66f, 0.0f, -0.80f });
    arrows.push_back({ -0.13f, 0.66f, 0.0f, 0.80f });
    arrows.push_back({ 0.13f, 0.66f, 0.0f, 0.80f });
    arrows.push_back({ -0.66f, -0.13f, -0.80f, 0.0f });
    arrows.push_back({ -0.66f, 0.13f, -0.80f, 0.0f });
    arrows.push_back({ 0.66f, -0.13f, 0.80f, 0.0f });
    arrows.push_back({ 0.66f, 0.13f, 0.80f, 0.0f });
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            const float u = ((x + 0.5f) / n) * 2.0f - 1.0f, v = ((y + 0.5f) / n) * 2.0f - 1.0f;
            const float d = std::min(round_box(u, v, 0.96f, 0.32f, 0.14f), round_box(u, v, 0.32f, 0.96f, 0.14f));
            float px[4] = { 0, 0, 0, 0 };
            blend(px, grey, 0.55f * coverage(d, n));
            blend(px, white, 0.95f * coverage(std::fabs(d + 0.03f) - 0.03f, n));
            float a = 10.0f;
            for (size_t i = 0; i < arrows.size(); i++) {
                a = std::min(a, dist_segment(u, v, arrows[i][0], arrows[i][1], arrows[i][2], arrows[i][3]));
            }
            blend(px, dark, 0.85f * coverage(a - 0.045f, n));
            put_pixel(s, x, y, px);
        }
    }
    return to_texture(renderer, s);
}

// the highlight of a pressed D-pad direction
SDL_Texture *paint_dpad_end(SDL_Renderer *renderer, int n)
{
    SDL_Surface *s = new_surface(n);
    if (s == NULL) {
        return NULL;
    }
    const Color white = { 1.0f, 1.0f, 1.0f };
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            const float u = ((x + 0.5f) / n) * 2.0f - 1.0f, v = ((y + 0.5f) / n) * 2.0f - 1.0f;
            float px[4] = { 0, 0, 0, 0 };
            blend(px, white, 0.75f * coverage(std::sqrt(u * u + v * v) - 0.95f, n));
            put_pixel(s, x, y, px);
        }
    }
    return to_texture(renderer, s);
}

} // namespace

void controls::free_textures()
{
    for (int i = 0; i < CTRL_COUNT; i++) {
        if (_tex_button[i] != NULL) {
            SDL_DestroyTexture(_tex_button[i]);
            _tex_button[i] = NULL;
        }
    }
    for (int i = 0; i < 4; i++) {
        if (_tex_dpad_end[i] != NULL) {
            SDL_DestroyTexture(_tex_dpad_end[i]);
            _tex_dpad_end[i] = NULL;
        }
    }
    _texture_renderer = NULL;
}

void controls::draw(SDL_Renderer *renderer)
{
    if (renderer == NULL) {
        return;
    }
    int out_w = 0, out_h = 0;
    SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
    set_screen(out_w, out_h); // the touch areas follow the window

    if (!_visible) {
        return; // hidden controls still work
    }
    if (_texture_renderer != renderer) {
        free_textures();
    }
    if (_tex_button[CTRL_JUMP] == NULL) {
        _texture_renderer = renderer;
        for (int c = CTRL_JUMP; c <= CTRL_R; c++) {
            _tex_button[c] = paint_button(renderer, (Control)c, std::max(_layout.draw[c].w, 8));
        }
        _tex_button[CTRL_DPAD] = paint_dpad(renderer, std::max(_layout.draw[CTRL_DPAD].w, 8));
        for (int i = 0; i < 4; i++) {
            _tex_dpad_end[i] = paint_dpad_end(renderer, std::max(_layout.draw[CTRL_DPAD].w / 3, 8));
        }
    }

    // the game picture is drawn with a logical size (letterboxed): the controls use the whole window
    int lw = 0, lh = 0;
    SDL_RenderGetLogicalSize(renderer, &lw, &lh);
    if (lw != 0 || lh != 0) {
        SDL_RenderSetLogicalSize(renderer, 0, 0);
    }

    for (int c = CTRL_JUMP; c <= CTRL_DPAD; c++) {
        SDL_Texture *t = _tex_button[c];
        if (t == NULL) {
            continue;
        }
        const bool pressed = (c == CTRL_DPAD) ? (_out[OUT_UP] || _out[OUT_DOWN] || _out[OUT_LEFT] || _out[OUT_RIGHT])
                                              : _out[button_output((Control)c)];
        SDL_SetTextureAlphaMod(t, pressed ? 235 : 120);
        const SDL_Rect r = { _layout.draw[c].x, _layout.draw[c].y, _layout.draw[c].w, _layout.draw[c].h };
        SDL_RenderCopy(renderer, t, NULL, &r);
    }
    // pressed D-pad directions
    const Rect &dp = _layout.draw[CTRL_DPAD];
    const int e = std::max(dp.w / 3, 8);
    const int cx = dp.x + dp.w / 2, cy = dp.y + dp.h / 2, off = dp.w * 32 / 100;
    const bool dirs[4] = { _out[OUT_UP], _out[OUT_DOWN], _out[OUT_LEFT], _out[OUT_RIGHT] };
    const int ox[4] = { 0, 0, -off, off }, oy[4] = { -off, off, 0, 0 };
    for (int i = 0; i < 4; i++) {
        if (dirs[i] && _tex_dpad_end[i] != NULL) {
            SDL_SetTextureAlphaMod(_tex_dpad_end[i], 200);
            const SDL_Rect r = { cx + ox[i] - e / 2, cy + oy[i] - e / 2, e, e };
            SDL_RenderCopy(renderer, _tex_dpad_end[i], NULL, &r);
        }
    }

    if (lw != 0 || lh != 0) {
        SDL_RenderSetLogicalSize(renderer, lw, lh);
    }
}

controls &instance()
{
    static controls c;
    return c;
}

} // namespace touch

#endif // ROCKBOT_TOUCH_CONTROLS
