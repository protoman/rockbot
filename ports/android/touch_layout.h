#ifndef TOUCH_LAYOUT_H
#define TOUCH_LAYOUT_H

// Where the on-screen touch buttons of the Android build go, as a pure calculation (no SDL, no JNI): the caller reads the real screen
// size and the sizes Pelya's SDL gives the buttons, calls layout(), and applies the rectangles it gets back. Everything is in the
// coordinates of the real device screen (the ones SDL_ANDROID_SetScreenKeyboardButtonPos uses). Tested on the PC in tests/touch_layout.
//
//   START (top left)                                                  R (top right)
//
//   D-PAD (bottom left)                                        Y  X
//                                                              B  A   (bottom right)
//
// A, B, X and Y are one grid of four buttons, 'step' apart; the size option scales the buttons and the D-pad, the spacing option
// changes the gap between the four buttons. Like the original layout, the buttons on the edges stick out a little (by a fifth of a
// button) because the images have a transparent border.

namespace touch_layout {

struct Rect {
    int x, y, w, h;
};

struct Layout {
    Rect start, r, dpad, a, b, x, y;
};

enum { SIZE_SMALL = 0, SIZE_MEDIUM = 1, SIZE_BIG = 2, SIZE_LEVELS = 3 };
enum { SPACING_SMALL = 0, SPACING_MEDIUM = 1, SPACING_BIG = 2, SPACING_LEVELS = 3 };

// the button (and D-pad) size as a multiple of Pelya's default one
inline double size_factor(int size)
{
    return size == SIZE_SMALL ? 1.0 : (size == SIZE_BIG ? 1.4 : 1.2);
}

// the gap between two of the A/B/X/Y buttons, as a fraction of a button: never negative, so the buttons never overlap
inline double spacing_gap(int spacing)
{
    return spacing == SPACING_SMALL ? 0.10 : (spacing == SPACING_BIG ? 0.45 : 0.25);
}

struct Input {
    int screen_w, screen_h;     // real screen, in pixels
    int base_button_w, base_button_h; // Pelya's default size of a button (0 = not known)
    int base_dpad_w, base_dpad_h;     // Pelya's default size of the D-pad (0 = not known)
    int size;                   // SIZE_*
    int spacing;                // SPACING_*
};

inline bool valid_options(int size, int spacing)
{
    return size >= 0 && size < SIZE_LEVELS && spacing >= 0 && spacing < SPACING_LEVELS;
}

inline Rect make_rect(int x, int y, int w, int h)
{
    Rect r = {x, y, w, h};
    return r;
}

// Returns false (and leaves 'out' alone) for a screen without size or options that do not exist.
inline bool layout(const Input &in, Layout &out)
{
    if (in.screen_w <= 0 || in.screen_h <= 0 || valid_options(in.size, in.spacing) == false) {
        return false;
    }
    const double factor = size_factor(in.size);

    // sizes not known (0): a button is a twentieth of the screen, the D-pad three buttons
    const int base_w = in.base_button_w > 0 ? in.base_button_w : in.screen_w / 20;
    const int base_h = in.base_button_h > 0 ? in.base_button_h : in.screen_h / 20;
    int bw = (int)(base_w * factor);
    int bh = (int)(base_h * factor);
    // whatever the default sizes are, a button is at most a quarter of the short side of the screen, so the cluster of four fits
    const int short_side = in.screen_w < in.screen_h ? in.screen_w : in.screen_h;
    if (bw > short_side / 4) { bw = short_side / 4; }
    if (bh > short_side / 4) { bh = short_side / 4; }
    if (bw < 1) { bw = 1; }
    if (bh < 1) { bh = 1; }
    const int dpad_base_w = in.base_dpad_w > 0 ? in.base_dpad_w : base_w * 3;
    const int dpad_base_h = in.base_dpad_h > 0 ? in.base_dpad_h : base_h * 3;
    int dw = (int)(dpad_base_w * factor);
    int dh = (int)(dpad_base_h * factor);
    if (dw > short_side / 2) { dw = short_side / 2; } // and the D-pad at most half of it
    if (dh > short_side / 2) { dh = short_side / 2; }

    const int edge_x = bw / 5;  // how much the buttons at the edges stick out
    const int edge_y = bh / 5;
    const double step_factor = 1.0 + spacing_gap(in.spacing);
    const int step_x = (int)(bw * step_factor);
    const int step_y = (int)(bh * step_factor);

    out.start = make_rect(-edge_x, -edge_y, bw, bh);
    out.r = make_rect(in.screen_w - bw, -edge_y, bw, bh);
    out.dpad = make_rect(-bw / 2, in.screen_h - dh + edge_y * 2, dw, dh);

    out.a = make_rect(in.screen_w - bw, in.screen_h - bh + edge_y, bw, bh);
    out.b = make_rect(out.a.x - step_x, out.a.y, bw, bh);
    out.x = make_rect(out.a.x, out.a.y - step_y, bw, bh);
    out.y = make_rect(out.b.x, out.x.y, bw, bh);
    return true;
}

} // namespace touch_layout

#endif
