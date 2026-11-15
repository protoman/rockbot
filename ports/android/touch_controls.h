#ifndef ROCKBOT_TOUCH_CONTROLS_H
#define ROCKBOT_TOUCH_CONTROLS_H

// On-screen touch controls for the SDL2 builds. Pelya's SDL2 port for Android has no overlay buttons (his SDL 1.2 port had them), so the game
// draws and handles them itself. The layout is the one of the SDL 1.2 overlay with the game's options (android_touch_controls_size and
// android_button_spacing, see android_game_services.cpp): D-pad at the bottom left, jump at the bottom right corner with attack on its left,
// shield above jump and dash above attack, start at the top left and R at the top right. A button reacts in its whole touch area and is drawn
// at 40 % of it (Pelya's buttonDrawSize 2); the D-pad also follows a finger that slides out of its area (up to twice its size).
//
// Active in the Android SDL2 phone/tablet build (not on Fire TV: no touch screen), and in desktop builds started with -DROCKBOT_TOUCH_TEST
// (the tests in tests/touch_controls; with SDL_HINT_MOUSE_TOUCH_EVENTS the mouse then acts as a finger).

#if defined(SDL2) && ((defined(ANDROID) && !defined(FIRETV)) || defined(ROCKBOT_TOUCH_TEST))
#define ROCKBOT_TOUCH_CONTROLS 1
#endif

#ifdef ROCKBOT_TOUCH_CONTROLS

#include <SDL2/SDL.h>
#include <map>
#include <vector>

namespace touch {

// the touch areas
enum Control { CTRL_JUMP, CTRL_ATTACK, CTRL_SHIELD, CTRL_DASH, CTRL_START, CTRL_R, CTRL_DPAD, CTRL_COUNT, CTRL_NONE = -1 };

// what the game sees (the buttons of inputlib)
enum Output { OUT_UP, OUT_DOWN, OUT_LEFT, OUT_RIGHT, OUT_JUMP, OUT_ATTACK, OUT_SHIELD, OUT_DASH, OUT_START, OUT_R, OUT_COUNT };

struct Rect {
    int x, y, w, h;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

struct Layout {
    Rect hit[CTRL_COUNT];   // where a finger presses the control (for the D-pad: where a touch starts it)
    Rect draw[CTRL_COUNT];  // where it is drawn
    Rect dpad_extended;     // a finger that started on the D-pad keeps steering inside this area
};

// size_level: 0 small, 1 medium, 2 big (ANDROID_TOUCH_CONTROL_SIZE_*); spacing_level 0..3 (the gap between the four buttons)
Layout compute_layout(int screen_w, int screen_h, int size_level, int spacing_level);

struct Change {
    Output output;
    bool down;
};

class controls {
public:
    controls();
    ~controls();

    void set_screen(int width, int height);          // size of the window in pixels
    void set_options(int size_level, int spacing_level);
    void set_visible(bool visible);                  // hidden controls still work, they are only not drawn
    bool visible() const { return _visible; }
    const Layout &layout() const { return _layout; }

    // Feeds an SDL event. Returns true when it was a finger event that changed a button.
    bool handle_event(const SDL_Event &event);
    bool output(Output o) const { return _out[o]; }
    std::vector<Change> take_changes();              // the changes since the last call
    void release_all();                              // all fingers lifted (the app went to the background)

    // Draws the controls on top of the game picture, in window pixels. Call it just before SDL_RenderPresent.
    void draw(SDL_Renderer *renderer);

private:
    void relayout();
    Control hit_test(int x, int y) const;
    void recompute_outputs();
    void free_textures();

    int _screen_w, _screen_h;
    int _size_level, _spacing_level;
    bool _visible;
    Layout _layout;
    std::map<SDL_FingerID, Control> _fingers;        // which control each finger holds
    std::map<SDL_FingerID, SDL_Point> _positions;    // where each finger is (window pixels)
    bool _out[OUT_COUNT];
    std::vector<Change> _changes;

    SDL_Renderer *_texture_renderer;
    int _texture_key_w, _texture_key_h;
    SDL_Texture *_tex_button[CTRL_COUNT];
    SDL_Texture *_tex_dpad_end[4];
};

controls &instance();

// Diagnostics (Android logcat, tag ###TOUCH###, at most 400 lines per run): the first event of every SDL event type, every finger down/up, the
// buttons that change and the window size used. note_event() is called by the game for every SDL event.
void note_event(const SDL_Event &event);
void log(const char *format, ...);

} // namespace touch

#endif // ROCKBOT_TOUCH_CONTROLS

#endif // ROCKBOT_TOUCH_CONTROLS_H
