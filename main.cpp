// SDL3: the SDL_main.h entry-point code must live in exactly one translation unit.
#define ROCKBOT_DEFINE_MAIN
#ifdef WII
#include <fat.h>
#include <sys/stat.h>
#endif

#ifdef PSP
#include "ports/psp/psp_platform.h"
// PSP crt0 calls main(); do not let SDL2 rename it to SDL_main.
#undef main
#endif

#ifdef PS3
#include "ports/ps3/ps3_platform.h"
#endif

#ifdef VITA
#include "ports/vita/vita_platform.h"
#endif

#ifdef SWITCH
#include "ports/switch/switch_platform.h"
// hbmenu calls main(); nxlink and applet setup live in switch_platform::setup().
#undef main
#endif

#ifdef WII
#include "ports/ogc/ogc_platform.h"
#endif

// Boot log of the ports that write one next to their data (diagnostics on real hardware).
#if defined(PSP)
#define BOOT_LOG psp_platform::log
#elif defined(VITA)
#define BOOT_LOG vita_platform::log
#elif defined(SWITCH)
#define BOOT_LOG switch_platform::log
#elif defined(WII)
#define BOOT_LOG ogc_platform::log
#endif

#ifdef ANDROID
#include <jni.h>
#include <android/log.h>
#ifndef SDL2
#include <SDL_screenkeyboard.h>
#endif
#include "file/save_import.h"
#include "ports/android/android_game_services.h"
#elif OSX
#include <mach-o/dyld.h>
#elif DREAMCAST
#include <kos.h>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

#include <iostream>

#include "strings_map.h"

#include "sdl_layer.h"


// ************** CODE AND DEBUG flags ************** //
// Debug: forces FILEPATH to a fixed USB path. Leave disabled so the game uses
// its working directory (host:, cdfs:, mass:/... depending on the launcher).
//#define PS2LOADFROMFIXEDPOINT 1
//#define DISABLESOUND 1
#define PS2LINK 1

// GLOBAL/EXTERN VARIABLES
std::string GAMEPATH; // path without DATA/GAMES
std::string FILEPATH; // path including game-data dir
std::string SAVEPATH;
std::string GAMENAME; // the gamename, part of path
SDL_Event event;
bool run_game = true;

#ifdef ANDROID
jobject activity_ref;
#endif

#include "defines.h"
#include "aux_tools/stringutils.h"

#include "graphicslib.h"
#include "graphic/draw.h"
#include "inputlib.h"
#include "timerlib.h"
#include "soundlib.h"
#include "game.h"
#include "stage_select.h"

#define MAXPATHLEN 1024

#if defined(LINUX) || defined(OSX) || defined(RASPBERRY)
    #include <errno.h>
    #include <sys/stat.h>
    #include <unistd.h>
    #include <sys/param.h>
#elif defined(PLAYSTATION2) || defined(DINGUX) || defined(PSP) || defined(ANDROID) || defined(OPEN_PANDORA) || defined(WII) || defined(POCKETGO) || defined(VITA) || defined(SWITCH)
    #include <unistd.h>
#elif defined(WIN32)
    #include <direct.h>
    #ifndef SDL3
    #undef main // to build on win32
    #endif
#endif

#if defined(WIN32)
    std::string EXEC_NAME = std::string("rockbot_windows.exe");
#elif defined(ANDROID)
    std::string EXEC_NAME("");
#elif defined(PLAYSTATION2)
    std::string EXEC_NAME("rockbot_playstation2.elf");
#elif defined(PSP)
    std::string EXEC_NAME("EBOOT.PBP");
#elif defined(PS3)
    std::string EXEC_NAME("EBOOT.BIN");
#elif defined(VITA)
    std::string EXEC_NAME("eboot.bin");
#elif defined(SWITCH)
    std::string EXEC_NAME("rockbot.nro");
#elif defined(GAMECUBE)
    std::string EXEC_NAME("rockbot_gamecube.dol");
#elif defined(WII)
    std::string EXEC_NAME("boot.dol"); // the Homebrew Channel needs this name (the build writes rockbot_wii.dol)
#elif defined(DINGUX)
    std::string EXEC_NAME("rockbot_dingux.dge");
#elif defined(POCKETGO)
    std::string EXEC_NAME("rockbot_pocketgo");
#elif defined(OPEN_PANDORA)
    std::string EXEC_NAME("rockbot_pandora");
#elif defined(OSX)
    std::string EXEC_NAME("rockbot_osx");
#else
    std::string EXEC_NAME("rockbot_linux"); // the Raspberry Pi package ships rockbot_raspberry
#endif

// EXTERNAL GLOBALS
timerLib timer;
inputLib input;
soundLib soundManager;
graphicsLib graphLib;
draw draw_lib;
game gameControl;
CURRENT_FILE_FORMAT::st_save game_save;
bool GAME_FLAGS[FLAG_COUNT];
#ifdef ANDROID
android_game_services game_services;
#endif


int default_keys_codes[BTN_COUNT]; // number indicator for the keyboard-keys
int default_button_codes[BTN_COUNT]; // number indicator for the keyboard-keys

bool leave_game = false;

#include "file/file_io.h"
#include "file/fio_diag.h"
CURRENT_FILE_FORMAT::file_io fio;
CURRENT_FILE_FORMAT::file_game game_data;
CURRENT_FILE_FORMAT::file_stage stage_data;

#include "defines.h"


FREEZE_EFFECT_TYPES freeze_weapon_effect = FREEZE_EFFECT_NONE;
int freeze_weapon_id = -1;

struct CURRENT_FILE_FORMAT::st_checkpoint checkpoint;

int current_stage = -1;

#ifdef PLAYSTATION2
    #include "ports/ps2/modules.h"
    #include "file/fio_diag.h"


void PS2_copy_to_memorycard(std::string file_in, std::string file_out)
{
    FILE *fp_read = fio_diag::fopen_logged(__func__, file_in, "rb");
    if (!fp_read) {
        std::cout << "ERROR: Could not open read file '" << file_in << "'" << std::endl;
        graphLib.show_debug_msg("ERROR #1");
        graphLib.show_debug_msg(file_in);
        return;
    } else {
//        std::cout << "WARNING: Opened file '" << file_in << "'" << std::endl;
    }
    file_out = SAVEPATH + "/" + file_out;
    FILE *fp_write = fio_diag::fopen_logged(__func__, file_out, "wb");
    if (!fp_write) {
        std::cout << "ERROR: Could not open write file '" << file_out << "'" << std::endl;
        graphLib.show_debug_msg("ERROR #2");
        graphLib.show_debug_msg(file_out);
        fclose(fp_read);
        return;
    } else {
//        std::cout << "WARNING: Opened file '" << file_out << "'" << std::endl;
    }

    int a;
    while(1)
    {
        a  =  fgetc(fp_read);
        if (!feof(fp_read)) {
            fputc(a, fp_write);
        } else {
            break;
        }
    }

    fclose(fp_read);
    fio_diag::fclose_logged(__func__, file_out, fp_write);

}

void PS2_create_save_icons()
{
    // copy save icon files, if they do not exist
    std::string filename = SAVEPATH + "/icon.sys";
    FILE *fp = fio_diag::fopen_logged(__func__, filename, "rb", true);
    if (fp == NULL) {
        std::string filename = GAMEPATH + "/shared/images/icon.sys";
        PS2_copy_to_memorycard(filename, "icon.sys");
        filename = GAMEPATH + "/shared/images/rockbot_ps2_icon.icn";
        PS2_copy_to_memorycard(filename, "rockbot_ps2_icon.icn");
    } else {
        fclose(fp);
    }
}



#endif


void get_filepath(const char *argv0)
{
#ifdef WIN32
    UNUSED(argv0);
    char* buffer;
    if( (buffer = _getcwd( NULL, 0 )) != NULL ) {
        FILEPATH = std::string(buffer);
        FILEPATH += "/";
    }
    delete[] buffer;
#elif defined OSX
    UNUSED(argv0);
    char path[1024];
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) == 0) {
        FILEPATH = std::string(path);
        FILEPATH = FILEPATH.substr(0, FILEPATH.length()-7);
    }
#elif defined(PSP)
    UNUSED(argv0);
    psp_platform::get_filepath(FILEPATH, MAXPATHLEN);
#elif defined(PS3)
    UNUSED(argv0);
    ps3_platform::get_filepath(FILEPATH, MAXPATHLEN);
#elif defined(VITA)
    UNUSED(argv0);
    vita_platform::get_filepath(FILEPATH, MAXPATHLEN);
#elif defined(SWITCH)
    switch_platform::get_filepath(FILEPATH, MAXPATHLEN, argv0);
#else
    UNUSED(argv0);
    char *buffer = new char[MAXPATHLEN];
    char *res = getcwd(buffer, MAXPATHLEN);

#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "MAIN.DEBUG.res[%s]",res);
#endif

    UNUSED(res);
    if(buffer != NULL){
        FILEPATH = std::string(buffer);
    }
    FILEPATH += "/";
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "MAIN.DEBUG.FILEPATH[%s]",FILEPATH.c_str());
#endif

    delete[] buffer;
#endif

#if defined(WII)
    // The Homebrew Channel starts the game inside its folder, but GameCube loaders (Swiss, SD Gecko
    // loaders) and emulators that load the .dol directly leave the working directory at the SD root:
    // when games/ is not here, look for the data folder on the SD adapters.
    {
        struct stat st;
        if (stat((FILEPATH + "games").c_str(), &st) != 0) {
            fatInitDefault(); // mounts the SD Gecko / SD2SP2 slots (sd:, carda:, cardb:)
            bool found = false;
            // the loader usually gives the path of the .dol as argv[0]: its folder is the game that was started. Without this,
            // with Rockbot 1 and Rockbot 2 installed side by side the list below always finds Rockbot 1 first.
            if (argv0 != NULL) {
                std::string dol_path(argv0);
                std::string::size_type slash = dol_path.find_last_of('/');
                if (slash != std::string::npos) {
                    std::string dir = dol_path.substr(0, slash + 1);
                    if (stat((dir + "games").c_str(), &st) == 0) {
                        FILEPATH = dir;
                        found = true;
                    }
                }
            }
            const char* roots[] = { "sd:", "carda:", "cardb:" };
            const char* folders[] = { "/apps/rockbot1/", "/apps/rockbot2/", "/apps/rockbot/", "/rockbot1/", "/rockbot2/", "/rockbot/" };
            for (size_t r = 0; !found && r < sizeof(roots) / sizeof(roots[0]); r++) {
                for (size_t f = 0; !found && f < sizeof(folders) / sizeof(folders[0]); f++) {
                    std::string dir = std::string(roots[r]) + folders[f];
                    if (stat((dir + "games").c_str(), &st) == 0) {
                        FILEPATH = dir;
                        found = true;
                    }
                }
            }
        }
    }
#endif
#if defined(PLAYSTATION2) && defined(PS2LOADFROMFIXEDPOINT) // DEBUG
    FILEPATH = "mass:/PS2/Rockbot/";
#elif DREAMCAST
    FILEPATH = "/cd/";
#endif

    GAMEPATH = FILEPATH;
}


void detect_language() {
    if (SharedData::get_instance()->game_config.selected_language == LANGUAGE_AUTODETECT) {
        // try to get language from the env, if set
        if (const char* env_lang = std::getenv("LANGUAGE")) {
            std::string lang_str(env_lang);
            std::string language = "en";
            if (std::string::npos != lang_str.find(":")) {
                std::vector<std::string> lang_list = StringUtils::split(lang_str, ":");
                if (lang_list.size() > 0) {
                    language = lang_list.at(0);
                }
            } else {
                language = lang_str;
            }
            if (language == "pt" || language.find("pt_") != std::string::npos || language.find("pt-") != std::string::npos) {
                SharedData::get_instance()->current_language = LANGUAGE_PORTUGUESE;
            } else if (language == "es" || language.find("es_") != std::string::npos || language.find("es-") != std::string::npos) {
                SharedData::get_instance()->current_language = LANGUAGE_SPANISH;
            } else { // default fallback
                SharedData::get_instance()->current_language = LANGUAGE_ENGLISH;
            }
        } else { // default fallback
            SharedData::get_instance()->current_language = LANGUAGE_ENGLISH;
        }
    } else {
        SharedData::get_instance()->current_language = SharedData::get_instance()->game_config.selected_language;
    }
}


#ifdef PS3
// The system asked the game to quit (PS button > Quit Game). Same as "QUIT GAME" in the weapons menu, without the question
// (the system asked it already): save the game, then leave. Called by ps3_platform::update() on the game thread; nothing is
// saved before a game was started (title screen, save selection).
void ps3_quit_by_system_request()
{
    static bool quitting = false;
    if (quitting == true) {
        return;
    }
    quitting = true;
    ps3_platform::mark_quit_in_progress();
    if (gameControl.game_started() == true) {
        PS3_STEP("system quit request: saving the game", NULL);
        gameControl.save_game();
    }
    PS3_STEP("system quit request: leaving", NULL);
    soundManager.close_audio();
    graphicsLib::safe_sdl_quit();
    exit(0);
}
#endif

void main_loop()
{
#ifdef PS3
    ps3_platform::update();
#endif
    timer.start_ticker();
    gameControl.show_game(true, true);
    draw_lib.update_screen();
    if (input.p1_input[BTN_QUIT] == 1) {
        std::fflush(stdout);
        leave_game = true;
    }
}

int main(int argc, char *argv[])
{
#ifdef BOOT_LOG
#ifdef WII
    BOOT_LOG("---- boot (argc=%d)", argc);
#endif
#endif
#ifdef PSP
    psp_platform::setup(argc > 0 ? argv[0] : NULL);
#endif
#ifdef PS3
    ps3_platform::setup(argc > 0 ? argv[0] : NULL);
#endif
    // a required game file that cannot be opened after the retries closes the game (see file/fio_diag.h)
    PS3_STEP("main: about to enable fatal file errors", NULL);
    fio_diag::fatal_enabled() = true;
#ifdef SWITCH
    switch_platform::setup();
    switch_platform::log("main: argc=%d argv0='%s'", argc, argc > 0 && argv[0] ? argv[0] : "(none)");
#endif
    for (int i=0; i<FLAG_COUNT; i++) {
        GAME_FLAGS[i] = false;
    }
    UNUSED(argc);

    string argvString = "";
    if (argc > 0 && argv != NULL && argv[0] != NULL) {
        argvString = string(argv[0]);
    }

    fflush(stdout);

    PS3_STEP("main: about to find the data folder (get_filepath)", argv != NULL && argv[0] != NULL ? argv[0] : "(no argv0)");
    get_filepath(argv[0]);
    PS3_STEP("main: data folder found", FILEPATH.c_str());
    // fallback in case getcwd returns null
    if (FILEPATH.size() == 0) {
        if (argvString.size() >= EXEC_NAME.size()) {
            FILEPATH = argvString.substr(0, argvString.size()-EXEC_NAME.size());
            GAMEPATH = FILEPATH;
        }
    }

#ifdef PLAYSTATION2
    PS2_init();

    // --- DEBUG --- //
    //FILEPATH = "cdfs:/";
    // --- DEBUG --- //

    //PS2_load_xio();

    if (FILEPATH.find("mass:") != std::string::npos) {
        PS2_load_USB();
    }

    if (FILEPATH.find("cdfs") != std::string::npos || FILEPATH.find("cdrom") != std::string::npos) {
        FILEPATH = "cdfs:";
        PS2_load_CDROM();
    }

    // Load IOP modules once FILEPATH points at the final device.
    PS2_load_modules();
#endif


#ifdef PC
    // check command-line paramethers
    if (argc > 1) {
        for (int i=1; i<argc; i++) {
            std::string temp_argv(argv[i]);
            if (temp_argv == "--fullscreen") {
                // TODO
            } else if (temp_argv == "--quickload") {
                GAME_FLAGS[FLAG_QUICKLOAD] = true;
            } else if (temp_argv == "--invencible") { // player is not hit by enemies
                GAME_FLAGS[FLAG_INVINCIBLE] = true;
            } else if (temp_argv == "--allweapons") { // player have all weapons available even if
                GAME_FLAGS[FLAG_ALL_WEAPONS] = true;
            } else if (temp_argv == "--infinitejump") { // player can jump again and again
                GAME_FLAGS[FLAG_INFINITE_JUMP] = true;
            } else if (temp_argv == "--player1") {
                GAME_FLAGS[FLAG_PLAYER1] = true;
            } else if (temp_argv == "--player2") {
                GAME_FLAGS[FLAG_PLAYER2] = true;
            } else if (temp_argv == "--player3") {
                GAME_FLAGS[FLAG_PLAYER3] = true;
            } else if (temp_argv == "--player4") {
                GAME_FLAGS[FLAG_PLAYER4] = true;
            } else if (temp_argv == "--gamename" && argc > i+1) {
                std::string game_name(argv[i+1]);
                gameControl.set_selected_game(game_name);
            } else if (temp_argv == "--stage" && argc > i+1) {
                std::string stage_n_str(argv[i+1]);
                sscanf(stage_n_str.c_str(), "%d", &current_stage);
            }
        }
    }
#endif
    fflush(stdout);

    /// DEBUG ///
    //GAME_FLAGS[FLAG_QUICKLOAD] = true;
    //GAME_FLAGS[FLAG_INVENCIBLE] = true;

    // PS2 version have to load config AFTER SDL_Init due to SDK issues
    #if defined(LINUX) || defined(OSX) || defined(RASPBERRY)
        SAVEPATH = std::string(getenv("HOME")) + "/.rockdroid/";
        mkdir(SAVEPATH.c_str(), 0777);
    #elif WIN32
        SAVEPATH =  std::string(getenv("APPDATA")) + "/rockdroid";
        _mkdir(SAVEPATH.c_str());
    #elif PS3
        ps3_platform::get_savepath(SAVEPATH);
    #elif VITA
        vita_platform::get_savepath(SAVEPATH);
    #else
        // Switch included: get_filepath() already pointed GAMEPATH at the nro folder.
        SAVEPATH = GAMEPATH;
    #endif

    fflush(stdout);

    PS3_STEP("main: save folder is", SAVEPATH.c_str());

#if defined(ANDROID) && defined(SDL2)
    // the saves of the SDL 1.2 build are in the external app folder, this build runs in the private one: copy them once
    save_import::import_sdl12_saves(SAVEPATH);
#endif

#ifndef PLAYSTATION2
    PS3_STEP("main: about to load the config", NULL);
    fio.load_config(SharedData::get_instance()->game_config);
    PS3_STEP("main: config loaded", NULL);
    gameControl.set_show_fps_enabled(SharedData::get_instance()->game_config.show_fps != 0); // the FPS counter option is saved in the config
#endif

#ifdef BOOT_LOG
    BOOT_LOG("main: config loaded, FILEPATH='%s'", FILEPATH.c_str());
#endif
    PS3_STEP("main: about to detect the language", NULL);
    detect_language();
    // force disable old music flag
    SharedData::get_instance()->game_config.android_use_mod_music = 0;

    // INIT GRAPHICS
    PS3_STEP("main: about to init the graphics (SDL, fonts, video mode)", NULL);
    if (graphLib.initGraphics() != true) {
        fflush(stdout);
#ifdef BOOT_LOG
        BOOT_LOG("initGraphics failed");
#endif
        return -1;
    }

#ifdef SWITCH
    if (switch_platform::is_applet_mode()) {
        graphLib.show_debug_msg("WARN: applet mode (low RAM)");
        graphLib.show_debug_msg("Use title redirection");
    }
#endif

#ifdef ANDROID
    game_services.init_android_button_size();
    game_services.set_android_default_buttons_size(SharedData::get_instance()->game_config.android_touch_controls_size, SharedData::get_instance()->game_config.android_button_spacing);
    game_services.set_touch_controls_visible(!SharedData::get_instance()->game_config.android_touch_controls_hide);
#endif


#ifdef BOOT_LOG
    BOOT_LOG("main: graphics ok");
#endif
    //GAMENAME = std::string("RockBot");
    PS3_STEP("main: graphics ready, about to select the game", NULL);
    gameControl.select_game_screen();
    GAMENAME = gameControl.get_selected_game();
    PS3_STEP("main: game selected", GAMENAME.c_str());
    graphLib.set_window_title(GAMENAME);
#ifdef BOOT_LOG
    BOOT_LOG("main: game selected '%s'", GAMENAME.c_str());
#endif

    fflush(stdout);


    // DEBUG PS2 //
    //GAMENAME = std::string("RockBot");

    if (GAMENAME == "") {
#ifdef BOOT_LOG
        BOOT_LOG("no game found under '%s'", GAMEPATH.c_str());
#endif
        graphLib.draw_text(20, 20, strings_map::get_instance()->get_ingame_string(strings_ingame_engineerror) + std::string(":"));
        graphLib.draw_text(20, 32, strings_map::get_instance()->get_ingame_string(strings_ingame_nogames));

        std::string filename = GAMEPATH + "/games/";
        filename = StringUtils::clean_filename(filename);

        graphLib.draw_text(20, 44, filename);

        input.wait_keypress();
        graphicsLib::safe_sdl_quit();
        return 0;
    }
    if (!FILEPATH.empty() && FILEPATH[FILEPATH.size() - 1] != '/') {
        FILEPATH += "/";
    }
    FILEPATH += std::string("games/") + GAMENAME + std::string("/");
#ifdef PC
    graphLib.set_window_icon();
#endif
    PS3_STEP("main: about to read the game data file", FILEPATH.c_str());
    fio.read_game(game_data);
    PS3_STEP("main: game data read, about to get the drop item ids", NULL);

    gameControl.get_drop_item_ids();
    PS3_STEP("main: about to init the audio system", NULL);
    soundManager.init_audio_system();
    PS3_STEP("main: audio system ready", NULL);

    // define SAVEPATH
#ifdef PLAYSTATION2
        PS2_load_MC();
        //SAVEPATH = "mc0:Rockbot/";
        SAVEPATH = FILEPATH;


        /*
        if (fioMkdir(SAVEPATH.c_str()) < 0) {
            /// @TODO - check if directory exists
        }
        */

#endif

    // saves written when the game folder was still called RockDroid1/2
    PS3_STEP("main: about to move saves of the old game folder name", NULL);
    fio.migrate_legacy_saves();
    PS3_STEP("main: saves of the old name done", NULL);

#ifdef BOOT_LOG
    BOOT_LOG("main: graphLib.preload");
#endif
    PS3_STEP("main: about to preload the graphics (graphLib.preload)", NULL);
    graphLib.preload();
    PS3_STEP("main: graphLib.preload done", NULL);
#ifdef BOOT_LOG
    BOOT_LOG("main: draw_lib.preload");
#endif

#ifdef PLAYSTATION2
    //fio.load_config(game_config);
    PS2_create_save_icons();
#endif

    PS3_STEP("main: about to preload draw_lib", NULL);
    draw_lib.preload();
    PS3_STEP("main: draw_lib.preload done, about to preload the projectile sounds", NULL);
    GameMediator::get_instance()->preload_projectile_sfx();
    PS3_STEP("main: projectile sounds done, about to preload the gameplay sounds", NULL);
    GameMediator::get_instance()->preload_gameplay_sfx();
    PS3_STEP("main: preloads done", NULL);


#ifdef BOOT_LOG
    BOOT_LOG("main: preload done, starting intro");
#endif
    gameControl.currentStage = INTRO_STAGE;

    // === DEBUG === //
    //game_config.volume_sfx = 128;
    //game_config.volume_music = 128;
    //GAME_FLAGS[FLAG_QUICKLOAD] = true;
    //GAME_FLAGS[FLAG_INVENCIBLE] = true;
    // === DEBUG === //


    input.clean();
    input.p1_input[BTN_START] = 0;
    timer.delay(200);

    input.clean();

#if defined(PSP) && defined(ROCKBOT_PSP_FORCE_STAGE)
    // Test builds only (ROCKBOT_PSP_FORCE_STAGE=<n> ./build-psp.sh <1|2>): the PSP has no command line under psplink, and --quickload is
    // ignored there, so the stage is chosen when the program is built. Not defined in a normal build.
    GAME_FLAGS[FLAG_QUICKLOAD] = true;
    current_stage = ROCKBOT_PSP_FORCE_STAGE;
    BOOT_LOG("main: FORCED quickload, starting stage %d", current_stage);
#endif
    if (current_stage != -1) {
        gameControl.set_current_stage(current_stage);
    }

    // INIT GAME
    PS3_STEP("main: about to start the intro / main menu", NULL);
    if (GAME_FLAGS[FLAG_QUICKLOAD] == false) {
        if (gameControl.show_game_intro() == false) {
            return 0;
        }
    } else {
        gameControl.quick_load_game();
    }

    fflush(stdout);

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop(main_loop, 0, 1);
#else
#if defined(__cpp_exceptions) || defined(__EXCEPTIONS)
    try {
        while (run_game) {
            main_loop();
        }
    } catch (const std::exception &e) {
        // a bad index/size from a damaged data file: leave cleanly (audio, video) instead of aborting
        std::cout << "FATAL: " << e.what() << std::endl;
        fflush(stdout);
        soundManager.close_audio();
        graphicsLib::safe_sdl_quit();
        return 1;
    }
#else
    // built without exceptions (Android, some consoles): nothing to catch
    while (run_game) {
        main_loop();
    }
#endif
    GameMediator::release();
    soundManager.close_audio();
    graphicsLib::safe_sdl_quit();
#endif
#if defined(ANDROID) && defined(SDL2)
    exit(0); // SDL2 on Android keeps the process and its static data when main() returns: the next start would run main() on the old state
#endif
    return 0;
}



#ifdef ANDROID
extern "C" {
    JNIEXPORT void JNICALL Java_net_upperland_rockdroid_DemoRenderer_nativeInit(JNIEnv * env, jobject obj);
};

JNIEXPORT void JNICALL Java_net_upperland_rockdroid_DemoRenderer_nativeInit(JNIEnv * env, jobject obj)
{
    char cwd[1024];
    /*
    if (getcwd(cwd, sizeof(cwd)) != NULL) {
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", cwd);
    } else {
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "cwd is NULL");
    }
    */
    char *argv[1];
    argv[0] = "./";
    activity_ref = obj;
    main(1, argv);
    /*
    } catch (std::invalid_argument e) {
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "Exception[invalid_argument]");
        android_game_services android_services;
        android_services.crash_handler(e.what());
    } catch (std::runtime_error e) {
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "Exception[runtime_error]");
        android_game_services android_services;
        android_services.crash_handler(e.what());
    }
    */
}



#endif

