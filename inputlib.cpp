#ifdef PS3
#include "ports/ps3/ps3_platform.h"
#endif
#include "ports/android/touch_controls.h" // not inside an #ifdef: it defines ROCKBOT_TOUCH_CONTROLS for the code below
#if defined(SDL2) && defined(ANDROID) && !defined(FIRETV) && !defined(ROCKBOT_TOUCH_CONTROLS)
#error "the Android SDL2 phone build must have the on-screen touch controls (ROCKBOT_TOUCH_CONTROLS): see ports/android/touch_controls.h"
#endif
#include "inputlib.h"

#include <iostream>
#include <string>
#include <algorithm>

extern SDL_Event event;

#include "timerlib.h"
extern timerLib timer;


#include "game.h"
#include "aux_tools/replay.h"
extern game gameControl;

#define DOUBLE_TAP_DELTA 500

extern bool leave_game;

#ifdef PLAYSTATION2
#include "ports/ps2/ps2_pad.h"
#endif

#ifdef SDL3
#undef SDL_KEYDOWN
#undef SDL_KEYUP
#undef SDL_QUIT
#undef SDL_JOYBUTTONDOWN
#undef SDL_JOYBUTTONUP
#undef SDL_JOYAXISMOTION
#undef SDL_JOYHATMOTION
#define SDL_KEYDOWN SDL_EVENT_KEY_DOWN
#define SDL_KEYUP   SDL_EVENT_KEY_UP
#define SDL_QUIT    SDL_EVENT_QUIT
#define SDL_JOYBUTTONDOWN  SDL_EVENT_JOYSTICK_BUTTON_DOWN
#define SDL_JOYBUTTONUP    SDL_EVENT_JOYSTICK_BUTTON_UP
#define SDL_JOYAXISMOTION  SDL_EVENT_JOYSTICK_AXIS_MOTION
#define SDL_JOYHATMOTION   SDL_EVENT_JOYSTICK_HAT_MOTION
#endif

// ********************************************************************************************** //
//                                                                                                //
// ********************************************************************************************** //
inputLib::inputLib() : _used_keyboard(false), _start_latch(false), held_button_count(0), held_button_timer(0), cheat_input_count(0), cheat_input_previous(-1)
{
	for (int i=0; i<BTN_COUNT; i++) {
		p1_input[i] = 0;
        p1_save_input[i] = 0;
	}
    _show_btn_debug = false;

    // Cheat is DASH, L, R, L, R
    cheat_input_sequence.push_back(input_sequence(BTN_UP));
    cheat_input_sequence.push_back(input_sequence(BTN_UP));
    cheat_input_sequence.push_back(input_sequence(BTN_DOWN));
    cheat_input_sequence.push_back(input_sequence(BTN_DOWN));
    cheat_input_sequence.push_back(input_sequence(BTN_LEFT));
    cheat_input_sequence.push_back(input_sequence(BTN_RIGHT));
    cheat_input_sequence.push_back(input_sequence(BTN_LEFT));
    cheat_input_sequence.push_back(input_sequence(BTN_RIGHT));
    cheat_input_sequence.push_back(input_sequence(BTN_DASH));
    cheat_input_sequence.push_back(input_sequence(BTN_SHIELD));
    cheat_input_is_active = false;

#ifdef ANDROID
    SharedData::get_instance()->game_config.get_default_keys(default_keys_codes);
#endif

}

void inputLib::init_joystick()
{
#ifdef PLAYSTATION2
    // SDL's PS2 joystick layer hangs during SDL_Init; use libpad directly.
    ps2_pad_init();
    return;
#endif
#ifdef ANDROID
    __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### INPUT::init_joystick - %i joysticks were found.", SDLL_NumJoysticks() );
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### INPUT::init_joystick - The names of the joysticks are:");
        for(int i=0; i < SDLL_NumJoysticks(); i++ ) {
            __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### INPUT::init_joystick - joy[%d][%s]", i, SDLL_JoystickName(i));
        }
#endif
    SDLL_JoystickEventState(SDL_ENABLE);
    joystick1 = SDLL_JoystickOpen(SharedData::get_instance()->game_config.selected_input_device);
}

void inputLib::change_joystick()
{
#ifdef PLAYSTATION2
    // Single fixed pad on PS2; nothing to switch.
    return;
#endif
    SDLL_JoystickClose(joystick1);
    joystick1 = SDLL_JoystickOpen(SharedData::get_instance()->game_config.selected_input_device);
}

// ********************************************************************************************** //
//                                                                                                //
// ********************************************************************************************** //
bool inputLib::start_pressed()
{
    bool pressed = (p1_input[BTN_START] == 1) || _start_latch;
    _start_latch = false;
    return pressed;
}

void inputLib::clean()
{
    _start_latch = false;
	for (int i=0; i<BTN_COUNT; i++) {
        if (i != BTN_ATTACK) { // don't clean attack to save charging
            p1_input[i] = 0;
        }
	}
    while (SDLL_PollEvent(&event)) {
    }
}

void inputLib::clean_all()
{
    _start_latch = false;
    for (int i=0; i<BTN_COUNT; i++) {
        p1_input[i] = 0;
    }
    while (SDLL_PollEvent(&event)) {
    }
}

void inputLib::save()
{
    for (int i=0; i<BTN_COUNT; i++) {
        p1_save_input[i] = p1_input[i];

    }
}



// ********************************************************************************************** //
//                                                                                                //
// ********************************************************************************************** //

// test replay: the buttons come from the script (held state, re-applied on every read)
void inputLib::apply_replay_buttons()
{
    if (replay::enabled()) {
        replay::update_buttons();
        for (int i=0; i<BTN_JUMP_TIMER; i++) {
            int held = replay::held(i);
            if (held == -1) {
                continue;
            }
            if (held == 1 && p1_input[i] == 0) {
                if (i == BTN_JUMP) {
                    p1_input[BTN_JUMP_TIMER] = timer.getTimer();
                }
                if (i == BTN_START) {
                    _start_latch = true;
                }
            }
            p1_input[i] = held;
        }
    }
}

// PS2: reads the pad directly (SDL's joystick subsystem is not initialised)
void inputLib::read_ps2_pad()
{
#ifdef PLAYSTATION2
    // Read the PS2 pad directly (SDL's joystick subsystem is not initialised).
    if (SharedData::get_instance()->game_config.input_type == INPUT_TYPE_DOUBLE ||
        SharedData::get_instance()->game_config.input_type == INPUT_TYPE_JOYSTICK) {
        unsigned int ps2_buttons = ps2_pad_read_buttons();
        for (int i=0; i<BTN_COUNT; i++) {
            if (SharedData::get_instance()->game_config.button_codes[i].type != JOYSTICK_INPUT_TYPE_BUTTON) {
                continue;
            }
            int value = SharedData::get_instance()->game_config.button_codes[i].value;
            if (value < 0 || value >= 12) {
                continue;
            }
            int pressed = (ps2_buttons & ps2_pad_button_bits[value]) ? 1 : 0;
            if (pressed == 1 && p1_input[i] == 0 && i == BTN_JUMP) {
                p1_input[BTN_JUMP_TIMER] = timer.getTimer();
            }
            p1_input[i] = pressed;
        }
        // Directions: analog stick (when present) and/or d-pad.
        int lx = 0, ly = 0;
        bool have_axes = ps2_pad_read_axes(&lx, &ly) != 0;
        const int deadzone = 40;
        p1_input[BTN_UP] = ((have_axes && ly < -deadzone) || (ps2_buttons & PAD_UP)) ? 1 : 0;
        p1_input[BTN_DOWN] = ((have_axes && ly > deadzone) || (ps2_buttons & PAD_DOWN)) ? 1 : 0;
        p1_input[BTN_LEFT] = ((have_axes && lx < -deadzone) || (ps2_buttons & PAD_LEFT)) ? 1 : 0;
        p1_input[BTN_RIGHT] = ((have_axes && lx > deadzone) || (ps2_buttons & PAD_RIGHT)) ? 1 : 0;
    }
#endif
}

// PS3: polls libio and turns the state into press/release events
void inputLib::read_ps3_pad()
{
#ifdef PS3
    // loops that wait for a button (dialogs, error screens) never flip the screen: the PS button needs this callback too
    ps3_platform::update();
    // SDL_PSL1GHT only counts pads during SDL_Init, so poll libio directly.
    // The rest of the game expects *events* (a button sets p1_input on press and
    // clears it on release; input.clean() clears it in between so that menus move
    // one step per press). Turn the polled state into the same press/release
    // transitions instead of re-asserting a held button every frame.
    if (SharedData::get_instance()->game_config.input_type == INPUT_TYPE_DOUBLE ||
        SharedData::get_instance()->game_config.input_type == INPUT_TYPE_JOYSTICK) {
        static bool ps3_was_pressed[BTN_COUNT] = { false };
        unsigned int ps3_buttons = 0;
        int ps3_lx = 128, ps3_ly = 128;
        ps3_platform::pad_read(&ps3_buttons, &ps3_lx, &ps3_ly);
        const int deadzone = 48;
        for (int i=0; i<BTN_COUNT; i++) {
            if (SharedData::get_instance()->game_config.button_codes[i].type != JOYSTICK_INPUT_TYPE_BUTTON) {
                continue;
            }
            int value = SharedData::get_instance()->game_config.button_codes[i].value;
            if (value < 0 || value >= 16) {
                continue;
            }
            bool pressed = ((ps3_buttons >> value) & 1u) ? true : false;
            // the left analog stick also moves (on top of the d-pad)
            if (i == BTN_LEFT && ps3_lx < 128 - deadzone) { pressed = true; }
            if (i == BTN_RIGHT && ps3_lx > 128 + deadzone) { pressed = true; }
            if (i == BTN_UP && ps3_ly < 128 - deadzone) { pressed = true; }
            if (i == BTN_DOWN && ps3_ly > 128 + deadzone) { pressed = true; }

            if (pressed && !ps3_was_pressed[i]) {
                p1_input[i] = 1;
                if (i == BTN_JUMP) {
                    p1_input[BTN_JUMP_TIMER] = timer.getTimer();
                }
            } else if (!pressed && ps3_was_pressed[i]) {
                p1_input[i] = 0;
            }
            ps3_was_pressed[i] = pressed;
        }
    }
#endif
}

#if defined(ANDROID) && defined(FIRETV) && !defined(SDL2)
// Fire TV package only (android.sh --firetv defines FIRETV; Amazon's tests forbid giving media keys another function in the
// other builds, where a Bluetooth headset's play/pause must not shoot).
// Fire TV remote: the D-pad, the centre (Select) button (start), Menu (shield) and Back (quit) arrive as ordinary keys (see
// RedefinedKeys in AndroidAppSettings.cfg); the centre button is not jump or attack. The remote's media keys have no SDL key of their own
// in Pelya's SDL: play/pause arrives as KP2, rewind as KP1, fast forward as KP3, previous/next as KP5/KP8. They become attack (play/pause),
// dash (rewind), jump (fast forward), L and R (previous/next), so the whole game can be played with the remote alone.
static int android_remote_key(int sym, const int *keys)
{
    switch (sym) {
    case SDLK_KP2: return keys[BTN_ATTACK];
    case SDLK_KP1: return keys[BTN_DASH];
    case SDLK_KP3: return keys[BTN_JUMP];
    case SDLK_KP5: return keys[BTN_L];
    case SDLK_KP8: return keys[BTN_R];
    default: return sym;
    }
}
#endif

#if defined(ANDROID) && defined(SDL2)
// Android with SDL2: the keys arrive with their real SDL keycodes (no Pelya RedefinedKeys, no KP1/KP2/KP3 trick).
// Back is the Escape key of the other platforms. On Fire TV (android.sh --firetv defines FIRETV) the remote becomes a game pad:
// fast forward = jump, play/pause = attack, rewind = dash, previous/next = L/R, centre (Select) = start, Menu = shield.
static int android_remote_key(int sym, const int *keys)
{
    switch (sym) {
    case SDLK_AC_BACK: return SDLK_ESCAPE;
#ifdef FIRETV
    case SDLK_AUDIOPLAY: return keys[BTN_ATTACK];
    case SDLK_AUDIOREWIND: return keys[BTN_DASH];
    case SDLK_AUDIOFASTFORWARD: return keys[BTN_JUMP];
    case SDLK_AUDIOPREV: return keys[BTN_L];
    case SDLK_AUDIONEXT: return keys[BTN_R];
    case SDLK_SELECT: return keys[BTN_START];
    case SDLK_MENU: return keys[BTN_SHIELD];
#endif
    default: return sym;
    }
}
#endif

#ifdef ROCKBOT_TOUCH_CONTROLS
// finger events -> the on-screen buttons; they set the same buttons as the keyboard does (jump timer, start latch)
bool inputLib::handle_touch_event()
{
    touch::note_event(event);
    touch::controls &tc = touch::instance();
    if (event.type == SDL_APP_WILLENTERBACKGROUND || (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)) {
        tc.release_all(); // fingers are lost when the app goes to the background: nothing may stay pressed
    } else if (!tc.handle_event(event)) {
        return false;
    }
    static const int buttons[touch::OUT_COUNT] = { BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_JUMP, BTN_ATTACK, BTN_SHIELD, BTN_DASH, BTN_START, BTN_R };
    const std::vector<touch::Change> changes = tc.take_changes();
    for (size_t i = 0; i < changes.size(); i++) {
        const int btn = buttons[changes[i].output];
        if (changes[i].down) {
            p1_input[btn] = 1;
            if (btn == BTN_START) {
                _start_latch = true;
            }
            if (btn == BTN_JUMP) {
                p1_input[BTN_JUMP_TIMER] = timer.getTimer();
            }
        } else {
            p1_input[btn] = 0;
            if (btn == BTN_JUMP) {
                p1_input[BTN_JUMP_TIMER] = 0;
            }
        }
    }
    return !changes.empty();
}
#endif

// keyboard key down/up -> buttons (Android: the built-in device uses the default keys)
void inputLib::handle_keyboard_event()
{
    if (SharedData::get_instance()->game_config.input_type == INPUT_TYPE_DOUBLE || SharedData::get_instance()->game_config.input_type == INPUT_TYPE_KEYBOARD) {
        int *key_config_tmp = SharedData::get_instance()->game_config.keys_codes;
#ifdef SDL3
        int key_sym = event.key.key;
#else
        int key_sym = event.key.keysym.sym;
#endif

        if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
#if defined(ANDROID) && defined(SDL2)
            key_sym = android_remote_key(key_sym, key_config_tmp);
#elif defined(ANDROID)
            //__android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### event.key.which[%d] ###", event.key.which);
            if (event.key.which == 0) {
                //__android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### USING DEFAULT ###");
                key_config_tmp = default_keys_codes;
            } else {
                //__android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### USING USER-CONFIG ###");
                key_config_tmp = SharedData::get_instance()->game_config.keys_codes;
            }
#ifdef FIRETV
            key_sym = android_remote_key(key_sym, key_config_tmp);
#endif
#endif
        }
        if (event.type == SDL_KEYDOWN) {
            for (int i=0; i<BTN_COUNT; i++) {
                if (key_config_tmp[i] != -1 && key_config_tmp[i] == key_sym) {
                    p1_input[i] = 1;
                    _used_keyboard = true;
                    if (i == BTN_START) {
                        _start_latch = true;
                    }
                    if (i == BTN_JUMP) {
                        p1_input[BTN_JUMP_TIMER] = timer.getTimer();
                    }

                }
            }
        } else if (event.type == SDL_KEYUP) {
            for (int i=0; i<BTN_COUNT; i++) {
                if (key_config_tmp[i] != -1 && key_config_tmp[i] == key_sym) {
                    p1_input[i] = 0;
                    _used_keyboard = true;
                    if (i == BTN_JUMP) {
                        p1_input[BTN_JUMP_TIMER] = 0;
                    }
                }
            }
        }
        SDLL_PumpEvents(); // check keyboard events
    }
}

// joystick button down/up -> buttons
void inputLib::handle_joystick_button_event(bool check_input_reset)
{
    if (SharedData::get_instance()->game_config.input_type == INPUT_TYPE_DOUBLE || SharedData::get_instance()->game_config.input_type == INPUT_TYPE_JOYSTICK) {
        if (event.type == SDL_JOYBUTTONDOWN) {
            if (check_input_reset) {
                held_button_count++;
                held_button_timer = timer.getTimer();
            }

            for (int i=0; i<BTN_COUNT; i++) {
                if (SharedData::get_instance()->game_config.button_codes[i].type == JOYSTICK_INPUT_TYPE_BUTTON && SharedData::get_instance()->game_config.button_codes[i].value != -1 && SharedData::get_instance()->game_config.button_codes[i].value == event.jbutton.button) {
                    p1_input[i] = 1;
                    if (i == BTN_START) {
                        _start_latch = true;
                    }
                    if (i == BTN_JUMP) {
                        p1_input[BTN_JUMP_TIMER] = timer.getTimer();
                    }
                }
            }
        } else if (event.type == SDL_JOYBUTTONUP) {


            if (check_input_reset) {
                held_button_count--;
                if (held_button_count < 0) {
                    held_button_count = 0;
                }
                held_button_timer = timer.getTimer();
            }

            for (int i=0; i<BTN_COUNT; i++) {
                if (SharedData::get_instance()->game_config.button_codes[i].type == JOYSTICK_INPUT_TYPE_BUTTON && SharedData::get_instance()->game_config.button_codes[i].value != -1 && SharedData::get_instance()->game_config.button_codes[i].value == event.jbutton.button) {
                    p1_input[i] = 0;
                    if (i == BTN_JUMP) {
                        p1_input[BTN_JUMP_TIMER] = 0;
                    }
                    break;
                }
            }
        }
    }
}

// joystick axis -> direction buttons (analog stick)
void inputLib::handle_joystick_axis_event()
{
    // check AXIS buttons //
    if (event.type == SDL_JOYAXISMOTION && (SharedData::get_instance()->game_config.input_mode == INPUT_MODE_ANALOG || SharedData::get_instance()->game_config.input_mode == INPUT_MODE_DOUBLE || SharedData::get_instance()->game_config.input_mode == INPUT_MODE_DIGITAL)) {

        // value is the axis (0 is X, 1 is Y)
        // axis_type is positive or negative (left/right or up/down)

        for (int i=0; i<BTN_COUNT; i++) {


            if (SharedData::get_instance()->game_config.button_codes[i].type == JOYSTICK_INPUT_TYPE_AXIS && SharedData::get_instance()->game_config.button_codes[i].value != -1 && SharedData::get_instance()->game_config.button_codes[i].value == event.jaxis.axis) {
                if (SharedData::get_instance()->game_config.button_codes[i].axis_type > 0) {
                    if (event.jaxis.value > JOYVAL) {
                        p1_input[i] = 1;
                    } else {
                        p1_input[i] = 0;
                    }
                } else if (SharedData::get_instance()->game_config.button_codes[i].axis_type < 0) {
                    if (event.jaxis.value < -JOYVAL) {
//                            std::cout << "AXIS[" << i << "].NEGATIVE, value[" << event.jaxis.value << "], JOYVAL[" << JOYVAL << "]" << std::endl;
                        p1_input[i] = 1;
                    } else {
                        p1_input[i] = 0;
                    }
                } else {
//                        std::cout << "AXIS[" << i << "].RESET, value[" << event.jaxis.value << "], JOYVAL[" << JOYVAL << "]" << std::endl;
                    p1_input[i] = 0;
                }
            }
        }
    }
}

void inputLib::read_input(bool check_input_reset, bool must_check_input_cheat)
{
    _used_keyboard = false;
    if (check_input_reset == false) {
        held_button_count = 0;
        held_button_timer = timer.getTimer();
    }

    // copy last input
    for (int i=0; i<BTN_COUNT; i++) {
        p1_previous_input[i] = p1_input[i];
    }

    apply_replay_buttons();
    read_ps2_pad();
    read_ps3_pad();

    int newWidth = 0, newHeight = 0;
    bool resized = false;

    while (SDLL_PollEvent(&event)) {

        #if defined(SDL3)
            if (event.type == SDL_EVENT_WINDOW_RESIZED) {
                newWidth = event.window.data1;
                newHeight = event.window.data2;
                resized = true;
            }
        #elif defined(SDL2)
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_RESIZED) {
                newWidth = event.window.data1;
                newHeight = event.window.data2;
                resized = true;
            }
        #else
            if (event.type == SDL_VIDEORESIZE) {
                newWidth = event.resize.w;
                newHeight = event.resize.h;
                resized = true;
            }
        #endif

        // window lost focus or app went to background: ask the game to pause (opens the in-game menu)
        #if defined(SDL3)
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
                pause_request = true;
            }
        #elif defined(SDL2)
            if ((event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) || event.type == SDL_APP_WILLENTERBACKGROUND) {
                pause_request = true;
            }
        #else
            if (event.type == SDL_ACTIVEEVENT && event.active.gain == 0 && (event.active.state & SDL_APPINPUTFOCUS)) {
                pause_request = true;
            }
        #endif

        if (resized) {
            SharedData* data = SharedData::get_instance();
            data->scaleX = newWidth / static_cast<float>(RES_W);
            data->scaleY = newHeight / static_cast<float>(RES_H);
            data->scale_window_size.width = newWidth;
            data->scale_window_size.height = newHeight;
            data->changed_window_size = true;
            data->last_window_resize_ms = timer.getTimer();
        }

        if (_show_btn_debug == false) {
            _show_btn_debug = true;
        }

        handle_keyboard_event();
#ifdef ROCKBOT_TOUCH_CONTROLS
        if (handle_touch_event()) {
            _used_keyboard = true; // a touch button changed: handled like a key
        }
#endif

        // closing the window must work whatever the input type is (it was inside the keyboard-only block,
        // so with a joystick-only configuration the window close button did nothing)
#if !defined(PLAYSTATION2) && !defined(PSP) && !defined(WII) && !defined(DREAMCAST)
        if (event.type == SDL_QUIT) {
            leave_game = true;
        }
#endif


        if (_used_keyboard == true) { // next commands are all joystick only
            if (must_check_input_cheat == true) {
                check_cheat_input();
            }
            return;
        }


        handle_joystick_button_event(check_input_reset);


        handle_joystick_axis_event();


        if (event.type == SDL_JOYHATMOTION) {
            if (SharedData::get_instance()->game_config.input_mode == INPUT_MODE_DIGITAL || SharedData::get_instance()->game_config.input_mode == INPUT_MODE_DOUBLE) {
                // check HAT input //

                for (int i=0; i<BTN_COUNT; i++) {
                    if (SharedData::get_instance()->game_config.button_codes[i].type == JOYSTICK_INPUT_TYPE_AXIS && SharedData::get_instance()->game_config.button_codes[i].value != -1 && SharedData::get_instance()->game_config.button_codes[i].value == event.jaxis.axis) {
                        if (SharedData::get_instance()->game_config.button_codes[i].axis_type > 0 && event.jaxis.value > JOYVAL) {
                            p1_input[i] = 1;
                        } else if (SharedData::get_instance()->game_config.button_codes[i].axis_type < 0 && event.jaxis.value < JOYVAL) {
                            p1_input[i] = 1;
                        } else {
                            p1_input[i] = 0;
                        }
                    }
                }



                // CODES: up - 1, right: 2, down: 4, left: 8
    #ifdef DREAMCAST
    /*
                if (event.jhat.value == 14) { // up

                    p1_input[BTN_DOWN] = 0;
                    p1_input[BTN_UP] = 1;
                    _used_keyboard = false;
                }
                if (event.jhat.value == 13) { // right
                    p1_input[BTN_RIGHT] = 1;
                    p1_input[BTN_LEFT] = 0;
                    _used_keyboard = false;
                }
                if (event.jhat.value == 11) { // down
                    p1_input[BTN_DOWN] = 1;
                    p1_input[BTN_UP] = 0;
                    _used_keyboard = false;
                }
                if (event.jhat.value == 7) { // left
                    p1_input[BTN_LEFT] = 1;
                    p1_input[BTN_RIGHT] = 0;
                    _used_keyboard = false;
                }
    */
                if (event.jhat.value == 15 && _used_keyboard == false) {
                    p1_input[BTN_LEFT] = 0;
                    p1_input[BTN_RIGHT] = 0;
                    p1_input[BTN_DOWN] = 0;
                    p1_input[BTN_UP] = 0;
                }

    #else
    /*
     *          // hats are not used by default unless the platform qasks for it or user sets button to use //
                if (event.jhat.value == 1 || event.jhat.value == 3 || event.jhat.value == 9) { // up
                    p1_input[BTN_DOWN] = 0;
                    p1_input[BTN_UP] = 1;
                    _used_keyboard = false;
                }
                if (event.jhat.value == 2 || event.jhat.value == 3 || event.jhat.value == 6) { // right
                    p1_input[BTN_RIGHT] = 1;
                    p1_input[BTN_LEFT] = 0;
                    _used_keyboard = false;
                }
                if (event.jhat.value == 4 || event.jhat.value == 6 || event.jhat.value == 12) { // down
                    p1_input[BTN_DOWN] = 1;
                    p1_input[BTN_UP] = 0;
                    _used_keyboard = false;
                }
                if (event.jhat.value == 8 || event.jhat.value == 9 || event.jhat.value == 12) { // left
                    p1_input[BTN_LEFT] = 1;
                    p1_input[BTN_RIGHT] = 0;
                    _used_keyboard = false;
                }
                if (event.jhat.value == 0 && _used_keyboard == false) {
                    p1_input[BTN_LEFT] = 0;
                    p1_input[BTN_RIGHT] = 0;
                    p1_input[BTN_DOWN] = 0;
                    p1_input[BTN_UP] = 0;
                }
    */

#ifdef WII
                // Wii / GameCube: the D-pad is a joystick hat (bits: up 1, right 2, down 4, left 8)
                p1_input[BTN_UP] = (event.jhat.value & 1) ? 1 : 0;
                p1_input[BTN_RIGHT] = (event.jhat.value & 2) ? 1 : 0;
                p1_input[BTN_DOWN] = (event.jhat.value & 4) ? 1 : 0;
                p1_input[BTN_LEFT] = (event.jhat.value & 8) ? 1 : 0;
                _used_keyboard = false;
#endif
                // prevent double-direction input //
                if (p1_input[BTN_LEFT] == 1) {
                    p1_input[BTN_RIGHT] = 0;
                } else if (p1_input[BTN_UP] == 1) {
                    p1_input[BTN_DOWN] = 0;
                }
            }

#endif
        }
    }
    if (must_check_input_cheat) {
        check_cheat_input();
    }
}

void inputLib::check_cheat_input()
{
    for (int i=0; i<BTN_COUNT; i++) {
        if (cheat_input_count >= cheat_input_sequence.size()) {
            return; // sequence complete: another pressed button in the same call indexed past the end of the list
        }
        if (p1_input[i] == 1) {
            if (cheat_input_sequence.at(cheat_input_count).key_n != i) {
                reset_cheat_input_sequence();
                return;
            } else {
                cheat_input_count++;
                if (cheat_input_count >= cheat_input_sequence.size()) {
                    cheat_input_is_active = true;
                }
            }
        }
    }
}

void inputLib::reset_cheat_input_sequence()
{
    cheat_input_count = 0;
    for (unsigned int i=0; i<cheat_input_sequence.size(); i++) {
        cheat_input_sequence.at(i).activated = false;
    }
}

void inputLib::reset_cheat_input()
{
    cheat_input_is_active = false;
    reset_cheat_input_sequence();
}

bool inputLib::is_check_input_reset_command_activated()
{
    if (held_button_count > 1 && held_button_timer+5000 <= timer.getTimer()) {
        return true;
    }
    return false;
}

bool inputLib::is_check_input_cheat_command_activated()
{
    return cheat_input_is_active;
}

void inputLib::clean_event_queue()
{
    while (SDLL_PollEvent(&event)) {
        SDLL_PumpEvents();
    }
}

// ********************************************************************************************** //
//                                                                                                //
// ********************************************************************************************** //
int inputLib::wait_scape_time(int wait_period) {
	int now_time = 0;

    timer.delay(50);
	now_time = timer.getTimer();
	wait_period = now_time + wait_period;

	while (now_time < wait_period) {
        if (start_pressed()) {
			return 1;
#if !defined(PLAYSTATION2) && !defined(PSP) && !defined(WII) && !defined(DREAMCAST)
        } else if (p1_input[BTN_QUIT] == 1) {
            /*
            dialogs dialogs_obj;
            if (dialogs_obj.show_leave_game_dialog() == true) {
                SDLL_Quit();
                exit(0);
            }
            */
#endif
		}
        now_time = timer.getTimer();
        #ifdef PLAYSTATION
			RotateThreadReadyQueue(_MIXER_THREAD_PRIORITY);
		#endif
        timer.delay(1);
        read_input();
	}
    return 0;
}

void inputLib::clean_and_wait_scape_time(int wait_period)
{
    clean();
    wait_scape_time(wait_period);
}

void inputLib::wait_keypress()
{
    bool fim = false;
    while (!fim) {
        read_input();
        if (p1_input[BTN_START] == 1 || p1_input[BTN_JUMP] == 1) {
            fim = true;
        }
        timer.delay(1);
    }
    clean_confirm_button();
}

void inputLib::clean_confirm_button()
{
    for (int i=0; i<BTN_COUNT; i++) {
        if (i == BTN_JUMP) { // don't clean attack to save charging
            p1_input[i] = 0;
        }
    }
}

// returns false for keyboard, true for joysticks
bool inputLib::pick_key_or_button(CURRENT_FILE_FORMAT::st_game_config &game_config_copy, INPUT_COMMANDS key)
{
    clean();
    timer.delay(50);

    while (true) { // keep reading until a key is found
        while (SDLL_PollEvent(&event)) {


            if (SharedData::get_instance()->game_config.input_type == INPUT_TYPE_DOUBLE || SharedData::get_instance()->game_config.input_type == INPUT_TYPE_KEYBOARD) {
                if (event.type == SDL_KEYDOWN) {

                    // do not allow user to reassign ESCAPE key
                    if (
#ifdef SDL3
                        event.key.key
#else
                        event.key.keysym.sym
#endif
                        == SDLK_ESCAPE) {
                        return false;
                    }
                    game_config_copy.keys_codes[key] = (int)
#ifdef SDL3
                        event.key.key
#else
                        event.key.keysym.sym
#endif
                    ;
                    return false;
                }
                SDLL_PumpEvents();
            }
            if (SharedData::get_instance()->game_config.input_type == INPUT_TYPE_DOUBLE || SharedData::get_instance()->game_config.input_type == INPUT_TYPE_JOYSTICK) {
                if (event.type == SDL_JOYBUTTONDOWN) {
                    game_config_copy.button_codes[key].type = JOYSTICK_INPUT_TYPE_BUTTON;
                    game_config_copy.button_codes[key].value = (int)event.jbutton.button;
                    return true;
                } else if (event.type == SDL_JOYHATMOTION) { //joy-hat events
                    game_config_copy.button_codes[key].type = JOYSTICK_INPUT_TYPE_HAT;
                    game_config_copy.button_codes[key].value = event.jhat.value;
                    return true;
                } else if (event.type == SDL_JOYAXISMOTION) { // joy-axis event
                    // axis_type: indicate axis positive or negative
                    // value: indicate what is the axis (1 vertical, 0 horizontal)
                    if (event.jaxis.value < -JOYVAL) {
                        game_config_copy.button_codes[key].type = JOYSTICK_INPUT_TYPE_AXIS;
                        game_config_copy.button_codes[key].value = (int)event.jaxis.axis;
                        game_config_copy.button_codes[key].axis_type = -1;
                        return true;
                    } else if (event.jaxis.value > JOYVAL) {
                        game_config_copy.button_codes[key].type = JOYSTICK_INPUT_TYPE_AXIS;
                        game_config_copy.button_codes[key].value = (int)event.jaxis.axis;
                        game_config_copy.button_codes[key].axis_type = 1;
                        return true;
                    }
                }
            }
        }
        timer.delay(1);
    }
    return false;
}

int inputLib::get_joysticks_number()
{
#ifdef PLAYSTATION2
    return ps2_pad_available() ? 1 : 0;
#else
    return SDLL_NumJoysticks();
#endif
}

string inputLib::get_joystick_name(int n)
{
#ifdef PLAYSTATION2
    return std::string("PS2 Controller");
#endif
    const char * name = SDLL_JoystickName(n);
    if (name) {
        return std::string(name);
    } else {
        return std::string("NONE");
    }
}

std::string inputLib::get_key_name(int key)
{
    if (key == -1) {
        return std::string("UNSET");
    }

    std::string res = std::string(SDLL_GetKeyName(key));

    // convert common keys to 3 letter
    if (res.length() > 6) {
        res = res.substr(0, 6);
    }

    // uppercase
    for (std::string::iterator p = res.begin(); res.end() != p; ++p) {
        *p = toupper(*p);
    }

    return res;
}

void inputLib::read_input()
{
    this->read_input(false, false);
}
