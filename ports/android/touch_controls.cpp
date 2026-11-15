#include "touch_controls.h"

#ifdef ROCKBOT_TOUCH_CONTROLS

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <set>
#ifdef ANDROID
#include <android/log.h>
#endif

namespace touch {

// ---------------------------------------------------------------------------------------------------------------------------------
// layout: the formulas of the SDL 1.2 overlay (Pelya's SDL_touchscreenkeyboard.c defaults for 5 buttons and his default size 1:
// a button is 7/8 of the screen height divided by 3, the D-pad twice that) with the multipliers of android_game_services.cpp.
// ---------------------------------------------------------------------------------------------------------------------------------

void log(const char *format, ...)
{
#ifdef ANDROID
    static int lines = 0;
    if (lines >= 400) {
        return;
    }
    lines++;
    va_list args;
    va_start(args, format);
    __android_log_vprint(ANDROID_LOG_INFO, "###TOUCH###", format, args);
    va_end(args);
#else
    (void)format;
#endif
}

void note_event(const SDL_Event &event)
{
    static std::set<Uint32> seen;
    if (seen.insert(event.type).second) {
        log("first SDL event of type 0x%x (%u)", (unsigned)event.type, (unsigned)event.type);
    }
}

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

// the same width, a smaller height (percent of it), centred
static void flatten(Rect *r, int percent)
{
    const int h = r->h * percent / 100;
    r->y += (r->h - h) / 2;
    r->h = h;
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

    const int s = screen_h * 7 / 8 / 3;       // button size before the multiplier (the small size)
    const int step = (int)(s * sp);           // distance between the buttons: from the small size, so a bigger size does not move the buttons apart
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
    L.hit[CTRL_ATTACK] = { L.hit[CTRL_JUMP].x - step, L.hit[CTRL_JUMP].y, bw, bh };
    L.hit[CTRL_SHIELD] = { L.hit[CTRL_JUMP].x, L.hit[CTRL_JUMP].y - step, bw, bh };
    L.hit[CTRL_DASH] = { L.hit[CTRL_ATTACK].x, L.hit[CTRL_SHIELD].y, bw, bh };

    for (int i = 0; i < CTRL_COUNT; i++) {
        L.draw[i] = shrink(L.hit[i]);
    }
    // like the Super Famicom pad: START is a flat pill, R a shoulder button (a rounded bar); A, B, X, Y are round and the D-pad a cross
    flatten(&L.draw[CTRL_START], 45);
    flatten(&L.draw[CTRL_R], 62);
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
    // buttons first; where their touch areas overlap (big size with small spacing) the button whose centre is nearest wins
    Control best = CTRL_NONE;
    long best_distance = 0;
    for (int c = CTRL_JUMP; c <= CTRL_R; c++) {
        const Rect &h = _layout.hit[c];
        if (h.contains(x, y)) {
            const long dx = x - (h.x + h.w / 2), dy = y - (h.y + h.h / 2);
            const long distance = dx * dx + dy * dy;
            if (best == CTRL_NONE || distance < best_distance) {
                best = (Control)c;
                best_distance = distance;
            }
        }
    }
    if (best != CTRL_NONE) {
        return best;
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
            log("button %d %s", i, now[i] ? "pressed" : "released");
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
    if (event.type != SDL_FINGERMOTION) {
        log("finger %s touch=%lld id=%lld x=%.3f y=%.3f -> %d,%d on a window of %dx%d, held before: %d", event.type == SDL_FINGERDOWN ? "DOWN" : "UP",
            (long long)event.tfinger.touchId, (long long)id, event.tfinger.x, event.tfinger.y, p.x, p.y, _screen_w, _screen_h, (int)_fingers.size());
    }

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
// drawing: a Super Famicom pad. The shapes are painted into small textures with signed distance functions (no image files, no border):
// A (red), B (yellow), X (blue) and Y (green) are round buttons with their letter, START a pill with its word, R a shoulder bar, the D-pad a cross.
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

// coverage of a shape from its signed distance in pixels (a pixel wide soft edge)
float coverage(float d) { return clamp01(0.5f - d); }

float dist_segment(float x, float y, float ax, float ay, float bx, float by)
{
    const float vx = bx - ax, vy = by - ay;
    const float wx = x - ax, wy = y - ay;
    const float len2 = vx * vx + vy * vy;
    const float t = len2 > 0.0f ? clamp01((wx * vx + wy * vy) / len2) : 0.0f;
    const float dx = wx - t * vx, dy = wy - t * vy;
    return std::sqrt(dx * dx + dy * dy);
}

// signed distance to a rounded box centred on the origin (half sizes hx, hy, corner radius r)
float round_box(float x, float y, float hx, float hy, float r)
{
    const float qx = std::fabs(x) - (hx - r), qy = std::fabs(y) - (hy - r);
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

typedef std::array<float, 4> Segment;

// the letters (strokes in a box from -0.5 to 0.5 on both axes, y down)
void letter(char c, std::vector<Segment> &out)
{
    switch (c) {
    case 'A':
        out.push_back({ -0.42f, 0.5f, 0.0f, -0.5f });
        out.push_back({ 0.0f, -0.5f, 0.42f, 0.5f });
        out.push_back({ -0.24f, 0.14f, 0.24f, 0.14f });
        break;
    case 'B':
        out.push_back({ -0.35f, -0.5f, -0.35f, 0.5f });
        out.push_back({ -0.35f, -0.5f, 0.15f, -0.5f });
        out.push_back({ 0.15f, -0.5f, 0.36f, -0.34f });
        out.push_back({ 0.36f, -0.34f, 0.36f, -0.14f });
        out.push_back({ 0.36f, -0.14f, 0.15f, 0.0f });
        out.push_back({ 0.15f, 0.0f, -0.35f, 0.0f });
        out.push_back({ 0.15f, 0.0f, 0.4f, 0.15f });
        out.push_back({ 0.4f, 0.15f, 0.4f, 0.36f });
        out.push_back({ 0.4f, 0.36f, 0.15f, 0.5f });
        out.push_back({ 0.15f, 0.5f, -0.35f, 0.5f });
        break;
    case 'X':
        out.push_back({ -0.4f, -0.5f, 0.4f, 0.5f });
        out.push_back({ 0.4f, -0.5f, -0.4f, 0.5f });
        break;
    case 'Y':
        out.push_back({ -0.4f, -0.5f, 0.0f, 0.0f });
        out.push_back({ 0.4f, -0.5f, 0.0f, 0.0f });
        out.push_back({ 0.0f, 0.0f, 0.0f, 0.5f });
        break;
    case 'R':
        out.push_back({ -0.35f, -0.5f, -0.35f, 0.5f });
        out.push_back({ -0.35f, -0.5f, 0.15f, -0.5f });
        out.push_back({ 0.15f, -0.5f, 0.36f, -0.34f });
        out.push_back({ 0.36f, -0.34f, 0.36f, -0.16f });
        out.push_back({ 0.36f, -0.16f, 0.15f, 0.0f });
        out.push_back({ 0.15f, 0.0f, -0.35f, 0.0f });
        out.push_back({ 0.05f, 0.0f, 0.38f, 0.5f });
        break;
    case 'S':
        out.push_back({ 0.38f, -0.32f, 0.2f, -0.5f });
        out.push_back({ 0.2f, -0.5f, -0.2f, -0.5f });
        out.push_back({ -0.2f, -0.5f, -0.4f, -0.3f });
        out.push_back({ -0.4f, -0.3f, -0.3f, -0.08f });
        out.push_back({ -0.3f, -0.08f, 0.3f, 0.08f });
        out.push_back({ 0.3f, 0.08f, 0.4f, 0.3f });
        out.push_back({ 0.4f, 0.3f, 0.2f, 0.5f });
        out.push_back({ 0.2f, 0.5f, -0.2f, 0.5f });
        out.push_back({ -0.2f, 0.5f, -0.38f, 0.32f });
        break;
    case 'T':
        out.push_back({ -0.42f, -0.5f, 0.42f, -0.5f });
        out.push_back({ 0.0f, -0.5f, 0.0f, 0.5f });
        break;
    default:
        break;
    }
}

// a word of height h (pixels) centred at cx, cy
std::vector<Segment> word(const char *text, float cx, float cy, float h)
{
    std::vector<Segment> out;
    const float width = h * 0.78f, advance = h * 0.92f;                     // a letter is a bit narrower than high
    const size_t n = std::strlen(text);
    const float x0 = cx - advance * (float)(n - 1) / 2.0f;
    for (size_t i = 0; i < n; i++) {
        std::vector<Segment> g;
        letter(text[i], g);
        for (size_t k = 0; k < g.size(); k++) {
            out.push_back({ x0 + advance * (float)i + g[k][0] * width, cy + g[k][1] * h, x0 + advance * (float)i + g[k][2] * width, cy + g[k][3] * h });
        }
    }
    return out;
}

Color tint(Control c)
{
    switch (c) {
    case CTRL_JUMP: return { 0.88f, 0.22f, 0.27f };    // A: red
    case CTRL_ATTACK: return { 0.97f, 0.80f, 0.20f };  // B: yellow
    case CTRL_SHIELD: return { 0.25f, 0.42f, 0.92f };  // X: blue
    case CTRL_DASH: return { 0.30f, 0.76f, 0.38f };    // Y: green
    default: return { 0.70f, 0.70f, 0.76f };           // START, R, D-pad: the grey of the pad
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

SDL_Surface *new_surface(int w, int h)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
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

// A, B, X, Y (round), START (pill) and R (rounded bar): a flat colour with its letters in a darker shade of the same colour, no border
SDL_Texture *paint_button(SDL_Renderer *renderer, Control c, int w, int h)
{
    SDL_Surface *s = new_surface(w, h);
    if (s == NULL) {
        return NULL;
    }
    const Color fill = tint(c), ink = { fill.r * 0.35f, fill.g * 0.35f, fill.b * 0.35f };
    const float cx = w / 2.0f, cy = h / 2.0f;
    std::vector<Segment> strokes;
    float letter_h = 0.0f;
    switch (c) {
    case CTRL_JUMP: strokes = word("A", cx, cy, letter_h = h * 0.50f); break;
    case CTRL_ATTACK: strokes = word("B", cx, cy, letter_h = h * 0.50f); break;
    case CTRL_SHIELD: strokes = word("X", cx, cy, letter_h = h * 0.50f); break;
    case CTRL_DASH: strokes = word("Y", cx, cy, letter_h = h * 0.50f); break;
    case CTRL_START: strokes = word("START", cx, cy, letter_h = h * 0.42f); break;
    default: strokes = word("R", cx, cy, letter_h = h * 0.50f); break;
    }
    const float thick = std::max(1.5f, letter_h * 0.14f);
    const bool round_button = (c == CTRL_JUMP || c == CTRL_ATTACK || c == CTRL_SHIELD || c == CTRL_DASH);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const float px_x = x + 0.5f - cx, px_y = y + 0.5f - cy;
            float d;
            if (round_button) {
                d = std::sqrt(px_x * px_x + px_y * px_y) - (std::min(w, h) / 2.0f - 1.0f);
            } else if (c == CTRL_START) {
                d = round_box(px_x, px_y, w / 2.0f - 1.0f, h / 2.0f - 1.0f, h / 2.0f - 1.0f);   // a pill
            } else {
                d = round_box(px_x, px_y, w / 2.0f - 1.0f, h / 2.0f - 1.0f, h * 0.30f);         // R: a rounded bar
            }
            float px[4] = { 0, 0, 0, 0 };
            blend(px, fill, coverage(d));
            float ds = 1000.0f;
            for (size_t i = 0; i < strokes.size(); i++) {
                ds = std::min(ds, dist_segment(x + 0.5f, y + 0.5f, strokes[i][0], strokes[i][1], strokes[i][2], strokes[i][3]));
            }
            blend(px, ink, 0.95f * coverage(ds - thick / 2.0f) * (px[3] > 0.0f ? 1.0f : 0.0f));
            put_pixel(s, x, y, px);
        }
    }
    return to_texture(renderer, s);
}

// How much of the pixel (x, y) the small triangle of a D-pad arm covers (0 up, 1 down, 2 left, 3 right), 4x4 samples. The triangle points to the
// tip of the arm, as on the Super Famicom pad.
float dpad_triangle(int n, int direction, int x, int y)
{
    int inside = 0;
    for (int sy = 0; sy < 4; sy++) {
        for (int sx = 0; sx < 4; sx++) {
            const float u = x + (sx + 0.5f) / 4.0f - n / 2.0f, v = y + (sy + 0.5f) / 4.0f - n / 2.0f;
            float a, b; // a: across the arm, b: along it, negative towards the tip
            switch (direction) {
            case 0: a = u; b = v; break;
            case 1: a = u; b = -v; break;
            case 2: a = v; b = u; break;
            default: a = v; b = -u; break;
            }
            const float tip = -n * 0.40f, base = -n * 0.26f, half_base = n * 0.075f;
            if (b >= tip && b <= base && std::fabs(a) <= half_base * (b - tip) / (base - tip)) {
                inside++;
            }
        }
    }
    return inside / 16.0f;
}

// the D-pad: a plain cross with a round dip in the middle and a small triangle on each arm, like the pad's
SDL_Texture *paint_dpad(SDL_Renderer *renderer, int n)
{
    SDL_Surface *s = new_surface(n, n);
    if (s == NULL) {
        return NULL;
    }
    const Color grey = tint(CTRL_DPAD), darker = { grey.r * 0.75f, grey.g * 0.75f, grey.b * 0.75f };
    const float half = n / 2.0f, arm = n * 0.17f, corner = n * 0.05f;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            const float u = x + 0.5f - half, v = y + 0.5f - half;
            const float d = std::min(round_box(u, v, half - 1.0f, arm, corner), round_box(u, v, arm, half - 1.0f, corner));
            float px[4] = { 0, 0, 0, 0 };
            blend(px, grey, coverage(d));
            blend(px, darker, 0.9f * coverage(std::sqrt(u * u + v * v) - n * 0.11f) * (px[3] > 0.0f ? 1.0f : 0.0f));
            for (int i = 0; i < 4; i++) {
                blend(px, darker, 0.9f * dpad_triangle(n, i, x, y));
            }
            put_pixel(s, x, y, px);
        }
    }
    return to_texture(renderer, s);
}

// the highlight of a pressed D-pad direction (0 up, 1 down, 2 left, 3 right): that arm of the cross in light colour, from its tip to the middle
// square of the cross (which stays as it is, so two arms do not overlap); same size as the D-pad, so it is drawn over it
SDL_Texture *paint_dpad_arm(SDL_Renderer *renderer, int n, int direction)
{
    SDL_Surface *s = new_surface(n, n);
    if (s == NULL) {
        return NULL;
    }
    const Color white = { 1.0f, 1.0f, 1.0f };
    const float half = n / 2.0f, arm = n * 0.17f, corner = n * 0.05f;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            const float u = x + 0.5f - half, v = y + 0.5f - half;
            float d;
            switch (direction) {
            case 0: d = std::max(round_box(u, v, arm, half - 1.0f, corner), v + arm); break;    // up: not the middle square
            case 1: d = std::max(round_box(u, v, arm, half - 1.0f, corner), arm - v); break;   // down
            case 2: d = std::max(round_box(u, v, half - 1.0f, arm, corner), u + arm); break;    // left
            default: d = std::max(round_box(u, v, half - 1.0f, arm, corner), arm - u); break;  // right
            }
            float px[4] = { 0, 0, 0, 0 };
            blend(px, white, 0.55f * coverage(d) * (1.0f - dpad_triangle(n, direction, x, y))); // the triangle stays visible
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
    static int last_w = 0, last_h = 0;
    if (out_w != last_w || out_h != last_h) {
        last_w = out_w;
        last_h = out_h;
        log("draw: window %dx%d, visible %d, jump touch area %d,%d %dx%d, D-pad %d,%d %dx%d", out_w, out_h, (int)_visible, _layout.hit[CTRL_JUMP].x,
            _layout.hit[CTRL_JUMP].y, _layout.hit[CTRL_JUMP].w, _layout.hit[CTRL_JUMP].h, _layout.hit[CTRL_DPAD].x, _layout.hit[CTRL_DPAD].y,
            _layout.hit[CTRL_DPAD].w, _layout.hit[CTRL_DPAD].h);
    }

    if (!_visible) {
        return; // hidden controls still work
    }
    if (_texture_renderer != renderer) {
        free_textures();
    }
    if (_tex_button[CTRL_JUMP] == NULL) {
        _texture_renderer = renderer;
        for (int c = CTRL_JUMP; c <= CTRL_R; c++) {
            _tex_button[c] = paint_button(renderer, (Control)c, std::max(_layout.draw[c].w, 8), std::max(_layout.draw[c].h, 8));
        }
        _tex_button[CTRL_DPAD] = paint_dpad(renderer, std::max(_layout.draw[CTRL_DPAD].w, 8));
        for (int i = 0; i < 4; i++) {
            _tex_dpad_end[i] = paint_dpad_arm(renderer, std::max(_layout.draw[CTRL_DPAD].w, 8), i);
        }
    }

    // the game picture is drawn with a logical size (letterboxed): the controls use the whole window
    int lw = 0, lh = 0;
    SDL_RenderGetLogicalSize(renderer, &lw, &lh);
    if (lw != 0 || lh != 0) {
        SDL_RenderSetLogicalSize(renderer, 0, 0);
    }

    // faint when idle so the game shows through, clearly stronger while pressed
    for (int c = CTRL_JUMP; c <= CTRL_DPAD; c++) {
        SDL_Texture *t = _tex_button[c];
        if (t == NULL) {
            continue;
        }
        // the D-pad itself stays faint: only the directions that are held are highlighted (below)
        const bool pressed = (c != CTRL_DPAD) && _out[button_output((Control)c)];
        SDL_SetTextureAlphaMod(t, pressed ? 215 : 95);
        const SDL_Rect r = { _layout.draw[c].x, _layout.draw[c].y, _layout.draw[c].w, _layout.draw[c].h };
        SDL_RenderCopy(renderer, t, NULL, &r);
    }
    // pressed D-pad directions: only those arms light up (two at a diagonal)
    const Rect &dp = _layout.draw[CTRL_DPAD];
    const SDL_Rect dr = { dp.x, dp.y, dp.w, dp.h };
    const bool dirs[4] = { _out[OUT_UP], _out[OUT_DOWN], _out[OUT_LEFT], _out[OUT_RIGHT] };
    for (int i = 0; i < 4; i++) {
        if (dirs[i] && _tex_dpad_end[i] != NULL) {
            SDL_SetTextureAlphaMod(_tex_dpad_end[i], 255);
            SDL_RenderCopy(renderer, _tex_dpad_end[i], NULL, &dr);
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
