#include "android_game_services.h"
#include "touch_layout.h"


#ifdef ANDROID

extern CURRENT_FILE_FORMAT::file_io fio;
//extern jobject activity_ref;

android_game_services::android_game_services()
{
    original_dpad_pos.x = 0;
    original_dpad_pos.y = 0;
    original_dpad_pos.w = 0;
    original_dpad_pos.h = 0;

    original_pos_a.x = 0;
    original_pos_a.y = 0;
    original_pos_a.w = 0;
    original_pos_a.h = 0;

    //gpg::AndroidPlatformConfiguration platform_configuration;
    //platform_configuration.SetActivity('activity_ref');
}

void android_game_services::crash_handler(std::string log_msg)
{
    //SDL_ANDROID_CrashHandler(log_msg.c_str());
}

void android_game_services::init_android_button_size()
{
    // get button 0 (A) and D-PAD as base to calc distance between buttons
    SDL_ANDROID_GetScreenKeyboardButtonPos(SDL_ANDROID_SCREENKEYBOARD_BUTTON_0, &original_pos_a);
    SDL_ANDROID_GetScreenKeyboardButtonPos(SDL_ANDROID_SCREENKEYBOARD_BUTTON_DPAD, &original_dpad_pos);
}

// the real screen, as SDL_ANDROID_SetScreenKeyboardButtonPos wants it (not the 320x240 of the game surface)
static void get_real_screen_size(int &w, int &h)
{
    w = 800; // Pelya's default
    h = 480;
    SDL_Rect **modes = SDL_ListModes(NULL, 0);
    if (modes != NULL && modes != (SDL_Rect **)-1 && modes[0] != NULL && modes[0]->w > 0 && modes[0]->h > 0) {
        w = modes[0]->w;
        h = modes[0]->h;
        return;
    }
    if (const char *env_w = std::getenv("DISPLAY_RESOLUTION_WIDTH")) {
        if (atoi(env_w) > 0) { w = atoi(env_w); }
    }
    if (const char *env_h = std::getenv("DISPLAY_RESOLUTION_HEIGHT")) {
        if (atoi(env_h) > 0) { h = atoi(env_h); }
    }
}

static void place_button(int button_id, const touch_layout::Rect &r)
{
    SDL_Rect pos = {(Sint16)r.x, (Sint16)r.y, (Uint16)r.w, (Uint16)r.h};
    SDL_ANDROID_SetScreenKeyboardButtonPos(button_id, &pos);
}

void android_game_services::set_android_default_buttons_size(int size, int spacing)
{
    touch_layout::Input in;
    get_real_screen_size(in.screen_w, in.screen_h);
    in.base_button_w = original_pos_a.w;
    in.base_button_h = original_pos_a.h;
    in.base_dpad_w = original_dpad_pos.w;
    in.base_dpad_h = original_dpad_pos.h;
    in.size = size;
    in.spacing = spacing;

    touch_layout::Layout l;
    if (touch_layout::layout(in, l) == false) {
        __android_log_print(ANDROID_LOG_WARN, "###ROCKBOT###", "touch controls: size[%d] or spacing[%d] not valid, layout unchanged", size, spacing);
        return;
    }
    __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "touch controls: size[%d], spacing[%d], screen %dx%d, button %dx%d (default %dx%d), dpad %dx%d",
                        size, spacing, in.screen_w, in.screen_h, l.a.w, l.a.h, original_pos_a.w, original_pos_a.h, l.dpad.w, l.dpad.h);

    place_button(SDL_ANDROID_SCREENKEYBOARD_BUTTON_4, l.start);
    place_button(SDL_ANDROID_SCREENKEYBOARD_BUTTON_5, l.r);
    place_button(SDL_ANDROID_SCREENKEYBOARD_BUTTON_DPAD, l.dpad);
    place_button(SDL_ANDROID_SCREENKEYBOARD_BUTTON_0, l.a);
    place_button(SDL_ANDROID_SCREENKEYBOARD_BUTTON_1, l.b);
    place_button(SDL_ANDROID_SCREENKEYBOARD_BUTTON_2, l.x);
    place_button(SDL_ANDROID_SCREENKEYBOARD_BUTTON_3, l.y);
}

void android_game_services::set_touch_controls_visible(bool show)
{
    //SDL_ANDROID_SetScreenKeyboardShown(show);
    /* Set screen keyboard transparency, 255 or SDL_ALPHA_OPAQUE is non-transparent, 0 or SDL_ALPHA_TRANSPARENT is transparent */
    if (show == true) {
        SDL_ANDROID_SetScreenKeyboardTransparency(SDL_ALPHA_OPAQUE*0.4);
    } else {
        SDL_ANDROID_SetScreenKeyboardTransparency(SDL_ALPHA_TRANSPARENT);
    }
}


#endif


