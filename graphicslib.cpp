#include <cstdlib>
#include <cstdio>
#ifdef SWITCH
#include "ports/switch/switch_platform.h"
#endif
#ifdef WII
#include "ports/ogc/ogc_platform.h"
#endif
#ifdef PSP
#include "ports/psp/psp_platform.h"
#endif
#include <iostream>
#include <cstring>
#include <vector>

using namespace std;


#include "defines.h"

#define LOAD_FILE_NUMBER_TRIES 4

extern std::string FILEPATH;
extern std::string GAMEPATH;

#include "aux_tools/stringutils.h"

#include "inputlib.h"
extern inputLib input;

#include "timerlib.h"
extern timerLib timer;

#include "soundlib.h"
extern soundLib soundManager;


#include "graphicslib.h"
#ifdef PS3
#include "ports/ps3/ps3_platform.h"
#endif
#include "aux_tools/replay.h"

#include "file/format.h"
extern CURRENT_FILE_FORMAT::st_save game_save;

extern CURRENT_FILE_FORMAT::file_game game_data;

extern graphicsLib_gSurface _explosion_surface;

extern CURRENT_FILE_FORMAT::file_io fio;

#define DEBUG_MSG_DELAY 5000

#include "file/file_io.h"
#include "class_config.h"
#include "strings_map.h"
#include "aux_tools/exception_manager.h"
#include "file/fio_diag.h"

#ifdef ANDROID
#include <android/log.h>
#endif

#define B sp[i - b]
#define D sp[i - (i>0?1:0)]
#define F sp[i + (i<wd?1:0)]
#define H sp[i + h]
#define E  sp[i]
#define E0 tp[i*2]
#define E1 tp[i*2 + 1]
#define E2 tp[i*2 + tpitch]
#define E3 tp[i*2 + 1 + tpitch]

// Static member initialization
bool graphicsLib::sdl_initialized = false;

/**
 * @brief Safely quit SDL, preventing multiple calls to SDLL_Quit() which can cause
 *        destroyed mutex crashes when threads are still running.
 *        This is especially important on Android where libhwui render threads
 *        may still be active during shutdown.
 */
void graphicsLib::safe_sdl_quit()
{
    if (sdl_initialized) {
//        printf("graphicsLib::safe_sdl_quit - Calling SDLL_Quit()\n");
        SDLL_Quit();
        sdl_initialized = false;
    } else {
//        printf("graphicsLib::safe_sdl_quit - SDLL_Quit() already called, skipping\n");
    }
}

graphicsLib::graphicsLib() : _show_stars(false), game_screen(NULL), _explosion_animation_timer(0), _explosion_animation_pos(0), _timer(0), font(NULL)
{

	tileset = NULL;
	stars_timer = 0;


	RES_DIFF_W = 0;
	RES_DIFF_H = 0;
    _debug_msg_pos = 0;

    color_keys[0].r = 55;
    color_keys[0].g = 255;
    color_keys[0].b = 0;

    color_keys[1].r = 255;
    color_keys[1].g = 0;
    color_keys[1].b = 255;

    color_keys[2].r = 0;
    color_keys[2].g = 255;
    color_keys[2].b = 255;

    _screen_resolution_adjust = st_position(0, 0);
}

graphicsLib::~graphicsLib()
{
}


static void text_cache_clear();

bool graphicsLib::initGraphics()
{
    text_cache_clear(); // the fonts are (re)loaded below: nothing rendered with the old ones may stay
	string filename;
    _video_filter = SharedData::get_instance()->game_config.video_filter;
    fflush(stdout);


#ifdef DREAMCAST
    if (SDLL_Init(SDL_INIT_VIDEO|SDL_INIT_JOYSTICK|SDL_INIT_TIMER) < 0 ) {
        std::cout << "ERROR: Unable to init SDL. Error: " << SDLL_GetError() << std::endl;
        graphicsLib::safe_sdl_quit();
		exit(-1);
    }
#else
	// GRAPHIC LIB
#ifdef PLAYSTATION2
    // The pad is handled by libpad (ports/ps2/ps2_pad.h): SDL's PS2 joystick
    // subsystem hangs during SDL_Init with the current SDK.
    if (SDLL_Init(SDL_INIT_VIDEO|SDL_INIT_TIMER|SDL_INIT_AUDIO) < 0 ) {
#else
    PS3_STEP("initGraphics: about to call SDL_Init (video, joystick, timer, audio)", NULL);
    if (SDLL_Init(SDL_INIT_VIDEO|SDL_INIT_JOYSTICK|SDL_INIT_TIMER|SDL_INIT_AUDIO) < 0 ) {
#endif
#ifdef SWITCH
        switch_platform::log("initGraphics: SDL_Init failed (%s)", SDLL_GetError());
#endif
        std::cout << "ERROR: Unable to init SDL. Error: " << SDLL_GetError() << std::endl;
        std::fflush(stdout);
        exception_manager::throw_general_exception(std::string("graphicsLib::initGraphics - Unable to init SDL."), SDLL_GetError());
    }
#endif
	sdl_initialized = true;
    PS3_STEP("initGraphics: SDL_Init done", NULL);

#if defined(WII)
    if (SDLL_NumJoysticks() <= 0) {
        ogc_platform::log("No joysticks found, exiting");
//        std::cout << "No joysticks found" << std::endl;
        fflush(stdout);

        graphicsLib::safe_sdl_quit();
        exit(-1);
    }
#endif
    PS3_STEP("initGraphics: about to init the joysticks", NULL);
	input.init_joystick();
    PS3_STEP("initGraphics: joysticks done, about to init TTF", NULL);

    fflush(stdout);

    // FONT

    SDLL_TTF_Init();
    PS3_STEP("initGraphics: TTF ready, about to open the font files", NULL);

    filename = GAMEPATH + std::string("/fonts/pressstart2p.ttf");
    filename = StringUtils::clean_filename(filename);

	char *buffer = new char[filename.size()+1];
	std::strcpy(buffer, filename.c_str());
#ifdef PSP
    if (!psp_platform::load_fonts(buffer, &font, &outline_font, &error_font, FONT_SIZE, FONT_SIZE_ERROR)) {
        delete[] buffer;
        return false;
    }
#else
    RWopsPtr *fileRW = SDLL_RWFromFile(buffer, "rb");
    RWopsPtr *fileOutlineRW = SDLL_RWFromFile(buffer, "rb");
    RWopsPtr *fileErrorRW = SDLL_RWFromFile(buffer, "rb");

    if (!fileRW || !fileOutlineRW || !fileErrorRW) {
		printf("ERROR::initGraphics - could not open '%s' font (rw=%p outline=%p error=%p sdl='%s')\n",
               buffer, (void*)fileRW, (void*)fileOutlineRW, (void*)fileErrorRW, SDLL_GetError());
#ifdef SWITCH
        switch_platform::log("initGraphics: cannot open font '%s' (%s)", buffer, SDLL_GetError());
#endif
        fflush(stdout);
        delete[] buffer;
		return false;
    } else {

        PS3_STEP("initGraphics: about to load the fonts", NULL);
        font = SDLL_TTF_OpenFontRW(fileRW, 1, FONT_SIZE);
        // outline-font
        outline_font = SDLL_TTF_OpenFontRW(fileOutlineRW, 1, FONT_SIZE);
        error_font = SDLL_TTF_OpenFontRW(fileErrorRW, 1, FONT_SIZE_ERROR);
        if (font == NULL || outline_font == NULL || error_font == NULL) {
            printf("ERROR::initGraphics - SDLL_TTF_OpenFont failed for '%s' (ttf='%s')\n",
                   buffer, SDLL_TTF_GetError());
#ifdef SWITCH
            switch_platform::log("initGraphics: TTF_OpenFont failed for '%s' (%s)", buffer, SDLL_TTF_GetError());
#endif
            fflush(stdout);
            delete[] buffer;
            return false;
        }
#if !defined(DINGUX) && !defined(PSP) && !defined(POCKETGO)
        SDLL_TTF_SetFontOutline(outline_font, 1);
#endif
    }
#endif
    delete[] buffer;

    fflush(stdout);


	// GAME SCREEN
    PS3_STEP("initGraphics: fonts ready, about to hide the cursor and set the video mode", NULL);
    SDLL_ShowCursor( SDL_DISABLE );
#ifdef PC
    // Hardware acceleration hints for SDL 1.2
    SDLL_putenv((char*)"SDL_VIDEO_ALLOW_SCREENSAVER=0");
    SDLL_putenv((char*)"SDL_VIDEO_X11_VISUALID=32");
    SDLL_WM_SetCaption("RockBot", "RockBot");
#endif
    set_video_mode();
	// other loading methods
    fflush(stdout);

    load_shared_graphics();

    return true;
}

void graphicsLib::set_window_icon()
{
    std::string icon_filename = FILEPATH + "/images/icon_32px.png";
    RWopsPtr *rwop = SDLL_RWFromFile(icon_filename.c_str(), "rb");
    if (rwop) {
        SDL_Surface* icon_img = SDLL_IMG_Load_RW(rwop, 1);
        if (icon_img != NULL) {
            SDLL_WM_SetIcon(icon_img, NULL);
        }
    } else {
        std::cout << "ERROR::graphicsLib::initGraphics(set-window-icon): rwop for [" << icon_filename << "] is NULL " << std::endl;
    }
}

void graphicsLib::update_screen_mode()
{
#ifdef PS3
    game_screen_scaled = SDLL_SetVideoMode(1280, 720, VIDEO_MODE_COLORS, SDL_SWSURFACE | SDL_DOUBLEBUF | SDL_FULLSCREEN);
    return;
#endif
    if (SharedData::get_instance()->game_config.video_fullscreen == false) {
        scale_int = SharedData::get_instance()->game_config.scale_int;
        if (scale_int < 1) {
            scale_int = 1;
        }
        game_screen_scaled = SDLL_SetVideoMode(RES_W*scale_int, RES_H*scale_int, VIDEO_MODE_COLORS, SDL_HWSURFACE | SDL_DOUBLEBUF | SDL_RESIZABLE);
    } else {
        game_screen_scaled = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_HWSURFACE | SDL_DOUBLEBUF | SDL_FULLSCREEN);
    }
}

void graphicsLib::load_shared_graphics()
{
    PS3_STEP("enter: graphicsLib::load_shared_graphics", NULL);
    std::string filename = GAMEPATH + "shared/images/config_bg.png";
    surfaceFromFile(filename, &config_menu);

    std::string filename_got_weapon = GAMEPATH + "shared/images/got_weapon_bg.png";
    surfaceFromFile(filename_got_weapon, &got_weapon_background);

    water_tile = SDLSurfaceFromFile(GAMEPATH + "/shared/images/water_tile.png");
    if (water_tile) {
        SDLL_SetAlpha(water_tile, SDL_SRCALPHA, 120);
    }
    _config_menu_pos.x = 0;

    filename = GAMEPATH + "shared/images/backgrounds/weapon_tooltip.png";
    surfaceFromFile(filename, &_weapn_tooltip_bg);

}

void graphicsLib::preload()
{
    PS3_STEP("enter: graphicsLib::preload", NULL);
    load_icons();
    preload_faces();
    preload_images();
    preload_anim_tiles();
}


void graphicsLib::updateScreen()
{
	if (!game_screen) {
        std::cout << "ERROR::updateScreen game_screen is NULL\n";
		return;
    }

    if (replay::enabled()) { // test replay: presenting the screen takes time (screens that wait for a button rely on it)
        replay::advance(4);
    }
    if (replay::enabled()) { // ROCKBOT_FRAME_DUMP: save the picture about to be presented (tests/replay/compare_frames.sh)
        const char *dump_file = replay::frame_dump_path();
        if (dump_file != NULL) {
            SDL_SaveBMP(game_screen, dump_file);
        }
    }

    if (_show_stars == true) {
        anim_stars(); /// @TODO - move to draw class
    }

    /*
    // clear non-used areasfor when screen is greater than game-size
    if (game_screen->w > RES_W) {
        clear_area_no_adjust(0, 0, _screen_resolution_adjust.x, game_screen->h, 0, 0, 0);
        clear_area_no_adjust(_screen_resolution_adjust.x+RES_W, 0, _screen_resolution_adjust.x, game_screen->h, 0, 0, 0);
    }
    if (game_screen->h > RES_H) {
        clear_area_no_adjust(0, 0, game_screen->w, _screen_resolution_adjust.y, 0, 0, 0);
        clear_area_no_adjust(0, _screen_resolution_adjust.y + RES_H, game_screen->w, _screen_resolution_adjust.y, 0, 0, 0);
    }
    */

    if (_screen_resolution_adjust.x > 0 || _screen_resolution_adjust.y > 0) {
        copyArea(st_position(-_screen_resolution_adjust.x, -_screen_resolution_adjust.y), &_screen_border, &gameScreen);
    }

#ifdef PS3
    if (game_screen_scaled == NULL) {
        SDLL_Flip(game_screen);
        return;
    }
    {
        const int scale = 3; // 320x240 -> 960x720, centered on 1280x720
        SDL_Rect origin_rect = {0, 0, RES_W, RES_H};
        SDL_Rect dest_rect;
        dest_rect.w = RES_W * scale;
        dest_rect.h = RES_H * scale;
        dest_rect.x = (game_screen_scaled->w - dest_rect.w) / 2;
        dest_rect.y = (game_screen_scaled->h - dest_rect.h) / 2;
        const unsigned long long t_fill = ps3_platform::timebase();
        unsigned long long t_stretch = 0;
        if (dest_rect.x >= 0 && dest_rect.y >= 0 && dest_rect.x + dest_rect.w <= game_screen_scaled->w && dest_rect.y + dest_rect.h <= game_screen_scaled->h) {
            // black only around the enlarged picture (the picture itself covers the rest), then the enlargement in integer code
            const Uint32 black = SDLL_MapRGB(game_screen_scaled, 0, 0, 0);
            SDL_Rect left = {0, 0, (Uint16)dest_rect.x, (Uint16)game_screen_scaled->h};
            SDL_Rect right = {(Sint16)(dest_rect.x + dest_rect.w), 0, (Uint16)(game_screen_scaled->w - dest_rect.x - dest_rect.w), (Uint16)game_screen_scaled->h};
            SDL_Rect top = {(Sint16)dest_rect.x, 0, (Uint16)dest_rect.w, (Uint16)dest_rect.y};
            SDL_Rect bottom = {(Sint16)dest_rect.x, (Sint16)(dest_rect.y + dest_rect.h), (Uint16)dest_rect.w, (Uint16)(game_screen_scaled->h - dest_rect.y - dest_rect.h)};
            if (left.w > 0) { SDL_FillRect(game_screen_scaled, &left, black); }
            if (right.w > 0) { SDL_FillRect(game_screen_scaled, &right, black); }
            if (top.h > 0) { SDL_FillRect(game_screen_scaled, &top, black); }
            if (bottom.h > 0) { SDL_FillRect(game_screen_scaled, &bottom, black); }
            t_stretch = ps3_platform::timebase();
            if (SDLL_ScaleInteger(game_screen, RES_W, RES_H, game_screen_scaled, dest_rect.x, dest_rect.y, scale) == false) {
                SDLL_SoftStretch(game_screen, &origin_rect, game_screen_scaled, &dest_rect);
            }
        } else {
            SDL_FillRect(game_screen_scaled, NULL, SDLL_MapRGB(game_screen_scaled, 0, 0, 0));
            t_stretch = ps3_platform::timebase();
            SDLL_SoftStretch(game_screen, &origin_rect, game_screen_scaled, &dest_rect);
        }
        ps3_platform::perf_note(ps3_platform::PERF_FILL, t_stretch - t_fill);
        ps3_platform::perf_note(ps3_platform::PERF_STRETCH, ps3_platform::timebase() - t_stretch);
    }
    SDLL_Flip(game_screen_scaled);
#elif defined(PC)
    // while the user drags the window border, resizing the window from here (every event) makes it jump and drops the grab:
    // wait until no resize event came for a moment
    bool resize_settled = (timer.getTimer() - SharedData::get_instance()->last_window_resize_ms) > 300;
    if (SharedData::get_instance()->changed_window_size == true && resize_settled == true && !SharedData::get_instance()->game_config.video_fullscreen) {
        double scale = SharedData::get_instance()->scaleX;
        if (SharedData::get_instance()->scaleY < scale) {
            scale = SharedData::get_instance()->scaleY;
        }
        scale_int = (int)scale;
        if (scale_int < 1) {
            scale_int = 1;
        }
        SharedData::get_instance()->game_config.scale_int = scale_int;
        fio.save_config(SharedData::get_instance()->game_config);
        game_screen_scaled = SDLL_SetVideoMode(RES_W*scale, RES_H*scale, VIDEO_MODE_COLORS, SDL_HWSURFACE | SDL_DOUBLEBUF | SDL_RESIZABLE);
        SharedData::get_instance()->changed_window_size = false;
    }
    if (game_screen_scaled == NULL) {
        SDLL_Flip(game_screen);
        return;
    }
    if (scale_int != 1) {
        //SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect
        SDL_Rect origin_rect = {0, 0, RES_W, RES_H};
        Uint16 scalex_int = RES_W*scale_int;
        Uint16 scaley_int = RES_H*scale_int;
        SDL_Rect dest_rect = {0, 0, scalex_int, scaley_int};
        if (SDLL_ScaleInteger(game_screen, RES_W, RES_H, game_screen_scaled, 0, 0, scale_int) == false) {
            SDLL_SoftStretch(game_screen, &origin_rect, game_screen_scaled, &dest_rect);
        }
    } else {
        copySDLArea(st_rectangle(0, 0, RES_W, RES_H), st_position(0, 0), game_screen, game_screen_scaled, true);
    }
    SDLL_Flip(game_screen_scaled);
#else
    SDLL_Flip(game_screen);
#endif

#ifdef WII
    {   // frames per second in the boot log (every 2 s)
        static Uint32 window_start = 0;
        static unsigned frames = 0;
        Uint32 now = SDLL_GetTicks();
        if (window_start == 0) {
            window_start = now;
        }
        frames++;
        if (now - window_start >= 2000) {
            ogc_platform::log("perf: %u frames in %u ms = %u fps", frames, (unsigned)(now - window_start), (unsigned)(frames * 1000 / (now - window_start)));
            window_start = now;
            frames = 0;
        }
    }
#endif
}





SDL_Surface *graphicsLib::SDLSurfaceFromFile(const std::string& filename)
{
	RWopsPtr *rwop;
	SDL_Surface *spriteCopy;

    std::string clean_filename = StringUtils::clean_filename(filename);
    PS3_STEP("image", clean_filename.c_str());
    rwop = SDLL_RWFromFile(clean_filename.c_str(), "rb");

    if (!rwop) {
        std::cout << "ERROR::SDLSurfaceFromFile - Error in graphicsLib::SDLSurfaceFromFile - file '" << clean_filename << "' not found\n";
        fio_diag::report_open_failed("SDLSurfaceFromFile", clean_filename, "rb", 0, true, false);
        return NULL;
    }
    spriteCopy = SDLL_IMG_Load_RW(rwop, 1);
    if (spriteCopy == NULL) {
        std::cout << "ERROR::::SDLSurfaceFromFile - Error on SDLL_IMG_Load_RW, could not load image '" << clean_filename << "'. Details: " << SDLL_IMG_GetError() << std::endl;
        fio_diag::say("ERROR: SDLSurfaceFromFile: '%s' opens but is not a readable image: %s", clean_filename.c_str(), SDLL_IMG_GetError());
        fflush(stdout);
        return NULL;
    }
    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        SDLL_FreeSurface(spriteCopy);
        return NULL;
    }

    PS3_STEP("   image decoded, converting to the screen format", NULL);
    SDL_Surface *res_surface = SDLL_DisplayFormat(spriteCopy);
    SDLL_FreeSurface(spriteCopy);
    PS3_STEP("   image ready", NULL);
    if (res_surface == NULL) {
        std::cout << "ERROR::::SDLSurfaceFromFile - DisplayFormat failed for '" << clean_filename << "'\n";
        fflush(stdout);
        return NULL;
    }
#if !defined(SDL3) && !defined(PS3) // PS3: left out until checked on a console (the stage showed all white there)
    // Art exported with color management (gamma/sRGB chunks) can have a background that is close to the
    // colorkey but not equal (e.g. 72,126,124 instead of 75,125,125), which then shows as an opaque box.
    // If the top-left pixel is within a small distance of the key, that exact color is the key for this image.
    if (res_surface->format->BytesPerPixel == 4 && res_surface->w > 0 && res_surface->h > 0) {
        SDLL_LockSurface(res_surface);
        const SDL_PixelFormat *fmt = res_surface->format;
        const Uint32 rgb_mask = fmt->Rmask | fmt->Gmask | fmt->Bmask;
        const Uint32 corner = *(const Uint32 *)res_surface->pixels & rgb_mask;
        const int cr = (int)((corner & fmt->Rmask) >> fmt->Rshift);
        const int cg = (int)((corner & fmt->Gmask) >> fmt->Gshift);
        const int cb = (int)((corner & fmt->Bmask) >> fmt->Bshift);
        const int tolerance = 8;
        const Uint32 key_px = ((Uint32)COLORKEY_R << fmt->Rshift) | ((Uint32)COLORKEY_G << fmt->Gshift) | ((Uint32)COLORKEY_B << fmt->Bshift);
        if (corner != key_px && std::abs(cr - COLORKEY_R) <= tolerance && std::abs(cg - COLORKEY_G) <= tolerance &&
            std::abs(cb - COLORKEY_B) <= tolerance) {
            for (int y = 0; y < res_surface->h; y++) {
                Uint32 *row = (Uint32 *)((Uint8 *)res_surface->pixels + (size_t)y * res_surface->pitch);
                for (int x = 0; x < res_surface->w; x++) {
                    if ((row[x] & rgb_mask) == corner) {
                        row[x] = (row[x] & ~rgb_mask) | key_px;
                    }
                }
            }
        }
        SDLL_UnlockSurface(res_surface);
    }
#endif
    SDLL_SetColorKey(res_surface, SDL_SRCCOLORKEY, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));

    return res_surface;
}


void graphicsLib::surfaceFromFile(const std::string& filename, struct graphicsLib_gSurface* res)
{
    if (res == NULL) {
        return;
    }
    res->freeGraphic();
    // try a few times to load the file to prevent intermitent errors //
    for (int i=0; i<LOAD_FILE_NUMBER_TRIES; i++) {
        res->set_surface(SDLSurfaceFromFile(filename));
        if (res->get_surface() != NULL) {
            break;
        }
    }
    if (res->get_surface() == NULL) {
        std::string clean_filename = StringUtils::clean_filename(filename);
        std::cout << "ERROR::surfaceFromFile - error loading file: '" << clean_filename << "'" << std::endl;
        _debug_msg_pos = 1;
        show_debug_msg(clean_filename);
        _debug_msg_pos = 0;
        fflush(stdout);
        timer.delay(1000);
        show_debug_msg("EXIT #05");
        exception_manager::throw_file_not_found_exception(std::string("graphicsLib::surfaceFromFile"), clean_filename);
    } else {
        if (res->get_surface() != NULL) {
            res->width = res->get_surface()->w;
            res->height = res->get_surface()->h;
        }
    }
}

void graphicsLib::loadTileset(std::string file)
{
    PS3_STEP("enter: graphicsLib::loadTileset", NULL);
    PS3_STEP("loadTileset", file.c_str());
    string filename = FILEPATH + "images/tilesets/" + file;

    if (tileset != NULL) {
        SDLL_FreeSurface(tileset);
    }

	tileset = SDLSurfaceFromFile(filename);
	if (tileset == NULL) {
        cout << "ERROR::GRAPHLIB::loadTileset: Could not find file '" << filename << "'\n";
        show_debug_msg("EXIT #06");
        exception_manager::throw_file_not_found_exception(std::string("graphicsLib::loadTileset"), filename);
	}
}


void graphicsLib::copySDLArea(struct st_rectangle origin_rectangle, struct st_position destiny_pos, SDL_Surface* surfaceOrigin, SDL_Surface* surfaceDestiny, bool fix_colors=true)
{
    UNUSED(fix_colors);

    if (!surfaceOrigin) {
        std::cout << "copySDLArea - ERROR surfaceOrigin is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.1.0");
        return;
    }
    if (!surfaceDestiny) {
        std::cout << "copySDLArea - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.1.1");
        return;
    }
    copySDLPortion(origin_rectangle, st_rectangle(destiny_pos.x, destiny_pos.y, origin_rectangle.w, origin_rectangle.h), surfaceOrigin, surfaceDestiny);
}

void graphicsLib::copySDLPortion(st_rectangle original_rect, st_rectangle destiny_rect, SDL_Surface *surfaceOrigin, SDL_Surface *surfaceDestiny)
{
    SDL_Rect src, dest;
    src.x = original_rect.x;
    src.y = original_rect.y;
    src.w = original_rect.w;
    src.h = original_rect.h;
    dest.x = destiny_rect.x;
    dest.y = destiny_rect.y;
    dest.w = destiny_rect.w;
    dest.h = destiny_rect.h;

    if (!surfaceOrigin) {
        cout << "copySDLArea - ERROR surfaceOrigin is NULL\n";
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "ERROR surfaceOrigin is NULL");
#endif
        show_debug_msg("ERROR #20");
        return;
    }
    if (!surfaceDestiny) {
        std::cout << "copySDLPortion - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "ERROR surfaceDestiny is NULL");
#endif
        show_debug_msg("ERROR #21");
        return;
    }

    if (src.x >= surfaceOrigin->w || (src.x+src.w) > surfaceOrigin->w) {
        fflush(stdout);
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "Invalid X portion <<\n");
#endif
        return;
    }
    if (src.y >= surfaceOrigin->h || (src.y+src.h) > surfaceOrigin->h) {
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "Invalid Y portion <<\n");
#endif
        return;
    }

    if (surfaceDestiny == game_screen) { // if painting on game_screen, use position adjusts
        dest.x += _screen_resolution_adjust.x;
        dest.y += _screen_resolution_adjust.y;
    }

    SDLL_BlitSurface(surfaceOrigin, &src, surfaceDestiny, &dest);
}

void graphicsLib::copy_gamescreen_area(st_rectangle origin_rectangle, st_position pos, graphicsLib_gSurface *surfaceDestiny)
{
    origin_rectangle.x += _screen_resolution_adjust.x;
    origin_rectangle.y += _screen_resolution_adjust.y;
    copyArea(origin_rectangle, pos, &gameScreen, surfaceDestiny);
}

void graphicsLib::copyArea(struct st_rectangle origin_rectangle, struct st_position pos, struct graphicsLib_gSurface* surfaceOrigin, struct graphicsLib_gSurface* surfaceDestiny)
{
    if (!surfaceDestiny->get_surface()) {
        std::cout << "copyArea - ERROR surfaceDestiny is NULL #1 - ignoring..." << std::endl;
        int a = 1;
        int b = a + 2;
        show_debug_msg("ERROR #21.3");
        return;
    }
    if (surfaceDestiny == &gameScreen) {
        pos.x += _screen_adjust.x;
        pos.y += _screen_adjust.y;
    }
    copySDLArea(origin_rectangle, pos, surfaceOrigin->get_surface(), surfaceDestiny->get_surface());
}


void graphicsLib::copyArea(struct st_position pos, struct graphicsLib_gSurface* surfaceOrigin, struct graphicsLib_gSurface* surfaceDestiny)
{
    if (!surfaceDestiny->get_surface()) {
        std::cout << "copyArea - ERROR surfaceDestiny is NULL #2 - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.4");
        return;
    }
    st_rectangle origin_rectangle(0, 0, surfaceOrigin->width, surfaceOrigin->height);
    copySDLArea(origin_rectangle, pos, surfaceOrigin->get_surface(), surfaceDestiny->get_surface());
}

void graphicsLib::copyAreaWithAdjust(struct st_position pos, struct graphicsLib_gSurface* surfaceOrigin, struct graphicsLib_gSurface* surfaceDestiny)
{
    if (!surfaceDestiny->get_surface()) {
        std::cout << "copyAreaWithAdjust - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.4");
        return;
    }
    int w = surfaceOrigin->width;
    int h = surfaceOrigin->height;
    st_rectangle origin_rectangle(0, 0, w, h);
    //pos.x += _screen_adjust.x;
    //pos.y += _screen_adjust.y;

    copySDLArea(origin_rectangle, pos, surfaceOrigin->get_surface(), surfaceDestiny->get_surface());
}

void graphicsLib::copyAreaWithAdjustAndAnimFrame(struct st_position pos, struct graphicsLib_gSurface* surfaceOrigin, struct graphicsLib_gSurface* surfaceDestiny, int frame)
{
    if (!surfaceDestiny->get_surface()) {
        std::cout << "copyAreaWithAdjust - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.4");
        return;
    }
    int w = surfaceOrigin->width/2;
    int h = surfaceOrigin->height;
    int origin_x = 0;
    if (frame == 1) {
        origin_x = surfaceOrigin->width/2;
    }
    st_rectangle origin_rectangle(origin_x, 0, w, h);
    copySDLArea(origin_rectangle, pos, surfaceOrigin->get_surface(), surfaceDestiny->get_surface());
}

void graphicsLib::placeTile(struct st_position pos_origin, struct st_position pos_destiny, struct graphicsLib_gSurface* gSurface)
{
    if (!gSurface->get_surface()) {
        std::cout << "placeTile - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.5");
        return;
    }
    struct st_rectangle origin_rectangle;

	origin_rectangle.x = pos_origin.x * TILESIZE;
	origin_rectangle.y = pos_origin.y * TILESIZE;

	origin_rectangle.w = TILESIZE;
    origin_rectangle.h = TILESIZE;


    // the screen shake (quake, train) is applied when drawing on the screen: baking it into the map's cached surface left
    // the map displaced after the shake ended, until the cache was redrawn
    if (gSurface == &gameScreen) {
        pos_destiny.x += _screen_adjust.x;
        pos_destiny.y += _screen_adjust.y;
    }
    copySDLArea(origin_rectangle, pos_destiny, tileset, gSurface->get_surface());
}

void graphicsLib::place_easymode_block_tile(st_position destiny, graphicsLib_gSurface& surface)
{
    if (&surface == &gameScreen) {
        destiny.x += _screen_adjust.x;
        destiny.y += _screen_adjust.y;
    }

    copySDLArea(st_rectangle(0, 0, TILESIZE, TILESIZE), destiny, _easymode_block.get_surface(), surface.get_surface());
}

void graphicsLib::place_hardmode_block_tile(st_position destiny, graphicsLib_gSurface &surface)
{
    if (&surface == &gameScreen) {
        destiny.x += _screen_adjust.x;
        destiny.y += _screen_adjust.y;
    }
    copySDLArea(st_rectangle(0, 0, TILESIZE, TILESIZE), destiny, _hardmode_block.get_surface(), surface.get_surface());
}

void graphicsLib::place_anim_tile(int anim_tile_id, st_position pos_destiny, struct graphicsLib_gSurface* dest_surface)
{

    if (anim_tile_id >= ANIM_TILES_SURFACES.size()) {
        std::cout << "place_anim_tile - ERROR Invalid anim-tile-id: " << anim_tile_id << " - ignoring..." << std::endl;
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "place_anim_tile - ERROR Invalid anim-tile-id[%d], ignoring.", anim_tile_id);
#endif
        return;
    }

    struct graphicsLib_gSurface* tile_ref = &ANIM_TILES_SURFACES.at(anim_tile_id);


    if (tile_ref->get_surface() == NULL) {
        std::cout << "place_anim_tile - ERROR surfaceDestiny is NULL for id " << anim_tile_id << " - ignoring..." << std::endl;
        char debug_msg[255];
        snprintf(debug_msg, sizeof(debug_msg), "EXIT:place_anim_tile[%d][%ld]", anim_tile_id, ANIM_TILES_SURFACES.size());
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "place_anim_tile - ERROR surfaceDestiny is NULL for id[%d]", anim_tile_id);
#endif
        show_debug_msg(debug_msg);
        return;
    }


    struct st_rectangle origin_rectangle;

    origin_rectangle.x = ANIM_TILES_TIMERS.at(anim_tile_id).frame_pos * TILESIZE;
    origin_rectangle.y = 0;
    origin_rectangle.w = TILESIZE;
    origin_rectangle.h = TILESIZE;

    if (dest_surface == &gameScreen) { // see placeTile
        pos_destiny.x += _screen_adjust.x;
        pos_destiny.y += _screen_adjust.y;
    }

    copySDLArea(origin_rectangle, pos_destiny, tile_ref->get_surface(), dest_surface->get_surface());

}

void graphicsLib::update_anim_tiles_timers()
{
    for (int anim_tile_id=0; anim_tile_id<ANIM_TILES_TIMERS.size(); anim_tile_id++) {
        if (ANIM_TILES_TIMERS.at(anim_tile_id).timer < timer.getTimer()) {
            ANIM_TILES_TIMERS.at(anim_tile_id).frame_pos++;
            if (ANIM_TILES_TIMERS.at(anim_tile_id).frame_pos >= ANIM_TILES_TIMERS.at(anim_tile_id).max_frames) {
                ANIM_TILES_TIMERS.at(anim_tile_id).frame_pos = 0;
            }
            ANIM_TILES_TIMERS.at(anim_tile_id).timer = timer.getTimer() + ANIM_TILES_TIMERS.at(anim_tile_id).frames_delay[ANIM_TILES_TIMERS.at(anim_tile_id).frame_pos];
        }
    }
}

void graphicsLib::place_3rd_level_tile(int origin_x, int origin_y, int dest_x, int dest_y)
{
    st_position pos_destiny(dest_x+_screen_adjust.x, dest_y+_screen_adjust.y);
    if (origin_x < -1) {
        int anim_tile_id = (origin_x * -1) - 2;
        place_anim_tile(anim_tile_id, pos_destiny, &graphLib.gameScreen);
        return;
    }

    struct st_rectangle origin_rectangle(origin_x*TILESIZE, origin_y*TILESIZE, TILESIZE, TILESIZE);

    if (origin_rectangle.x < 0 || origin_rectangle.x > tileset->w) {
        return;
    } else if (origin_rectangle.y < 0 || origin_rectangle.y> tileset->h) {
        return;
    }

    copySDLArea(origin_rectangle, pos_destiny, tileset, game_screen);
}



void graphicsLib::showSurface(struct graphicsLib_gSurface* surfaceOrigin)
{
    if (!game_screen) {
        std::cout << "showSurface - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.6");
        return;
    }
	struct st_rectangle origin_rectangle;
	struct st_position pos_destiny;

	origin_rectangle.x = 0;
	origin_rectangle.y = 0;
	origin_rectangle.w = RES_W;
	origin_rectangle.h = RES_H;
	pos_destiny.x = 0;
	pos_destiny.y = 0;
    //copySDLArea(origin_rectangle, pos_destiny, surfaceOrigin->gSurface, game_screen);
    showSurfacePortion(surfaceOrigin, origin_rectangle, st_rectangle(_screen_adjust.x, _screen_adjust.y, surfaceOrigin->width, surfaceOrigin->height));
}


void graphicsLib::showSurfaceRegion(struct graphicsLib_gSurface* surfaceOrigin, const struct st_rectangle origin_rectangle)
{
	struct st_position pos_destiny;

	pos_destiny.x = 0;
	pos_destiny.y = 0;
	showSurfaceRegionAt(surfaceOrigin, origin_rectangle, pos_destiny);
}

void graphicsLib::showSurfaceRegionAt(struct graphicsLib_gSurface* surfaceOrigin, const struct st_rectangle origin_rectangle, struct st_position pos_destiny)
{
    if (!game_screen) {
        std::cout << "showSurfaceRegionAt - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.4");
        return;
    }

    if (surfaceOrigin == NULL) {
        std::cout << "showSurfaceRegionAt - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #31.0");
        return;
    }

    copySDLArea(origin_rectangle, pos_destiny, surfaceOrigin->get_surface(), game_screen);
}

void graphicsLib::showSurfacePortion(graphicsLib_gSurface *surfaceOrigin, const st_rectangle origin_rect, st_rectangle destiny_rect)
{
    if (!game_screen) {
        std::cout << "showSurfacePortion - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.2");
        return;
    }
    copySDLPortion(origin_rect, destiny_rect, surfaceOrigin->get_surface(), game_screen);
}

// ********************************************************************************************** //
//                                                                                                //
// ********************************************************************************************** //
void graphicsLib::showSurfaceAt(struct graphicsLib_gSurface* surfaceOrigin, struct st_position pos, bool fix_colors=true)
{
    if (!game_screen) {
        std::cout << "showSurfaceAt - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("ERROR #21.7");
        return;
    }

	struct st_rectangle origin_rectangle;
	struct st_position pos_destiny;

    if (surfaceOrigin->get_surface() == NULL) {
		std::cout << "Error: no data in surfaceOrigin at graphicsLib::showSurfaceAt." << std::endl;
        show_debug_msg("ERROR #41.0");
        return;
	}

	origin_rectangle.x = 0;
	origin_rectangle.y = 0;
    origin_rectangle.w = surfaceOrigin->get_surface()->w;
    origin_rectangle.h = surfaceOrigin->get_surface()->h;
	pos_destiny.x = pos.x;
	pos_destiny.y = pos.y;

    copySDLArea(origin_rectangle, pos_destiny, surfaceOrigin->get_surface(), game_screen, fix_colors);
}

void graphicsLib::show_white_surface_at(graphicsLib_gSurface *surfaceOrigin, st_position pos)
{

    if (surfaceOrigin->get_surface() == NULL) {
        std::cout << "CRITICAL ERROR!" << std::endl;
        show_debug_msg("ERROR #41.1");
        return;
    }

    // create a new surface
    struct graphicsLib_gSurface tmp;
    initSurface(st_size(surfaceOrigin->width, surfaceOrigin->height), &tmp);
    copyArea(st_position(0, 0), surfaceOrigin, &tmp);
    //struct st_position pos, struct graphicsLib_gSurface* surfaceOrigin, struct graphicsLib_gSurface* surfaceDestiny
    showSurfaceAt(&tmp, pos, false);
}

// initSurface() turns the colour key on for every surface. A composed, fully painted layer (the scrolling
// background) has no pixel left with the key colour, so the key test on each pixel of every blit is wasted work:
// when no pixel matches, the key is switched off and the blit becomes a plain copy.
void graphicsLib::drop_unused_colorkey(struct graphicsLib_gSurface* gSurface)
{
#if !defined(SDL3) && !defined(PSP) && !defined(PS3)
    SDL_Surface *surface = gSurface != NULL ? gSurface->get_surface() : NULL;
    if (surface == NULL || game_screen == NULL || surface->format == NULL) {
        return;
    }
    const int bpp = surface->format->BytesPerPixel;
    if (bpp != 2 && bpp != 4) {
        return;
    }
    const Uint32 rgb_mask = surface->format->Rmask | surface->format->Gmask | surface->format->Bmask;
    const Uint32 key = SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B) & rgb_mask;
    SDLL_LockSurface(surface);
    bool found = false;
    for (int y = 0; y < surface->h && !found; y++) {
        const Uint8 *row = (const Uint8 *)surface->pixels + (size_t)y * surface->pitch;
        for (int x = 0; x < surface->w; x++) {
            const Uint32 px = (bpp == 4) ? ((const Uint32 *)row)[x] : ((const Uint16 *)row)[x];
            if ((px & rgb_mask) == key) {
                found = true;
                break;
            }
        }
    }
    SDLL_UnlockSurface(surface);
    if (!found) {
        SDLL_SetColorKey(surface, 0, 0);
    }
#else
    UNUSED(gSurface);
#endif
}

void graphicsLib::initSurface(struct st_size size, struct graphicsLib_gSurface* gSurface)
{
    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return;
    }

    gSurface->freeGraphic();
    SDL_Surface* temp_surface = NULL;
#ifdef PSP
    temp_surface = psp_platform::create_surface(size.width, size.height);
    if (!temp_surface) {
        psp_platform::log("initSurface FAILED %dx%d", (int)size.width, (int)size.height); // the log line itself shows free/largest block
        show_debug_msg("EXIT #21.INIT #1");
        show_debug_msg("EXIT #41.2");
        exception_manager::throw_general_exception(std::string("graphicsLib::initSurface #1"), "NO RAM?");
    }
#else
    SDL_Surface* rgb_surface = SDLL_CreateRGBSurface(SDL_SWSURFACE , size.width, size.height, VIDEO_MODE_COLORS, 0, 0, 0, 0);
    if (rgb_surface != NULL) {
        temp_surface = SDLL_DisplayFormat(rgb_surface);
        if (!temp_surface) {
            SDLL_FreeSurface(rgb_surface);
            show_debug_msg("EXIT #21.INIT #1");
            show_debug_msg("EXIT #41.2");
            exception_manager::throw_general_exception(std::string("graphicsLib::initSurface #1"), "NO RAM?");
        }
        SDLL_FreeSurface(rgb_surface);
    }
#endif

    if (temp_surface == NULL) {
        return;
    }

    SDLL_FillRect(temp_surface, NULL, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
    SDLL_SetColorKey(temp_surface, SDL_SRCCOLORKEY, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));

    gSurface->set_surface(temp_surface);


    if (gSurface->get_surface() == NULL) {
        show_debug_msg("EXIT #21.INIT #2");
        exception_manager::throw_general_exception(std::string("graphicsLib::initSurface #2"), "NO RAM?");
    }
	gSurface->width = size.width;
    gSurface->height = size.height;
}

void graphicsLib::clear_surface(graphicsLib_gSurface &surface)
{
    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return;
    }

    SDLL_FillRect(surface.get_surface(), NULL, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
    SDLL_SetColorKey(surface.get_surface(), SDL_SRCCOLORKEY, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
}


void graphicsLib::set_surface_alpha(int alpha, graphicsLib_gSurface& surface)
{
    if (surface.width <= 0 || surface.get_surface() == NULL) {
        return;
    }
    if (surface.is_rle_enabled == false) {
        SDLL_SetColorKey(surface.get_surface(), SDL_RLEACCEL|SDL_SRCCOLORKEY, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
        surface.is_rle_enabled = true;
    }
    SDLL_SetAlpha(surface.get_surface(), SDL_RLEACCEL|SDL_SRCALPHA, alpha);
}

void graphicsLib::set_surface_alpha(int alpha, graphicsLib_gSurface *surface)
{
    if (surface->width <= 0 || surface->get_surface() == NULL) {
        return;
    }
    if (surface->is_rle_enabled == false) {
        SDLL_SetColorKey(surface->get_surface(), SDL_RLEACCEL|SDL_SRCCOLORKEY, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
        surface->is_rle_enabled = true;
    }
    SDLL_SetAlpha(surface->get_surface(), SDL_RLEACCEL|SDL_SRCALPHA, alpha);
}

// Same as set_surface_alpha(), but never enables RLE: with SDL2, an RLE surface that has a colorkey and is drawn with alpha
// blending ignores the colorkey and draws the key colour as a solid box (seen on the PSP with the stage select cursor).
// Meant for small images; the full-screen fades keep using set_surface_alpha() (RLE) for speed.
void graphicsLib::set_surface_alpha_colorkey_no_rle(int alpha, graphicsLib_gSurface &surface)
{
    if (surface.width <= 0 || surface.get_surface() == NULL) {
        return;
    }
    SDLL_SetColorKey(surface.get_surface(), SDL_SRCCOLORKEY, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
    SDLL_SetAlpha(surface.get_surface(), SDL_SRCALPHA, alpha);
}

// For an image that is only blitted from now on (the foreground layers): the blit may keep a table of its visible pixels.
void graphicsLib::mark_surface_static(graphicsLib_gSurface *surface)
{
    if (surface == NULL || surface->width <= 0 || surface->get_surface() == NULL) {
        return;
    }
    SDLL_MarkStaticSurface(surface->get_surface());
}

// Undoes set_surface_alpha(): the same state the image has when it is loaded (colour key, no RLE, no blending). Setting alpha 255 is not
// the same: on SDL2 an RLE surface with a colour key drawn with alpha 255 shows the key colour as a solid box (the foreground clouds
// when the performance mode went back to low while playing).
void graphicsLib::set_surface_opaque_colorkey(graphicsLib_gSurface *surface)
{
    if (surface == NULL || surface->width <= 0 || surface->get_surface() == NULL) {
        return;
    }
    SDLL_SetOpaqueColorKey(surface->get_surface(), SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
    surface->is_rle_enabled = false;
}

void graphicsLib::set_surface_alpha_nocolorkey(int alpha, graphicsLib_gSurface &surface)
{
    SDLL_SetAlpha(surface.get_surface(), SDL_RLEACCEL|SDL_SRCALPHA, alpha);
}


struct graphicsLib_gSurface graphicsLib::surfaceFromRegion(struct st_rectangle rect_origin, struct graphicsLib_gSurface& originalSurface)
{

	struct st_position destiny_pos;

	destiny_pos.x = 0;
	destiny_pos.y = 0;
	struct graphicsLib_gSurface res;
	initSurface(st_size(rect_origin.w, rect_origin.h), &res);

    if (res.get_surface() == NULL) {
        std::cout << "surfaceFromRegion - ERROR surfaceDestiny is NULL - ignoring..." << std::endl;
        show_debug_msg("EXIT #21.8");
        exception_manager::throw_general_exception(std::string("graphicsLib::surfaceFromRegion"), "surfaceDestiny is NULL");
    }

    /// @NOTE: removed for optimization test
    copySDLArea(rect_origin, destiny_pos, originalSurface.get_surface(), res.get_surface());
    /// @NOTE: removed for optimization test
	return res;
}



void graphicsLib::blank_screen() {
    blank_screen(0, 0, 0);
}

void graphicsLib::blank_screen(int r, int g, int b)
{
    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return;
    }

    SDLL_FillRect(game_screen, NULL, SDLL_MapRGB(game_screen, r, g, b));
}

void graphicsLib::blank_surface(graphicsLib_gSurface &surface)
{
    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return;
    }

    SDLL_FillRect(surface.get_surface(), NULL, SDLL_MapRGB(game_screen, 0, 0, 0));
}
/*
 * http://www.zedwood.com/article/cpp-utf-8-mb_substr-function
 * code snippets are licensed under Creative Commons CC-By-SA 3.0 (unless otherwise specified)
*/
std::string graphicsLib::utf8_substr2(const std::string &str, int start, int length)
{
    int i,ix,j,realstart,reallength;
    if (length==0) return "";
    if (start<0 || length <0)
    {
        //find j=utf8_strlen(str);
        for(j=0,i=0,ix=str.length(); i<ix; i+=1, j++)
        {
            unsigned char c= str[i];
            if      (c>=0   && c<=127) i+=0;
            else if (c>=192 && c<=223) i+=1;
            else if (c>=224 && c<=239) i+=2;
            else if (c>=240 && c<=247) i+=3;
            else if (c>=248 && c<=255) return "";//invalid utf8
        }
        if (length !=INT_MAX && j+length-start<=0) return "";
        if (start  < 0 ) start+=j;
        if (length < 0 ) length=j+length-start;
    }

    j=0,realstart=0,reallength=0;
    for(i=0,ix=str.length(); i<ix; i+=1, j++)
    {
        if (j==start) { realstart=i; }
        if (j>=start && (length==INT_MAX || j<=start+length)) { reallength=i-realstart; }
        unsigned char c= str[i];
        if      (c>=0   && c<=127) i+=0;
        else if (c>=192 && c<=223) i+=1;
        else if (c>=224 && c<=239) i+=2;
        else if (c>=240 && c<=247) i+=3;
        else if (c>=248 && c<=255) return "";//invalid utf8
    }
    if (j==start) { realstart=i; }
    if (j>=start && (length==INT_MAX || j<=start+length)) { reallength=i-realstart; }

    return str.substr(realstart,reallength);
}



void graphicsLib::blank_area(short int x, short int y, short int w, short int h) {
    clear_area(x, y, w, h, 0, 0, 0);
}

void graphicsLib::blank_area(short x, short y, short w, short h, graphicsLib_gSurface &surface)
{
    clear_surface_area(x, y, w, h, 0, 0, 0, surface);
}

void graphicsLib::draw_rectangle(st_rectangle area, int r, int g, int b, int alpha)
{

    graphicsLib_gSurface transparent_area;
    graphLib.initSurface(st_size(area.w, area.h), &transparent_area);
    graphLib.clear_surface_area(0, 0, area.w, area.h, r, g, b, transparent_area);

    set_surface_alpha(alpha, transparent_area);
    showSurfaceAt(&transparent_area, st_position(area.x, area.y), false);

}


int graphicsLib::draw_progressive_text(short int x, short int y, const std::string &text, bool interrupt) {
    return draw_progressive_text(x, y, text, interrupt, 15);
}

int graphicsLib::draw_progressive_text(short x, short y, const std::string &text, bool interrupt, int delay)
{
    //SDL_Color font_color = {255,255,255};
    string temp_text;
    std::string temp_char;
    int text_x = 0;
    int text_y = 0;
    unsigned int i;

    if (!font) {
        printf("ERROR: no fount found - SDLL_TTF_OpenFont: %s\n", SDLL_TTF_GetError());
        show_debug_msg("EXIT #09");
        exception_manager::throw_file_not_found_exception(std::string("graphicsLib::draw_progressive_text, fount is NULL"), std::string(SDLL_TTF_GetError()));
    }

    for (i=0; i<text.size(); i++) {
        input.read_input();
        temp_char = utf8_substr2(text, i, 1);
        if (temp_char.length() == 0) { // "i" counts bytes but the substring counts characters: past the last character of a text with accents
            break;
        }

        temp_text = "";

        temp_text += temp_char;

        draw_text(text_x*9+x, text_y*11+y, temp_text);
        text_x++;
        if (temp_char.length() > 0 && temp_char.at(0) == '\n') {
                text_x = 0;
                text_y++;
        }
        updateScreen();
        if (interrupt == true) {
            if (input.wait_scape_time(delay) ==1) {
                return 1;
            }
        } else {
            timer.delay(delay);
        }
    }
    return 0;
}




void graphicsLib::draw_text(short int x, short int y, const std::string &text) {
    draw_text(x, y, text, st_color(250, 250, 250));
}

void graphicsLib::draw_text(short x, short y, const std::string &text, st_color color)
{
    if (text.length() <= 0) {
        return;
    }

    render_text(x, y, text, color, false);
}


void graphicsLib::draw_text(short x, short y, const std::string &text, graphicsLib_gSurface &surface)
{
    render_text(x, y, text, st_color(255, 255, 255), false);
}

void graphicsLib::draw_error_text(const std::string &text)
{
    SDL_Color font_color = {250, 250, 250, 255};
    SDL_Rect text_pos = {5, 10, 0, 0};
    int max_len = 42;
    int parts_n = text.length() / max_len;

    if (!error_font) {
        printf("ERROR: could not load font, message: %s\n", SDLL_TTF_GetError());
        show_debug_msg("EXIT #10");
        exception_manager::throw_file_not_found_exception(std::string("graphicsLib::draw_text, fount is NULL"), std::string(SDLL_TTF_GetError()));
    }

    for (int i=0; i<=parts_n; i++) {
        std::string sub_text = text.substr(i*max_len, max_len);
//        std::cout << "text.length[" << text.length() << "], parts_n[" << parts_n << "], i[" << i << "], sub_text[" << sub_text << "]" << std::endl;
#ifdef PSP
        SDL_Surface* textSF = psp_platform::render_error_text(error_font, sub_text.c_str(), font_color);
#else
        SDL_Surface* textSF = SDLL_TTF_RenderUTF8_Solid(error_font, sub_text.c_str(), font_color);
#endif
        if (!textSF) {
            continue;
        }
#ifdef PSP
        SDL_Surface* textSF_format = psp_platform::format_text_for_blit(textSF);
#else
        SDL_Surface* textSF_format = SDLL_DisplayFormat(textSF);
        SDLL_FreeSurface(textSF);
#endif
        if (!textSF_format) {
            continue;
        }
        SDLL_BlitSurface(textSF_format, 0, game_screen, &text_pos);
        SDLL_FreeSurface(textSF_format);
        text_pos.y += 10;
    }
}

void graphicsLib::draw_centered_text(short y, const std::string &text, st_color font_color)
{
    draw_centered_text(y, text, gameScreen, font_color);
}

void graphicsLib::draw_centered_text(short y, const std::string &text)
{
    draw_centered_text(y, text, gameScreen, st_color(TEXT_DEFAUL_COLOR_VALUE, TEXT_DEFAUL_COLOR_VALUE, TEXT_DEFAUL_COLOR_VALUE));
}

void graphicsLib::draw_centered_text(short y, const std::string &text, graphicsLib_gSurface &surface, st_color temp_font_color)
{
    render_text(0, y, text, temp_font_color, true);
}

// ---- cache of rendered strings -------------------------------------------------------------------------------------------------
// Every string used to be rendered by SDL_ttf twice (outline and fill), converted to the screen format, blitted and freed, at every
// call, also in a menu that draws the same twenty lines in every frame. The converted surfaces are kept now, per text and colour
// (least recently used ones go first). The cache is dropped when the screen surface changes (the surfaces are in its format); set
// ROCKBOT_NO_TEXT_CACHE=1 in the environment (desktop) to compare pictures with and without it.
struct text_cache_entry {
    SDL_Surface *outline;   // NULL when the platform draws no outline or it could not be made
    SDL_Surface *fill;
    unsigned long used;
};

#if defined(PSP) || defined(DINGUX) || defined(POCKETGO) || defined(PLAYSTATION2)
static const size_t TEXT_CACHE_MAX = 32;
#else
static const size_t TEXT_CACHE_MAX = 96;
#endif
static std::map<std::string, text_cache_entry> g_text_cache;
static unsigned long g_text_cache_tick = 0;
static SDL_Surface *g_text_cache_screen = NULL;

static void text_cache_clear()
{
    for (std::map<std::string, text_cache_entry>::iterator it = g_text_cache.begin(); it != g_text_cache.end(); ++it) {
        if (it->second.outline != NULL) {
            SDLL_FreeSurface(it->second.outline);
        }
        if (it->second.fill != NULL) {
            SDLL_FreeSurface(it->second.fill);
        }
    }
    g_text_cache.clear();
}

static bool text_cache_disabled()
{
    static int cached = -1;
    if (cached < 0) {
        const char *v = getenv("ROCKBOT_NO_TEXT_CACHE");
        cached = (v != NULL && v[0] != 0 && v[0] != '0') ? 1 : 0;
    }
    return cached == 1;
}

void graphicsLib::render_text(short x, short y, const std::string &text, st_color color, bool centered)
{
    SDL_Color font_color = {
        static_cast<Uint8>(color.r),
        static_cast<Uint8>(color.g),
        static_cast<Uint8>(color.b),
        255
    };
    x += _screen_resolution_adjust.x;
    y += _screen_resolution_adjust.y;
    SDL_Rect text_pos;
    text_pos.x = x;
    text_pos.y = y;
    text_pos.w = 0;
    text_pos.h = 0;

    if (!font) {
        printf("ERROR: could not load font, message: %s\n", SDLL_TTF_GetError());
        show_debug_msg("EXIT #10");
        exception_manager::throw_file_not_found_exception(std::string("graphicsLib::draw_text, fount is NULL"), std::string(SDLL_TTF_GetError()));
        // handle error
    }

    const bool use_cache = !text_cache_disabled() && game_screen != NULL;
    if (use_cache && g_text_cache_screen != game_screen) {
        text_cache_clear(); // the cached surfaces are in the format of another screen
        g_text_cache_screen = game_screen;
    }
    std::string key;
    std::map<std::string, text_cache_entry>::iterator found = g_text_cache.end();
    if (use_cache) {
        key.reserve(text.size() + 4);
        key.push_back((char)color.r);
        key.push_back((char)color.g);
        key.push_back((char)color.b);
        key.push_back('|');
        key += text;
        found = g_text_cache.find(key);
        if (found != g_text_cache.end()) {
            found->second.used = ++g_text_cache_tick;
        }
    }

    SDL_Surface *outline_surface = NULL;
    SDL_Surface *fill_surface = NULL;
    bool from_cache = (found != g_text_cache.end());
    if (from_cache) {
        outline_surface = found->second.outline;
        fill_surface = found->second.fill;
    } else {
#if !defined(DINGUX) && !defined(PSP) && !defined(POCKETGO)
        if (outline_font) {
            SDL_Color black = {0, 0, 0, 255};
            SDL_Surface* text_outlineSF = SDLL_TTF_RenderUTF8_Solid(outline_font, text.c_str(), black);

            if (text_outlineSF) {
                outline_surface = SDLL_DisplayFormat(text_outlineSF);
                SDLL_FreeSurface(text_outlineSF);
            }
        }
#endif

#ifdef PSP
        SDL_Surface* textSF = psp_platform::render_utf8_text(font, text.c_str(), font_color);
#else
        SDL_Surface* textSF = SDLL_TTF_RenderUTF8_Solid(font, text.c_str(), font_color);
#endif
        if (!textSF) {
            printf("ERROR: TTF render failed for '%s': %s\n", text.c_str(), SDLL_TTF_GetError());
            fflush(stdout);
            if (outline_surface != NULL) { // the outline was already drawn before the fill failed in the old code too
                if (centered == true && text.size() > 0) {
                    text_pos.x = RES_W/2 - outline_surface->w/2;
                }
                SDLL_BlitSurface(outline_surface, 0, game_screen, &text_pos);
                SDLL_FreeSurface(outline_surface);
            }
            return;
        }
        if (textSF->w <= 0 || textSF->h <= 0) {
            static int zero_w_logs = 0;
            if (zero_w_logs < 5) {
                printf("ERROR: TTF surface zero size for '%s' (w=%d h=%d err='%s')\n",
                       text.c_str(), textSF->w, textSF->h, SDLL_TTF_GetError());
                fflush(stdout);
                zero_w_logs++;
            }
            SDLL_FreeSurface(textSF);
            if (outline_surface != NULL) {
                if (centered == true && text.size() > 0) {
                    text_pos.x = RES_W/2 - outline_surface->w/2;
                }
                SDLL_BlitSurface(outline_surface, 0, game_screen, &text_pos);
                SDLL_FreeSurface(outline_surface);
            }
            return;
        }

#ifdef PSP
        fill_surface = psp_platform::format_text_for_blit(textSF);
#else
        fill_surface = SDLL_DisplayFormat(textSF);
        SDLL_FreeSurface(textSF);
#endif
        if (!fill_surface) {
            if (outline_surface != NULL) {
                if (centered == true && text.size() > 0) {
                    text_pos.x = RES_W/2 - outline_surface->w/2;
                }
                SDLL_BlitSurface(outline_surface, 0, game_screen, &text_pos);
                SDLL_FreeSurface(outline_surface);
            }
            return;
        }

        if (use_cache) { // keep both surfaces, making room first
            while (g_text_cache.size() >= TEXT_CACHE_MAX) {
                std::map<std::string, text_cache_entry>::iterator oldest = g_text_cache.begin();
                for (std::map<std::string, text_cache_entry>::iterator it = g_text_cache.begin(); it != g_text_cache.end(); ++it) {
                    if (it->second.used < oldest->second.used) {
                        oldest = it;
                    }
                }
                if (oldest->second.outline != NULL) {
                    SDLL_FreeSurface(oldest->second.outline);
                }
                if (oldest->second.fill != NULL) {
                    SDLL_FreeSurface(oldest->second.fill);
                }
                g_text_cache.erase(oldest);
            }
            text_cache_entry entry;
            entry.outline = outline_surface;
            entry.fill = fill_surface;
            entry.used = ++g_text_cache_tick;
            g_text_cache[key] = entry;
            from_cache = true; // from now on the cache owns both surfaces
        }
    }

    // the outline first, the text over it (the outline is centred on its own width, as before)
    if (outline_surface != NULL) {
        if (centered == true && text.size() > 0) {
            text_pos.x = RES_W/2 - outline_surface->w/2;
        }
        SDLL_BlitSurface(outline_surface, 0, game_screen, &text_pos);
    }
    text_pos.x = x;
    text_pos.y = y;
    text_pos.w = 0;
    text_pos.h = 0;
    if (centered == true && text.size() > 0) {
        text_pos.x = RES_W/2 - fill_surface->w/2;
    }
    SDLL_BlitSurface(fill_surface, 0, game_screen, &text_pos);

    if (from_cache == false) { // not cached: free them as before
        if (outline_surface != NULL) {
            SDLL_FreeSurface(outline_surface);
        }
        SDLL_FreeSurface(fill_surface);
    }
}



Uint8 graphicsLib::getColorNumber(Uint8 r, Uint8 g, Uint8 b) {
    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return 0;
    }

    return SDLL_MapRGB(game_screen, r, g, b);
}


void graphicsLib::drawCursor(st_position pos) {

    //std::cout << "drawCursor - x: " << pos.x << ", y: " << pos.y << std::endl;
	draw_text(pos.x, pos.y, ">");
}

void graphicsLib::eraseCursor(st_position pos) {
    clear_area(pos.x, pos.y, CURSOR_SPACING, CURSOR_SPACING, CONFIG_BGCOLOR_R, CONFIG_BGCOLOR_G, CONFIG_BGCOLOR_B);
}

void graphicsLib::eraseCursorWithBG(int pick_n, st_position dest)
{
    restore_picker_bg(0, pick_n*CURSOR_SPACING, CURSOR_SPACING, CURSOR_SPACING, dest.x, dest.y);
}

void graphicsLib::blink_screen(Uint8 r, Uint8 g, Uint8 b) {
	int i;
    struct graphicsLib_gSurface screen_copy;

    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return;
    }

	initSurface(st_size(gameScreen.width, gameScreen.height), &screen_copy);
	copyArea(st_position(0, 0), &gameScreen, &screen_copy);

	for (i=0; i<4; i++) {
        SDLL_FillRect(game_screen, 0, SDLL_MapRGB(game_screen, r, g, b));

		updateScreen();
        timer.delay(80);

        SDLL_BlitSurface(screen_copy.get_surface(), 0, game_screen, 0);
		updateScreen();
        timer.delay(80);
    }
}

void graphicsLib::blink_surface_into_screen(struct graphicsLib_gSurface &surface)
{
    st_color color_white(235, 235, 235);
    st_color color_black(0, 0, 0);

    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return;
    }

    Uint32 key_n = SDLL_MapRGB(game_screen, color_black.r, color_black.g, color_black.b);
    for (int i=0; i<5; i++) {
        change_surface_color(key_n, color_white, &surface);
        showSurface(&surface);
        wait_and_update_screen(100);
        change_surface_color(key_n, color_black, &surface);
        showSurface(&surface);
        wait_and_update_screen(100);
    }
}

void graphicsLib::load_icons()
{
	struct graphicsLib_gSurface tmp;
    std::string filename = FILEPATH + "images/icons.png";

	// big icon
	surfaceFromFile(filename, &tmp);
    if (tmp.height == 0) {
        std::cout << "WARNING: graphicsLib::load_icons - icons.png failed to load, skipping." << std::endl;
        return;
    }
    int icon_size = tmp.height/2;
    weapon_icons.clear();
    for (int i=0; i<(tmp.width/(icon_size)); i++) {
        graphicsLib_gSurface new_surface = graphicsLib_gSurface();
        weapon_icons.push_back(new_surface);
        initSurface(st_size(icon_size, icon_size*2), &weapon_icons.at(weapon_icons.size()-1));
        copyArea(st_rectangle(i*icon_size, 0, icon_size, icon_size*2), st_position(0, 0), &tmp, &(weapon_icons.at(weapon_icons.size()-1)));
	}

	// small icons
    filename = FILEPATH + "images/icons_small.png";
	surfaceFromFile(filename, &tmp);

    small_weapon_icons.clear(); // loading the icons again appended a second copy (the big icons were already cleared)
    if (tmp.width > 0) {
    for (int i=0; i<(tmp.width/8); i++) {
		small_weapon_icons.push_back(graphicsLib_gSurface());
		initSurface(st_size(8, 8), &small_weapon_icons.at(small_weapon_icons.size()-1));
		copyArea(st_rectangle(i*8, 0, 8, 8), st_position(0, 0), &tmp, &(small_weapon_icons.at(small_weapon_icons.size()-1)));
	}
    }
    filename = FILEPATH + "images/icons_small_disabled.png";
    surfaceFromFile(filename, &tmp);
    small_weapon_icons_disabled.clear();
    if (tmp.width > 0) {
    for (int i=0; i<(tmp.width/8); i++) {
        small_weapon_icons_disabled.push_back(graphicsLib_gSurface());
        initSurface(st_size(8, 8), &small_weapon_icons_disabled.at(small_weapon_icons_disabled.size()-1));
        copyArea(st_rectangle(i*8, 0, 8, 8), st_position(0, 0), &tmp, &(small_weapon_icons_disabled.at(small_weapon_icons_disabled.size()-1)));
    }
    }


    filename = FILEPATH + "images/backgrounds/dialog.png";
    surfaceFromFile(filename, &dialog_surface);

    filename = FILEPATH + "images/backgrounds/btn_a.png";
    surfaceFromFile(filename, &_btn_a_surface);

    filename = FILEPATH + "images/tilesets/blocks/easymode.png";
    surfaceFromFile(filename, &_easymode_block);

    filename = FILEPATH + "images/tilesets/blocks/hardmode.png";
    surfaceFromFile(filename, &_hardmode_block);
}


void graphicsLib::draw_weapon_icon(short wpn_n, st_position point, bool active)
{
    st_position pos;
    int icon_size = weapon_icons.at(wpn_n).width;
    int spacer_h = icon_size+2;

    if (point.x == 0) {
        pos.x = WPN_COLUMN1_X;
    } else {
        pos.x = WPN_COLUMN2_X;
    }

    pos.y = WPN_COLUMN_Y-3+point.y*spacer_h;

    //std::cout << "### GRAPH::draw_weapon_icon - wpn_n: " << wpn_n<< ", point.x: " << point.x << ", point.y: " << point.y << ", pos.x: " << pos.x << ", pos.y: " << pos.y << std::endl;


    clear_area(pos.x, pos.y, icon_size, icon_size, 0, 0, 0);
    if (active == true) {
        showSurfaceRegionAt(&weapon_icons.at(wpn_n), st_rectangle(0, 0, icon_size, icon_size), pos);
    } else {
        showSurfaceRegionAt(&weapon_icons.at(wpn_n), st_rectangle(0, icon_size, icon_size, icon_size), pos);
    }
}

void graphicsLib::draw_small_weapon_icon_at(short weapon_n, st_position pos, bool active)
{
    if (weapon_n < 0 || weapon_n >= small_weapon_icons.size()) {
        return;
    }
    int icon_size = small_weapon_icons.at(weapon_n).width;
    if (active) {
        showSurfaceRegionAt(&small_weapon_icons.at(weapon_n), st_rectangle(0, 0, icon_size, icon_size), pos);
    } else {
        showSurfaceRegionAt(&small_weapon_icons_disabled.at(weapon_n), st_rectangle(0, 0, icon_size, icon_size), pos);
    }
}

void graphicsLib::draw_small_weapon_icon(short wpn_n, st_position pos, bool active)
{
    if (wpn_n < 0 || wpn_n >= small_weapon_icons.size()) {
        //std::cout << "DEBUG wpn_n[" << wpn_n << "], small_weapon_icons.size[" << small_weapon_icons.size() << "]" << std::endl;
        return;
    }
    int icon_size = small_weapon_icons.at(wpn_n).width;
    clear_area(pos.x, pos.y, icon_size, icon_size, 0, 0, 0);
    if (active == true) {
        showSurfaceRegionAt(&small_weapon_icons.at(wpn_n), st_rectangle(0, 0, icon_size, icon_size), pos);
    } else {
        showSurfaceRegionAt(&small_weapon_icons.at(wpn_n), st_rectangle(0, icon_size, icon_size, icon_size), pos);
    }

}

void graphicsLib::draw_weapon_tooltip_icon(short weapon_n, st_position position, bool disabled)
{
    if (weapon_n >= weapon_icons.size()) {
        return;
    }
    int icon_size = weapon_icons.at(weapon_n).width;
    if (disabled == true) {
        showSurfaceRegionAt(&weapon_icons.at(weapon_n), st_rectangle(0, 0, icon_size, icon_size), position);
    } else {
        showSurfaceRegionAt(&weapon_icons.at(weapon_n), st_rectangle(0, icon_size, icon_size, icon_size), position);
    }
}

void graphicsLib::draw_weapon_changed_tooltip(short weapon_n)
{
    if (weapon_n >= weapon_icons.size()) {
        return;
    }
    graphLib.showSurfaceAt(&_weapn_tooltip_bg, st_position(10, RES_H-30), false);
    draw_weapon_tooltip_icon(weapon_n, st_position(14, RES_H-22), true);
    std::string weapon_name(game_data.weapons[weapon_n].name);
    if (weapon_n == WEAPON_ITEM_COIL) {

        weapon_name = GameMediator::get_instance()->object_list.at(game_data.player_items[0]).name;
    } else if (weapon_n == WEAPON_ITEM_JET) {
        weapon_name = GameMediator::get_instance()->object_list.at(game_data.player_items[1]).name;
    } else if (weapon_n == WEAPON_ITEM_ETANK) {
        char crystal_msg[50];
        snprintf(crystal_msg, sizeof(crystal_msg), "%s [%d]", strings_map::get_instance()->get_ingame_string(strings_weapon_name_ETANK).c_str(), game_save.items.energy_tanks);
        weapon_name = std::string(crystal_msg);
    } else if (weapon_n == WEAPON_ITEM_WTANK) {
        char crystal_msg[50];
        snprintf(crystal_msg, sizeof(crystal_msg), "%s [%d]", strings_map::get_instance()->get_ingame_string(strings_weapon_name_WTANK).c_str(), game_save.items.weapon_tanks);
        weapon_name = std::string(crystal_msg);
    } else if (weapon_n == WEAPON_ITEM_STANK) {
        char crystal_msg[50];
        snprintf(crystal_msg, sizeof(crystal_msg), "%s [%d]", strings_map::get_instance()->get_ingame_string(strings_weapon_name_STANK).c_str(), game_save.items.special_tanks);
        weapon_name = std::string(crystal_msg);
    }
    graphLib.draw_text(34, RES_H-22, weapon_name);
}

void graphicsLib::draw_menu_item(int x_pos)
{
	graphicsLib_gSurface* spriteCopy;
    int x;

	if (x_pos == 0) {
        spriteCopy = &e_tank[0];
        x = 93;
	} else if (x_pos == 1) {
        spriteCopy = &w_tank[0];
        x = 117;
	} else {
        spriteCopy = &s_tank[0];
        x = 142;
	}
    copyArea(st_rectangle(0, 0, TILESIZE, TILESIZE), st_position(x, 199), spriteCopy, &gameScreen);
    //copyArea(st_position(x, 196), spriteCopy, &gameScreen);
}

void graphicsLib::erase_menu_item(int x_pos)
{
	graphicsLib_gSurface* spriteCopy;
	int x;

	if (x_pos == 0) {
		spriteCopy = &e_tank[1];
        x = 93;
	} else if (x_pos == 1) {
		spriteCopy = &w_tank[1];
        x = 117;
	} else {
		spriteCopy = &s_tank[1];
        x = 142;
	}
    copyArea(st_rectangle(0, 0, TILESIZE, TILESIZE), st_position(x, 199), spriteCopy, &gameScreen);
    //copyArea(st_position(x, 196), spriteCopy, &gameScreen);
}

/*
void graphicsLib::draw_weapon_menu_bg_old(short selected_weapon) {
    int pos_x = 130;

    showSurfaceAt(&ingame_menu, st_position((RES_W-ingame_menu.width)*0.5, (RES_H-ingame_menu.height)*0.5));

    showSurfaceAt(&player_image_big[game_save.selected_player], st_position(4, (RES_H-ingame_menu.height)*0.5+47));


    int config_text_pos_x = RES_W - 10 - (strings_map::get_instance()->get_ingame_string(strings_ingame_config).length()+4)*8;
    draw_text(config_text_pos_x, 22, strings_map::get_instance()->get_ingame_string(strings_ingame_config) + std::string(" (R)"));


    draw_text(pos_x, 60, strings_map::get_instance()->get_ingame_string(strings_weapon_selected)+":");

    std::string weapon_name = game_data.weapons[selected_weapon].name;

    if (selected_weapon == WEAPON_ITEM_COIL) {
        weapon_name = strings_map::get_instance()->get_ingame_string(strings_weapon_name_COIL);
    } else if (selected_weapon == WEAPON_ITEM_JET) {
        weapon_name = strings_map::get_instance()->get_ingame_string(strings_weapon_name_JET);
    } else if (selected_weapon == WEAPON_ITEM_ETANK) {
        weapon_name = strings_map::get_instance()->get_ingame_string(strings_weapon_name_ETANK);
    } else if (selected_weapon == WEAPON_ITEM_WTANK) {
        weapon_name = strings_map::get_instance()->get_ingame_string(strings_weapon_name_WTANK);
    } else if (selected_weapon == WEAPON_ITEM_STANK) {
        weapon_name = strings_map::get_instance()->get_ingame_string(strings_weapon_name_STANK);
    }

    draw_text(pos_x+60, 60, weapon_name);

    // POS d-pad: 134, 195 (12x12 size)
    // pos change weapon should be 150, 192, leave-stage should be 150x210
    draw_text(150, 197,  strings_map::get_instance()->get_ingame_string(strings_weapon_menu_CHANGE_WEAPON));
    draw_text(150, 214,  strings_map::get_instance()->get_ingame_string(strings_ingame_leavestage));

    draw_text(pos_x, 80,  strings_map::get_instance()->get_ingame_string(strings_weapon_menu_TANKS)+":");
    std::stringstream ss;
    ss.str(std::string());
    ss << "0" << (short)game_save.items.energy_tanks;
    draw_text(290, 80, ss.str());


    if (game_save.armor_pieces[ARMOR_TYPE_LEGS] == true) {
        draw_text(pos_x, 100, strings_map::get_instance()->get_ingame_string(strings_weapon_menu_BOOTS) + ": " + strings_map::get_instance()->get_ingame_string(strings_weapon_menu_PART_ENHANCED));
    } else {
        draw_text(pos_x, 100, strings_map::get_instance()->get_ingame_string(strings_weapon_menu_BOOTS) + ": " + strings_map::get_instance()->get_ingame_string(strings_weapon_menu_PART_NORMAL));
    }
    if (game_save.armor_pieces[ARMOR_TYPE_BODY] == true) {
        draw_text(pos_x, 120, strings_map::get_instance()->get_ingame_string(strings_weapon_menu_ARMOR) + ": " + strings_map::get_instance()->get_ingame_string(strings_weapon_menu_PART_ENHANCED));
    } else {
        draw_text(pos_x, 120, strings_map::get_instance()->get_ingame_string(strings_weapon_menu_ARMOR) + ": " + strings_map::get_instance()->get_ingame_string(strings_weapon_menu_PART_NORMAL));
    }
    if (game_save.armor_pieces[ARMOR_TYPE_ARMS] == true) {
        draw_text(pos_x, 140, strings_map::get_instance()->get_ingame_string(strings_weapon_menu_WEAPON) + ": " + strings_map::get_instance()->get_ingame_string(strings_weapon_menu_PART_ENHANCED));
    } else {
        draw_text(pos_x, 140, strings_map::get_instance()->get_ingame_string(strings_weapon_menu_WEAPON) + ": " + strings_map::get_instance()->get_ingame_string(strings_weapon_menu_PART_NORMAL));
    }


    updateScreen();
}
*/

void graphicsLib::scale2x(SDL_Surface* surface, SDL_Surface* dest, bool smooth_scale, int scale) const
{
    int i, j;
    int b, h;
    int bpp =
#ifdef SDL3
        SDL_GetPixelFormatDetails(surface->format)->bytes_per_pixel;
#else
        surface->format->BytesPerPixel;
#endif
    if (SDLL_MUSTLOCK(dest) != 0) {
        if (SDLL_LockSurface(dest) < 0) {
            fprintf(stderr, "dest locking failedn");
            return;
        }
    }

//    std::cout << "scale2x::smooth_scale: " << smooth_scale << ", bpp: " << bpp << std::endl;

        const int wd = ((dest->w / scale) < (surface->w)) ? (dest->w / scale) : (surface->w);
        const int hg = ((dest->h) < (surface->h*scale)) ? (dest->h / scale) : (surface->h);

	switch (bpp)
	{
	case 1:
	{
		int tpitch = dest->pitch;
		int spitch = surface->pitch;
		Uint8* tp = (Uint8*) dest->pixels;
		Uint8* sp = (Uint8*) surface->pixels;

		for (j = 0; j < hg; ++j)
		{
			b = j>0?spitch:0;
			h = j<hg?spitch:0;

			for (i = 0; i < wd; ++i)
			{
				if (B != H && D != F) {
					if (smooth_scale == true) {
						E0 = D == B ? D : E;
						E1 = B == F ? F : E;
						E2 = D == H ? D : E;
						E3 = H == F ? F : E;
					} else {
						E0 = E;
						E1 = E;
						E2 = E;
						E3 = E;
					}
				} else {
					E0 = E;
					E1 = E;
					E2 = E;
					E3 = E;
				}
			}
                        tp += scale*tpitch;
			sp += spitch;
		}

		break;
	}

	 case 2:
	 {
           int tpitch = dest->pitch / scale;
           int spitch = surface->pitch / scale;
	   Uint16* tp = (Uint16*) dest->pixels;
	   Uint16* sp = (Uint16*) surface->pixels;

       for (j = 0; j < hg; ++j)
       {
           b = j>0?spitch:0;
           h = j<hg?spitch:0;

           for (i = 0; i < wd; ++i)
           {
               if (B != H && D != F) {
                   if (smooth_scale == true) {
                       E0 = D == B ? D : E;
                       E1 = B == F ? F : E;
                       E2 = D == H ? D : E;
                       E3 = H == F ? F : E;
                   } else {
                       E0 = E;
                       E1 = E;
                       E2 = E;
                       E3 = E;
                   }
               } else {
                   E0 = E;
                   E1 = E;
                   E2 = E;
                   E3 = E;
               }
           }
           tp += 2*tpitch;
           sp += spitch;
       }

	   break;
	 }

     case 3:
    {
        int tpitch = dest->pitch;
               int spitch = surface->pitch;

               const int wd = ((dest->w / scale) < (surface->w))
                   ? (dest->w / scale) : (surface->w);

               const int hg = ((dest->h) < (surface->h*scale))
                   ? (dest->h) : (surface->h*scale);

               Uint8* tp = (Uint8*) dest->pixels;
               Uint8* sp = (Uint8*) surface->pixels;

               for (j = 0; j < hg; ++j)
               {
                 for (i = 0; i < 3 * wd; i += 3)
                 {
                   int i2 = i * scale;
                   tp[i2 + 0] = sp[i];
                   tp[i2 + 1] = sp[i + 1];
                   tp[i2 + 2] = sp[i + 2];
                   tp[i2 + 3] = sp[i];
                   tp[i2 + 4] = sp[i + 1];
                   tp[i2 + 5] = sp[i + 2];
                 }
                 tp += tpitch;
                 if (j % scale != 0)  sp += spitch;
               }

               break;
      }


	 case 4:
	 {
       int tpitch = dest->pitch / 4;
       int spitch = surface->pitch / 4;
	   Uint32* tp = (Uint32*) dest->pixels;
	   Uint32* sp = (Uint32*) surface->pixels;

       for (j = 0; j < hg; ++j)
       {
           b = j>0?spitch:0;
           h = j<hg?spitch:0;

           for (i = 0; i < wd; ++i)
           {
               if (B != H && D != F) {
                   if (smooth_scale == true) {
                       E0 = D == B ? D : E;
                       E1 = B == F ? F : E;
                       E2 = D == H ? D : E;
                       E3 = H == F ? F : E;
                   } else {
                       E0 = E;
                       E1 = E;
                       E2 = E;
                       E3 = E;
                   }
               } else {
                   E0 = E;
                   E1 = E;
                   E2 = E;
                   E3 = E;
               }
           }
           tp += scale*tpitch;
           sp += spitch;
       }


	   break;
	 }
	 default:
//	   std::cout << "Unsupported bitdepth.n(" << bpp << ")" << std::endl;
	   break;
	}


	if (SDLL_MUSTLOCK(dest) != 0)
	{
	 SDLL_UnlockSurface(dest);
	}
}


void graphicsLib::clear_area(short int x, short int y, short int w, short int h, short int r, short int g, short int b) {
    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return;
    }
    //std::cout << ">> graphicsLib::clear_area - x: " << x << ", w: " << w << std::endl;
	SDL_Rect dest;
    dest.x = x + _screen_resolution_adjust.x;
    dest.y = y + _screen_resolution_adjust.y;
	dest.w = w;
	dest.h = h;
    SDLL_FillRect(game_screen, &dest, SDLL_MapRGB(game_screen, r, g, b));
}

void graphicsLib::clear_area_alpha(short x, short y, short w, short h)
{
    if (game_screen == NULL || game_screen->format) {
        return;
    }
    SDL_Rect dest;
    dest.x = x + _screen_resolution_adjust.x;
    dest.y = y + _screen_resolution_adjust.y;
    dest.w = w;
    dest.h = h;
    SDLL_FillRect(game_screen, &dest, SDLL_MapRGBA(game_screen, 0xff, 0xff, 0x00, 0xff));
    //SDLL_FillRect(game_screen, &dest, SDLL_MapRGB(game_screen, r, g, b));
}

void graphicsLib::clear_area_no_adjust(short x, short y, short w, short h, short r, short g, short b)
{
    if (game_screen == NULL || SDLL_FormatIsNull(game_screen)) {
        return;
    }

    //std::cout << ">> graphicsLib::clear_area - x: " << x << ", w: " << w << std::endl;
    SDL_Rect dest;
    dest.x = x;
    dest.y = y;
    dest.w = w;
    dest.h = h;
    SDLL_FillRect(game_screen, &dest, SDLL_MapRGB(game_screen, r, g, b));
}

void graphicsLib::clear_surface_area(short int x, short int y, short int w, short int h, short int r, short int g, short int b, struct graphicsLib_gSurface& surface) const {
	SDL_Rect dest;

    if (surface.get_surface() == NULL || SDLL_FormatIsNull(surface.get_surface())) {
        return;
    }

    if (surface.get_surface() == gameScreen.get_surface()) {
        dest.x = x + _screen_resolution_adjust.x;
        dest.y = y + _screen_resolution_adjust.y;
    } else {
        dest.x = x;
        dest.y = y;
    }
	dest.w = w;
	dest.h = h;
    //int color_n = SDL_MapRGB(surface.gSurface->format, r, g, b);
    SDLL_FillRect(surface.get_surface(), &dest, SDLL_MapRGB(surface.get_surface(), r, g, b));
}

void graphicsLib::clear_surface_area_no_adjust(short x, short y, short w, short h, short r, short g, short b, graphicsLib_gSurface &surface) const
{
    if (surface.get_surface() == NULL || SDLL_FormatIsNull(surface.get_surface())) {
        return;
    }
    SDL_Rect dest;
    dest.x = x;
    dest.y = y;
    dest.w = w;
    dest.h = h;
    SDLL_FillRect(surface.get_surface(), &dest, SDLL_MapRGB(surface.get_surface(), r, g, b));
}


void graphicsLib::show_config_bg()
{
    showSurface(&config_menu);
}

void graphicsLib::show_got_weapon_bg()
{
    showSurface(&got_weapon_background);
}

void graphicsLib::show_config_bg_animation()
{
    int total = RES_H/2-15+1;
    for (int i=0; i<total; i+=2) {
        // top part
        int y = RES_H/2-i-15;
        int h = 15+i;
        int w = config_menu.width;
        copyArea(st_rectangle(0, 0, w, h), st_position(0, y), &config_menu, &gameScreen);

        // bottom_part
        y = config_menu.height-15-i;
        copyArea(st_rectangle(0, y, w, h), st_position(0, RES_H/2), &config_menu, &gameScreen);


        //std::cout << "y[" << y << "], h[" << h << "]" << std::endl;
        updateScreen();
        timer.delay(3);
    }
}


// position - 0: center, 1: top, 2: bottom
void graphicsLib::show_dialog(Uint8 position)
{
	int posX = (RES_W-dialog_surface.width)*0.5;
	int posY;

	if (position == 0) {
		posY = (RES_H-dialog_surface.height)*0.5;
	} else if (position == 1) {
		posY = 3;
	} else {
		posY = RES_H - dialog_surface.height - 25;
	}

	_dialog_pos.x = posX;
	_dialog_pos.y = posY;

	st_position bg_pos(posX, posY);
	copyArea(bg_pos, &dialog_surface, &gameScreen);
}

void graphicsLib::show_dialog_button(Uint8 position)
{
    int posX = (RES_W-dialog_surface.width)*0.5;
    int posY;

    if (position == 0) {
        posY = (RES_H-dialog_surface.height)*0.5;
    } else if (position == 1) {
        posY = 3;
    } else {
        posY = RES_H - dialog_surface.height - 25;
    }

    show_btn_a(st_position(posX+dialog_surface.width-_btn_a_surface.width-2-TILESIZE, posY+dialog_surface.height-_btn_a_surface.height-TILESIZE/2));
}

st_position graphicsLib::get_dialog_pos() const {
	return _dialog_pos;
}

void graphicsLib::draw_horizontal_hp_bar(short int y_adjust, short int right, short int hp, short int player_n, short max_hp) {
	short int x;
	short int r, g, b;
	// armas - coluna1: 42, 26, 182, coluna2: 26

	if (right == 0) {
		x = WPN_COLUMN1_X+18;
		r = 127;
		g = 11;
		b = 0;
	} else if (right == 1) {
		x = WPN_COLUMN2_X+18;
		r = 255;
		g = 102;
		b = 0;
	} else if (right == 2) {
		x = WPN_COLUMN1_X+18;
		r = 0;
		g = 0;
		b = 0;
	} else {
		x = WPN_COLUMN2_X+18;
		r = 0;
		g = 0;
		b = 0;
	}
	// border
	/*
	clear_area(weapon_menu_surface, x+1, y_adjust, 61, 2, 188, 188, 188);
	clear_area(weapon_menu_surface, x+1, y_adjust+7, 61, 2, 188, 188, 188);

	clear_area(weapon_menu_surface, x+1, y_adjust, 2, 9, 188, 188, 188);
	clear_area(weapon_menu_surface, x+60, y_adjust, 2, 9, 188, 188, 188);
	*/


	if (right < 2) {
		clear_area(x+1, 1+y_adjust, 61, 9, r, g, b);
	}

    draw_horizontal_hp_bar(st_position(x, y_adjust), hp, player_n, max_hp);

}

void graphicsLib::draw_explosion(st_position pos)
{
	st_size explosion_size(56, 56);
	int max_frames = 7;

	if (_explosion_animation_pos >= max_frames) {
		_explosion_animation_pos = 0;
	}

	int anim_pos = _explosion_animation_pos*explosion_size.width;

    showSurfaceRegionAt(&bomb_explosion_surface, st_rectangle(anim_pos, 0, explosion_size.width, explosion_size.height), pos);

	if (_explosion_animation_timer < timer.getTimer()) {
		_explosion_animation_pos++;
		_explosion_animation_timer = timer.getTimer() + PROJECTILE_DEFAULT_ANIMATION_TIME;
	}

}

void graphicsLib::show_debug_msg(string msg)
{
//    std::cout << "show_debug_msg - msg: " << msg << std::endl;
    std::fflush(stdout);
    clear_area(0, 0, RES_W, 50, 50, 50, 50);
    draw_error_text(msg);
    CURRENT_FILE_FORMAT::fio_strings fio_str;
    fio_str.log_error(msg);
    updateScreen();
    timer.delay(DEBUG_MSG_DELAY);
}

void graphicsLib::draw_path(st_position initial_point, st_position final_point, short duration)
{
    short move_step = 1;
    // calculate distance
    int distance = 0;
    int mode = 0;

    initial_point.x += 2;
    final_point.x += 2;
    int horizontal_adjust = 10;

    // add four because of the curve ahead
    if (initial_point.x > final_point.x) {
        final_point.x -= 4;
    } else if (initial_point.x < final_point.x) {
        final_point.x += 4;
    }

    if (initial_point.x != final_point.x) {
        distance = final_point.x - initial_point.x;
    } else {
        distance = initial_point.y - final_point.y;
        mode = 1;
    }
    // calculate time for each part, being  (move_step)2 pixels each
    if (distance == 0 || move_step == 0) {
        return;
    }
    int part_duration = duration / (distance/move_step*2);
    if (distance < 0) {
        move_step = -move_step;
    }
    if (duration > 0) {
        for (int i=0; i<abs(distance/move_step); i++) {
            if (mode == 0) { // HORIZONTAL
                clear_area(initial_point.x + i*move_step, initial_point.y, abs(move_step), 4, 255, 0, 255);
            } else {
                clear_area(initial_point.x, initial_point.y - (i+1)*move_step, 4, abs(move_step), 255, 255, 0);
            } // VERTICAL
            updateScreen();
            timer.delay(part_duration);
        }
    } else {
        if (mode == 0) { // HORIZONTAL
            if (initial_point.x < final_point.x) {
                clear_area(initial_point.x+horizontal_adjust, initial_point.y+2, abs(distance)-horizontal_adjust, 4, 255, 255, 255);
            } else {
                clear_area(final_point.x+horizontal_adjust, initial_point.y+2, abs(distance)-horizontal_adjust, 4, 255, 255, 255);
            }
        } else { // VERTICAL
            clear_area(initial_point.x, initial_point.y-distance+2, 4, abs(distance)-2, 255, 255, 255);
        }
        updateScreen();
    }
}

void graphicsLib::draw_horizontal_hp_bar(st_position pos, short int hp, short player_n, short max_hp) {
    int hp_percent = (100 * hp) / max_hp;
    int graph_lenght = (int)(hp_percent * 0.7);


    int y = (-28)*2+1;
    short int pos_x = pos.x + y + 58;

    st_color bar_color1(188, 188, 188);
    st_color bar_color2(255, 255, 255);

    //std::cout << "################## draw_horizontal_hp_bar::player_n: " << player_n << std::endl;

    if (player_n == 0) {
        bar_color1 = st_color(27, 63, 95);
        bar_color2 = st_color(0, 131, 139);
    } else if (player_n == 1) {
        bar_color1 = st_color(203, 79, 15);
        bar_color2 = st_color(255, 155, 59);
    }

    clear_area(pos_x, 2+pos.y, graph_lenght, 2, bar_color1.r, bar_color1.g, bar_color1.b);
    clear_area(pos_x, 4+pos.y, graph_lenght, 2, bar_color2.r, bar_color2.g, bar_color2.b);
    clear_area(pos_x, 6+pos.y, graph_lenght, 2, bar_color1.r, bar_color1.g, bar_color1.b);

    /*
    for (int i=0; i<hp; i++) {
		int y = ((i-28)*2+1);
		short int pos_x = pos.x+y+58;
		if (player_n == 0) {
			clear_area(pos_x, 2+pos.y, 1, 2, 27, 63, 95);
			clear_area(pos_x, 4+pos.y, 1, 2, 0, 131, 139);
			clear_area(pos_x, 6+pos.y, 1, 2, 27, 63, 95);
		} else if (player_n == 1) {
			clear_area(pos_x, 2+pos.y, 1, 2, 203, 79, 15);
			clear_area(pos_x, 4+pos.y, 1, 2, 255, 155, 59);
			clear_area(pos_x, 6+pos.y, 1, 2, 203, 79, 15);
		} else {
			clear_area(pos_x, 2+pos.y, 1, 2, 188, 188, 188);
			clear_area(pos_x, 4+pos.y, 1, 2, 255, 255, 255);
			clear_area(pos_x, 6+pos.y, 1, 2, 188, 188, 188);
		}
	}
    */
}





void graphicsLib::draw_weapon_cursor(st_position pos, short int hp, short int player_n, short max_hp)
{
    //std::cout << "&&GRAPH::draw_weapon_cursor - pos.x: " << pos.x << ", pos.y: " << pos.y << std::endl;
    int icon_size = weapon_icons.at(0).width;
    int spacer_h = icon_size+2;
	int pos_y, pos_x;

	if (pos.x == 0) {
		pos_x = WPN_COLUMN1_X + 18;
	} else {
		pos_x = WPN_COLUMN2_X + 18;
	}

	if (pos.y == 0) {
		pos_y = WPN_COLUMN_Y;
	} else if (pos.y == 6 && pos.x == 0) {
		pos_y = 134;
		pos_x = 196;
	} else if (pos.y == 6 && pos.x == 1) {
		pos_y = 159;
		pos_x = 196;
	} else if (pos.y == 6 && pos.x == 2) {
		pos_y = 183;
		pos_x = 196;
	} else {
        pos_y = spacer_h*pos.y + 53;
	}
	if (pos.y != 6) {
        draw_horizontal_hp_bar(st_position(pos_x, pos_y), hp, player_n, max_hp);
	}
	updateScreen();
}


void graphicsLib::draw_star(short int x, short int y, int size) {
	clear_area(x, y, size, size, 188, 188, 188);
}

void graphicsLib::erase_star(short int x, short int y, int size) {
	clear_area(x, y, size, size, 0, 0, 0);
}



// random a position for each star
void graphicsLib::init_stars() {
	int i;
	for (i=0; i<INTRO_STARS_NUMBER; i++) {
		star_list[i].x = rand() % 320;
		if (i % 2 == 0) {
            star_list[i].y = rand() % TOP_STARS_LIMIT;
		} else {
            star_list[i].y = rand() % TOP_STARS_LIMIT + BOTTOM_STARS_LIMIT;
		}
	}
	for (i=0; i<INTRO_STARS_NUMBER; i++) {
		small_star_list[i].x = rand() % 320;
		if (i % 2 == 0) {
            small_star_list[i].y = rand() % TOP_STARS_LIMIT;
		} else {
            small_star_list[i].y = rand() % TOP_STARS_LIMIT + BOTTOM_STARS_LIMIT;
		}
	}
	for (i=0; i<INTRO_STARS_NUMBER/2; i++) {
		big_star_list[i].x = rand() % 320;
		if (i % 2 == 0) {
            big_star_list[i].y = rand() % TOP_STARS_LIMIT;
		} else {
            big_star_list[i].y = rand() % TOP_STARS_LIMIT + BOTTOM_STARS_LIMIT;
		}
	}
}

void graphicsLib::anim_stars() {
	int i;

	/// @TODO - add timer to control stars speed
	if (stars_timer > timer.getTimer()) {
		return;
	}

    for (i=0; i<INTRO_STARS_NUMBER; i++) {
		erase_star(star_list[i].x, star_list[i].y, 2);
		erase_star(small_star_list[i].x, small_star_list[i].y, 1);
		star_list[i].x -= ANIM_STARS_STEP;
		if (star_list[i].x <= 0) {
			star_list[i].x = 320+ANIM_STARS_STEP;
			if (i % 2 == 0) {
                star_list[i].y = rand() % TOP_STARS_LIMIT;
			} else {
                star_list[i].y = rand() % TOP_STARS_LIMIT + BOTTOM_STARS_LIMIT;
			}
		}
		small_star_list[i].x -= ANIM_STARS_SMALL_STEP;
		if (small_star_list[i].x <= 0) {
			small_star_list[i].x = 320+ANIM_STARS_SMALL_STEP;
			if (i % 2 == 0) {
                small_star_list[i].y = rand() % TOP_STARS_LIMIT;
			} else {
                small_star_list[i].y = rand() % TOP_STARS_LIMIT + BOTTOM_STARS_LIMIT;
			}
		}
	}

	for (i=0; i<INTRO_STARS_NUMBER/2; i++) {
		erase_star(big_star_list[i].x, big_star_list[i].y, 3);
		big_star_list[i].x -= ANIM_STARS_BIG_STEP;
		if (big_star_list[i].x <= 0) {
			big_star_list[i].x = 320+ANIM_STARS_BIG_STEP;
			if (i % 2 == 0) {
                big_star_list[i].y = rand() % TOP_STARS_LIMIT;
			} else {
                big_star_list[i].y = rand() % TOP_STARS_LIMIT + BOTTOM_STARS_LIMIT;
			}
		}
	}

	for (i=0; i<INTRO_STARS_NUMBER; i++) {
		draw_star(star_list[i].x, star_list[i].y, 2);
		draw_star(small_star_list[i].x, small_star_list[i].y, 1);
	}
	for (i=0; i<INTRO_STARS_NUMBER/2; i++) {
		draw_star(big_star_list[i].x, big_star_list[i].y, 3);
	}
    stars_timer = timer.getTimer()+10;
}

void graphicsLib::set_video_mode()
{
    PS3_STEP("enter: graphicsLib::set_video_mode", NULL);
#ifdef DINGUX
    game_screen = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_SWSURFACE);
#elif POCKETGO
    game_screen = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_SWSURFACE);
#elif defined(OPEN_PANDORA)
    game_screen = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_HWSURFACE | SDL_DOUBLEBUF);
#elif defined(ANDROID)
	// Try multiple video modes for Android - some devices/drivers have issues
	// Try primary mode first
	game_screen = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_SWSURFACE | SDL_DOUBLEBUF);

	if (game_screen == NULL) {
		printf("ANDROID: Primary video mode (SDL_SWSURFACE | SDL_DOUBLEBUF) failed, trying fallback...\n");
		// Fallback 1: Try without SDL_DOUBLEBUF
		game_screen = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_SWSURFACE);

		if (game_screen == NULL) {
			printf("ANDROID: Fallback 1 (SDL_SWSURFACE) failed, trying fallback 2...\n");
			// Fallback 2: Try with SDL_ANYFORMAT to handle color depth mismatches
			game_screen = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_SWSURFACE | SDL_ANYFORMAT);

			if (game_screen == NULL) {
				printf("ANDROID: Fallback 2 (SDL_SWSURFACE | SDL_ANYFORMAT) failed, trying fallback 3...\n");
				// Fallback 3: Try with default flags
				game_screen = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, 0);
			}
		}
	}
#elif defined(WII)
    _video_filter = VIDEO_FILTER_NOSCALE;
    // double buffered: with a single hardware buffer the frame is shown while it is being drawn
    game_screen = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_HWSURFACE | SDL_DOUBLEBUF);
#elif defined(PSP)
    _video_filter = VIDEO_FILTER_NOSCALE;
    game_screen = psp_platform::set_video_mode(RES_W, RES_H, VIDEO_MODE_COLORS);
#elif defined(SWITCH)
    _video_filter = VIDEO_FILTER_NOSCALE;
    game_screen = switch_platform::set_video_mode(RES_W, RES_H, VIDEO_MODE_COLORS);
#elif defined(DREAMCAST)
    game_screen = SDLL_SetVideoMode(RES_W, RES_H, 24, SDL_HWSURFACE|SDL_DOUBLEBUF|SDL_FULLSCREEN);
#elif defined(PLAYSTATION2)
    game_screen = SDLL_SetVideoMode(RES_W, RES_H, 16, SDL_SWSURFACE | SDL_DOUBLEBUF );
    _video_filter = VIDEO_FILTER_NOSCALE;

    /*
    256, 224 - good
    288, 224 - good (strange colors?)
    256x256 -
    320x200 - distortion
    320x240 - distortion
    320x256 - distortion (small)
    400x256 - distortion
    512x448 - good but small
    */
#elif defined(RASPBERRY)
    game_screen = SDLL_SetVideoMode(RES_W, RES_H, 24, SDL_SWSURFACE | SDL_DOUBLEBUF | SDL_FULLSCREEN);
    _video_filter = VIDEO_FILTER_NOSCALE;
#elif defined(PS3)
    // Native output is 720p; the game keeps drawing at 320x240 and
    // updateScreen() scales it 3x (960x720) into the center of the screen.
    game_screen_scaled = SDLL_SetVideoMode(1280, 720, VIDEO_MODE_COLORS, SDL_SWSURFACE | SDL_DOUBLEBUF | SDL_FULLSCREEN);
    if (game_screen != NULL) {
        SDLL_FreeSurface(game_screen);
    }
    SDL_Surface *temp_screen = SDLL_CreateRGBSurface(SDL_SWSURFACE, RES_W, RES_H, VIDEO_MODE_COLORS, 0, 0, 0, 255);
    game_screen = SDLL_DisplayFormat(temp_screen);
    SDLL_FreeSurface(temp_screen);
    _video_filter = VIDEO_FILTER_NOSCALE;
#else

    /// @TODO - do we need scale on fullscreen if no filter?
    if (SharedData::get_instance()->game_config.video_fullscreen == false) {
        scale_int = SharedData::get_instance()->game_config.scale_int;
        if (scale_int < 1) {
            scale_int = 1;
        }
        game_screen_scaled = SDLL_SetVideoMode(RES_W*scale_int, RES_H*scale_int, VIDEO_MODE_COLORS, SDL_HWSURFACE | SDL_DOUBLEBUF | SDL_RESIZABLE);
    } else {
        game_screen_scaled = SDLL_SetVideoMode(RES_W, RES_H, VIDEO_MODE_COLORS, SDL_HWSURFACE | SDL_DOUBLEBUF | SDL_FULLSCREEN);
    }
    if (game_screen != NULL) {
        SDLL_FreeSurface(game_screen);
    }
    SDL_Surface *temp_screen = SDLL_CreateRGBSurface(SDL_SWSURFACE, RES_W, RES_H, VIDEO_MODE_COLORS, 0, 0, 0, 255);
    game_screen = SDLL_DisplayFormat(temp_screen);
    SDLL_FreeSurface(temp_screen);
#endif

	if (!game_screen) {
        std::cout << "FATAL-ERROR::initGraphics Could not create game_screen" << std::endl;
        show_debug_msg("EXIT #13");
        exception_manager::throw_general_exception(std::string("graphicsLib::initGraphics, fount is NULL"), std::string("Could not create game_screen"));
	}
    gameScreen.set_surface(game_screen);
    gameScreen.video_screen = true;

    gameScreen.width = game_screen->w;
    gameScreen.height = game_screen->h;
    _screen_resolution_adjust.x = (game_screen->w - RES_W)/2;
    _screen_resolution_adjust.y = (game_screen->h - RES_H)/2;

    // need border
    if (_screen_resolution_adjust.x > 0 || _screen_resolution_adjust.y > 0) {
        initSurface(st_size(game_screen->w, game_screen->h), &_screen_border);
        clear_surface_area_no_adjust(0, 0, game_screen->w, _screen_resolution_adjust.y, 0, 0, 0, _screen_border);
        clear_surface_area_no_adjust(0, game_screen->h-_screen_resolution_adjust.y, game_screen->w, _screen_resolution_adjust.y, 0, 0, 0, _screen_border);
        clear_surface_area_no_adjust(0, 0, _screen_resolution_adjust.x, game_screen->h, 0, 0, 0, _screen_border);
        clear_surface_area_no_adjust(game_screen->w-_screen_resolution_adjust.x, 0, _screen_resolution_adjust.x, game_screen->h, 0, 0, 0, _screen_border);
    }


}

void graphicsLib::preload_images()
{
	// explision used in death and bosses
    std::string filename = FILEPATH + "images/animations/explosion_boss.png";
	surfaceFromFile(filename, &small_explosion);

	// projectile images
    for (int i=0; i<GameMediator::get_instance()->get_projectile_list_size(); i++) {
        std::string filename(GameMediator::get_instance()->get_projectile(i).graphic_filename);
        filename = FILEPATH + "images/projectiles/" + filename;
        projectile_surface.push_back(st_surface_with_direction());
        if (filename.length() > 0 && filename.find(".png") != std::string::npos) {
            //std::cout << "GRAPHLIB::preload_images - i[" << i << "], list.size[" << projectile_surface.size() << "]" << std::endl;
            surfaceFromFile(filename, &projectile_surface.at(i).surface[ANIM_DIRECTION_RIGHT]);
#if defined(SWITCH)
            // Defer flip — doubling every projectile during preload OOMs in applet mode (EXIT #05).
#else
            flip_image(projectile_surface.at(i).surface[ANIM_DIRECTION_RIGHT], projectile_surface.at(i).surface[ANIM_DIRECTION_LEFT], flip_type_horizontal);
#endif
		}
	}

	// bomb explosion
    filename = FILEPATH + std::string("/images/animations/big_boss_explosion.png");
	surfaceFromFile(filename, &bomb_explosion_surface);

	// --- ITEMS --- //
    filename = FILEPATH + "images/sprites/objects/energy_tank.png";
	surfaceFromFile(filename, &e_tank[0]);
    filename = FILEPATH + "images/sprites/objects/weapons_tank.png";
	surfaceFromFile(filename, &w_tank[0]);
    filename = FILEPATH + "images/sprites/objects/special_tank.png";
	surfaceFromFile(filename, &s_tank[0]);
    filename = FILEPATH + "images/sprites/objects/gray_energy_tank.png";
	surfaceFromFile(filename, &e_tank[1]);
    filename = FILEPATH + "images/sprites/objects/gray_weapons_tank.png";
	surfaceFromFile(filename, &w_tank[1]);
    filename = FILEPATH + "images/sprites/objects/gray_special_tank.png";
	surfaceFromFile(filename, &s_tank[1]);
    filename = FILEPATH + "images/sprites/objects/energy_balancer.png";
	surfaceFromFile(filename, &energy_balancer);

    filename = FILEPATH + "images/animations/explosion_32.png";
	surfaceFromFile(filename, &explosion32);
    filename = FILEPATH + "images/animations/explosion_16.png";
	surfaceFromFile(filename, &explosion16);
    filename = FILEPATH + "images/animations/player_death_explosion.png";
    surfaceFromFile(filename, &explosion_player_death);

    filename = FILEPATH + "images/animations/dash_dust.png";
	surfaceFromFile(filename, &dash_dust);

    filename = FILEPATH + "images/animations/water_splash.png";
	surfaceFromFile(filename, &water_splash);

    filename = FILEPATH + "images/sprites/objects/armor_arms.png";
    surfaceFromFile(filename, &armor_icon_arms);

    filename = FILEPATH + "images/sprites/objects/armor_body.png";
    surfaceFromFile(filename, &armor_icon_body);

    filename = FILEPATH + "images/sprites/objects/armor_legs.png";
    surfaceFromFile(filename, &armor_icon_legs);

    filename = FILEPATH + "images/animations/explosion_32.png";
    surfaceFromFile(filename, &preloaded_images[PRELOADED_IMAGES_EXPLOSION_BUBBLE]);
    set_surface_alpha(120, &preloaded_images[PRELOADED_IMAGES_EXPLOSION_BUBBLE]);
}

void graphicsLib::preload_anim_tiles()
{
    int max = GameMediator::get_instance()->anim_tile_list.size();
    //std::cout << "graphicsLib::preload_anim_tiles - max: " << max << std::endl;
    for (int i=0; i<max; i++) {
        std::string file(GameMediator::get_instance()->anim_tile_list.at(i).filename);
        if (file.length() < 1) {
            //std::cout << "### graphicsLib::preload_anim_tiles::STOP, file: " << file << std::endl;
            break;
        } else {
            std::string filename = FILEPATH + std::string("images/tilesets/anim/") + file;

            ANIM_TILES_SURFACES.push_back(graphicsLib_gSurface());
            surfaceFromFile(filename, &ANIM_TILES_SURFACES.at(ANIM_TILES_SURFACES.size()-1));

            int frames_n = ANIM_TILES_SURFACES.at(ANIM_TILES_SURFACES.size()-1).width / TILESIZE;
            anim_tile_timer anim_timer(frames_n, timer.getTimer() + GameMediator::get_instance()->anim_tile_list.at(i).frame_delay[0]);

            for (int j=0; j<FS_ANIM_TILE_MAX_FRAMES; j++) {
                anim_timer.frames_delay[j] = GameMediator::get_instance()->anim_tile_list.at(i).frame_delay[j];
            }

            ANIM_TILES_TIMERS.push_back(anim_timer);
        }
    }
}

void graphicsLib::flip_image(const graphicsLib_gSurface &original, graphicsLib_gSurface& res, e_flip_type flip_mode)
{
    //std::cout << ">>>>>>>>>>>>>>>>>> GRAPHLIB::flip_image <<<<<<<<<<<<<<<<<<<<<<<<" << std::endl;

    if (original.get_surface() == NULL || original.width <= 0 || original.height <= 0) {
        return;
    }

    // Create a fresh surface for the result (must not have RLE enabled, or put_pixel will fail)
    initSurface(st_size(original.width, original.height), &res);

    //If the surface must be locked
    if (SDLL_MUSTLOCK( original.get_surface() )) {
        //Lock the surface
        SDLL_LockSurface( original.get_surface() );
    }

    //Go through columns
    for (int x = 0, rx = original.get_surface()->w - 1; x < original.get_surface()->w; x++, rx-- ) {
        //Go through rows
        for (int y = 0, ry = original.get_surface()->h - 1; y < original.get_surface()->h; y++, ry-- ) {
            //Get pixel
            Uint32 pixel = original.get_pixel(x, y);

            //Copy pixel
            if (flip_mode == flip_type_both) {
                res.put_pixel(rx, ry, pixel);
            } else if (flip_mode == flip_type_horizontal) {
                res.put_pixel(rx, y, pixel );
            } else if(flip_mode == flip_type_vertical) {
                res.put_pixel(x, ry, pixel );
            } else {
//                std::cout << "UNKNOWN flip mode [" << flip_mode << "]" << std::endl;
                char enum_str[20];
                snprintf(enum_str, 20, "%d", flip_mode);
                exception_manager::throw_param_exception(std::string("graphicsLib::flip_image, invalid mode"), std::string(enum_str));
            }
        }
    }

    // the surface was locked above and never unlocked: a locked (RLE) surface can not be blitted from afterwards
    if (SDLL_MUSTLOCK( original.get_surface() )) {
        SDLL_UnlockSurface( original.get_surface() );
    }
}

void graphicsLib::set_spriteframe_surface(st_spriteFrame *frame, const graphicsLib_gSurface &newSurface)
{
    initSurface(st_size(newSurface.width, newSurface.height), &frame->frameSurface);
    copyArea(st_position(0, 0), const_cast<graphicsLib_gSurface*>(&newSurface), &frame->frameSurface);
}

void graphicsLib::place_water_tile(st_position dest)
{
    //copySDLArea(struct st_rectangle origin_rectangle, struct st_position destiny_pos, SDL_Surface* surfaceOrigin, SDL_Surface* surfaceDestiny, bool fix_colors=true)

    //std::cout << "GRAPH::place_water_tile[" << dest.x << "][" << dest.y << "]" << std::endl;

    if (dest.x >= -TILESIZE) {
        copySDLArea(st_rectangle(0, 0, TILESIZE, TILESIZE), dest, water_tile, game_screen);
    }
}

#if !defined(SDL3)
// A 16-bit sprite (screen format, transparency by colour key) as a 32-bit ARGB surface: the colour key pixels get alpha 0, the
// rest alpha 255. SDL_gfx (zoomSurface/rotozoomSurface) always returns a NEW 32-bit surface that does not inherit the key, and
// setting the key on it with MapRGB(game_screen, ..) (a 16-bit RGB565/1555 number) never matches a 32-bit pixel, so on 16-bit
// screens the key colour stayed visible (the rotated missile, the zoomed picture). On the PS3 there is more:
// SDL_DisplayFormatAlpha() of the SDL 1.3 snapshot is SDL_ConvertSurface(.., ARGB8888, SDL_RLEACCEL) (src/SDL_compat.c), the RLE
// encoding sdl_layer.cpp already avoids for SDL_DisplayFormat. Returns NULL for any other surface (32-bit screens keep their
// old path); the caller frees the result.
static SDL_Surface *argb_from_keyed_16bit_surface(SDL_Surface *src)
{
    if (src == NULL || src->format == NULL || src->format->BytesPerPixel != 2) {
        return NULL;
    }
    SDL_Surface *argb = SDLL_CreateRGBSurface(SDL_SWSURFACE, src->w, src->h, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000);
    if (argb == NULL) {
        return NULL;
    }
    // compared without the alpha bit of formats like ABGR1555
    const Uint32 rgb_mask = src->format->Rmask | src->format->Gmask | src->format->Bmask;
    const Uint32 key = SDLL_MapRGB(src, COLORKEY_R, COLORKEY_G, COLORKEY_B) & rgb_mask;
    SDLL_LockSurface(src);
    SDLL_LockSurface(argb);
    const bool have_pixels = (src->pixels != NULL && argb->pixels != NULL);
    if (have_pixels) {
        for (int y = 0; y < src->h; y++) {
            const Uint16 *row_in = (const Uint16 *)((const Uint8 *)src->pixels + y * src->pitch);
            Uint32 *row_out = (Uint32 *)((Uint8 *)argb->pixels + y * argb->pitch);
            for (int x = 0; x < src->w; x++) {
                const Uint16 pixel = row_in[x];
                if (((Uint32)pixel & rgb_mask) == key) {
                    row_out[x] = 0;
                } else {
                    Uint8 r = 0, g = 0, b = 0;
                    SDLL_GetRGB(pixel, src, &r, &g, &b);
                    row_out[x] = 0xff000000u | ((Uint32)r << 16) | ((Uint32)g << 8) | (Uint32)b;
                }
            }
        }
    }
    SDLL_UnlockSurface(argb);
    SDLL_UnlockSurface(src);
    if (have_pixels == false) {
        SDLL_FreeSurface(argb);
        return NULL;
    }
    SDLL_SetAlpha(argb, SDL_SRCALPHA, 255);
    return argb;
}
#endif

// zoom from a small size to the picture size
void graphicsLib::zoom_image(st_position dest, const graphicsLib_gSurface &picture, int smooth)
{
    SDL_Surface *rotozoom_picture;
    st_position center(dest.x+picture.width/2, dest.y+picture.height/2);

#if !defined(SDL3)
    // 16-bit screens: zoom a 32-bit copy whose transparent pixels have alpha 0 (see argb_from_keyed_16bit_surface)
    SDL_Surface *argb_source = argb_from_keyed_16bit_surface(picture.get_surface());
#else
    SDL_Surface *argb_source = NULL;
#endif
    for (float i=0.1; i<1.0; i+=0.03) {
        if ((rotozoom_picture = SDLL_zoomSurface(argb_source != NULL ? argb_source : picture.get_surface(), i, i, smooth)) != NULL) {
            // the zoom creates a new surface that does not inherit the colorkey: without this the key colour is drawn as a solid box
            if (argb_source == NULL) {
                SDLL_SetColorKey(rotozoom_picture, SDL_SRCCOLORKEY, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
            } else {
                SDLL_SetAlpha(rotozoom_picture, SDL_SRCALPHA, 255);
            }
            struct st_rectangle origin_rectangle(0, 0, rotozoom_picture->w, rotozoom_picture->h);

            st_position dest_zoom(center.x-rotozoom_picture->w/2, center.y-rotozoom_picture->h/2);
            // clear area
            clear_area(dest_zoom.x, dest_zoom.y, rotozoom_picture->w, rotozoom_picture->h, CONFIG_BGCOLOR_R, CONFIG_BGCOLOR_G, CONFIG_BGCOLOR_B);


            copySDLArea(origin_rectangle, dest_zoom, rotozoom_picture, game_screen, false);
            updateScreen();
            timer.delay(20);
            SDLL_FreeSurface(rotozoom_picture);
        } else {
            std::cout << "Error creating zoomed surface" << std::endl;
        }
    }
    if (argb_source != NULL) {
        SDLL_FreeSurface(argb_source);
    }

    /* Pause for a sec */
    SDLL_Delay(100);
}

SDL_Surface* graphicsLib::zoom_screen(int scale, SDL_Surface *origin)
{
    SDL_Surface *rotozoom_picture = SDLL_zoomSurface(origin, scale, scale, false);
    return rotozoom_picture;
}

void graphicsLib::rotate_image(graphicsLib_gSurface &picture, double angle)
{
#if !defined(SDL3)
    // 16-bit screens: rotate the 32-bit copy with alpha 0 for the colour key (see argb_from_keyed_16bit_surface); the old path
    // below set the key of the 32-bit result with a 16-bit value, so the missile kept its background
    SDL_Surface *argb = argb_from_keyed_16bit_surface(picture.get_surface());
    if (argb != NULL) {
        SDL_Surface *rotated = SDLL_rotozoomSurface(argb, angle, 1.0, true);
        SDLL_FreeSurface(argb);
        if (rotated != NULL) {
            SDLL_SetAlpha(rotated, SDL_SRCALPHA, 255);
            picture.set_surface(rotated);
            return;
        }
    }
#endif
    SDL_Surface *rotozoom_picture;

    SDL_Surface *alpha_surface = SDLL_DisplayFormatAlpha(picture.get_surface());

    if ((rotozoom_picture = SDLL_rotozoomSurface(alpha_surface, angle, 1.0, true)) != NULL) {
        SDL_Surface *res_surface = SDLL_DisplayFormatAlpha(rotozoom_picture);
        SDLL_FreeSurface(rotozoom_picture);
        SDLL_SetColorKey(res_surface, SDL_SRCCOLORKEY, SDLL_MapRGB(game_screen, COLORKEY_R, COLORKEY_G, COLORKEY_B));
        picture.set_surface(res_surface);
    } else {
        std::cout << "GRAPHLIB::rotate_image - Error generating rotated image" << std::endl;
    }
    SDLL_FreeSurface(alpha_surface);
}

void graphicsLib::rotated_from_image(graphicsLib_gSurface *picture, graphicsLib_gSurface &dest, double angle)
{
    SDL_Surface *rotozoom_picture;
    if ((rotozoom_picture = SDLL_rotozoomSurface(picture->get_surface(), angle, 1.0, true)) != NULL) {
        dest.set_surface(rotozoom_picture);
    } else {
        std::cout << "GRAPHLIB::rotate_image - Error generating rotated image" << std::endl;
    }
}

graphicsLib_gSurface *graphicsLib::get_preloaded_image(e_PRELOADED_IMAGES image_n)
{
    return &preloaded_images[image_n];
}

void graphicsLib::show_btn_a(st_position btn_pos)
{
    showSurfaceAt(&_btn_a_surface, btn_pos, false);
}

void graphicsLib::set_screen_adjust(st_position adjust)
{
    _screen_adjust.x = adjust.x;
    _screen_adjust.y = adjust.y;
}





// ********************************************************************************************** //
//                                                                                                //
// ********************************************************************************************** //
void graphicsLib::preload_faces() const {

	/// @TODO: do this from directory listing
	/*
	string filename;
	int i;

	for (i=0; i<FACES_COUNT; i++) {
        filename = FILEPATH + "images/faces/" + face_name[i];
		surfaceFromFile(filename, FACES_SURFACES[i]);
	}
	*/
}

// ********************************************************************************************** //
//                                                                                                //
// ********************************************************************************************** //
void graphicsLib::unload_faces() const {
	/*
	std::map<std::string, graphicsLib_gSurface>::iterator it;

	for (it = FACES_SURFACES.begin(); it != FACES_SURFACES.end(); it++) {
		delete (*it).second;
		FACES_SURFACES.erase(it);
	}
	*/
}



//void stage_select::place_face(int face_n, char botname[20], short int posx, short int posy) {
void graphicsLib::place_face(std::string face_file, st_position pos) {
	if (face_file == "") {
		return;
	}
	std::map<std::string, graphicsLib_gSurface>::iterator it;

	it = FACES_SURFACES.find(face_file);

	if (it == FACES_SURFACES.end()) {
        std::string filename = FILEPATH + "images/faces/" + face_file;
		surfaceFromFile(filename, &FACES_SURFACES[face_file]);
	}
	copyArea(st_position(pos.x, pos.y), &FACES_SURFACES[face_file], &gameScreen);
}


void graphicsLib::change_surface_color(Sint8 colorkey_n, st_color new_color, graphicsLib_gSurface *surface)
{
    if (surface == NULL) {
        return;
    }
    if (surface->get_surface() == NULL) {
        return;
    }

    surface->change_colorkey_color(colorkey_n, new_color);
}



void graphicsLib::wait_and_update_screen(int period)
{
	unsigned int wait_time = timer.getTimer()+period;
	while (timer.getTimer() < wait_time) {
		updateScreen();
		timer.delay(10);
	}
}

st_position graphicsLib::get_config_menu_pos() const
{
    return _config_menu_pos;
}

st_size graphicsLib::get_config_menu_size()
{
    return st_size(config_menu.width, config_menu.height);
}




void graphicsLib::start_stars_animation()
{
    init_stars();
    _show_stars = true;
}


void graphicsLib::stop_stars_animation()
{
    _show_stars = false;
}

void graphicsLib::copy_picker_bg(int x, int y, int w, int h)
{
    picker_bg.freeGraphic();
    if (graphLib.gameScreen.is_null()  == false) {
        initSurface(st_size(w, h), &picker_bg);
        graphLib.copy_gamescreen_area(st_rectangle(x, y, w, h), st_position(0, 0), &picker_bg);
    }
}

void graphicsLib::restore_picker_bg(int x, int y, int w, int h, int dest_x, int dest_y)
{
    if (picker_bg.is_null() == false) {
        graphLib.copyArea(st_rectangle(x, y, w, h), st_position(dest_x, dest_y), &picker_bg, &graphLib.gameScreen);
    }
}

void graphicsLib::set_window_title(std::string name)
{
    SDLL_WM_SetCaption(name.c_str(), "RockBot");
}

// Deferred redraw API

void graphicsLib::request_redraw()
{
    // mark a redraw request; do not perform heavy SDL calls here
    request_counter++;
    redraw_requested = true;
}

void graphicsLib::flush_redraw(bool force)
{
    if (redraw_requested || force) {
        // perform the actual update
        updateScreen();
        present_counter++;
        redraw_requested = false;
    }
}
