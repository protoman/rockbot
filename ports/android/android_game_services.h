#ifndef PLAY_GAME_SERVICES_H
#define PLAY_GAME_SERVICES_H

#ifdef ANDROID
#include <string>
#include <iostream>
#include <cstdlib>
#include <jni.h>
//#include <SDL_android.h>
#include <android/log.h>
#ifdef SDL2
#include <SDL2/SDL.h>
#else
#include <SDL_screenkeyboard.h>
#endif
#include "../../defines.h"
#include "../../file/file_io.h"
#include <sys/system_properties.h>

//### NDK ###//
/*
#include <gpg/android_initialization.h>
#include <gpg/android_platform_configuration.h>
#include <gpg/android_support.h>
*/

#define ANDROID_OS_BUILD_MODEL               "ro.product.model"

#define MARGIN_DIVISOR 3
#endif

class android_game_services
{
public:
    android_game_services();
#ifdef ANDROID
    // stores original size before setting a different size
    void init_android_button_size();
    void set_android_default_buttons_size(int size, int spacing);
    void set_touch_controls_visible(bool show);
    void crash_handler(std::string log);

private:
    void check_button_size(SDL_Rect &dest_size, SDL_Rect &default_size);


private:
     SDL_Rect original_dpad_pos;
     SDL_Rect original_pos_a;

#endif
};

#endif // PLAY_GAME_SERVICES_H
