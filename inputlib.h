#ifndef INPUTLIB_H
#define INPUTLIB_H

#include "defines.h"
#include "sdl_layer.h"



#include "file/format.h"


struct input_sequence {
    bool activated;
    short key_n;

    input_sequence(int key) {
        activated = false;
        key_n = key;
    }

    input_sequence() {
        activated = false;
        key_n = -1;
    }
};

/**
 * @brief
 *
 */
class inputLib
{
public:
	inputLib();
    void init_joystick();
    void change_joystick();
    int wait_scape_time(int);
    void clean_and_wait_scape_time(int);
    void clean();
    /// true if Start is held or was pressed (even a quick tap already released) since the last clean()
    /// or the last time this returned true; scenes that do not poll the keyboard often would miss it
    bool start_pressed();
    void clean_all();     /// removes also the attack state
    void save();
    void wait_keypress(); /// waits intil a key is pressed
    void clean_confirm_button();

    bool pick_key_or_button(CURRENT_FILE_FORMAT::st_game_config &game_config_copy, INPUT_COMMANDS key);

    int get_joysticks_number();
    std::string get_joystick_name(int n);

    std::string get_key_name(int key);

    void read_input();
    void apply_replay_buttons();
    void read_ps2_pad();
    void read_ps3_pad();
    void handle_keyboard_event();
    bool handle_touch_event(); // the on-screen touch controls of the SDL2 Android build (ports/android/touch_controls.h); true when a button changed
    void handle_joystick_button_event(bool check_input_reset);
    void handle_joystick_axis_event();
    void read_input(bool check_input_reset, bool must_check_input_cheat);
    void check_cheat_input();
    void reset_cheat_input_sequence();
    void reset_cheat_input();
    bool is_check_input_reset_command_activated();
    bool is_check_input_cheat_command_activated();
    void clean_event_queue();

protected:


public:
    Uint8 p1_input[BTN_COUNT];
    Uint8 p1_previous_input[BTN_COUNT];
    Uint8 p1_save_input[BTN_COUNT];
    bool pause_request = false; // set when the window loses focus / the app goes to background; the in-game menu consumes it


private:
    SDL_Joystick *joystick1;
    bool _used_keyboard;
    bool _start_latch;
    bool _show_btn_debug;
    int held_button_count;
    bool cheat_input_is_active;
    unsigned short cheat_input_count;
    short cheat_input_previous;
    std::vector<input_sequence> cheat_input_sequence;
    long held_button_timer;
    int default_keys_codes[BTN_COUNT];


};

#endif // INPUTLIB_H
