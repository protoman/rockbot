#include "game_mediator.h"

extern std::string FILEPATH;
extern std::string GAMEPATH;

#include "soundlib.h"
#ifdef PS3
#include "ports/ps3/ps3_platform.h"
#endif
extern soundLib soundManager;

// Global static pointer used to ensure a single instance of the class.
GameMediator* GameMediator::_instance = NULL;


GameMediator *GameMediator::get_instance()
{
    if (!_instance) {
        _instance = new GameMediator();
    }
    return _instance;

}

void GameMediator::release()
{
    if (_instance) {
        delete _instance;
        _instance = NULL;
    }
}

GameMediator::~GameMediator()
{
	for (std::map<std::string, SoundChunk*>::iterator it=sfx_map.begin(); it!=sfx_map.end(); ++it) {
		if (it->second != NULL) {
			SDLL_Mix_FreeChunk(it->second);
			it->second = NULL;
		}
	}
    sfx_map.clear();
}

SoundChunk* GameMediator::get_sfx(std::string filename)
{
    std::map<std::string, SoundChunk*>::iterator it = sfx_map.find(filename);
    if (it == sfx_map.end()) {
        SoundChunk* sfx = soundManager.load_sfx_from_file(filename);
        sfx_map.insert(std::pair<std::string, SoundChunk*>(filename, sfx));
        return sfx;
    } else {
        return it->second;
    }
}

SoundChunk *GameMediator::get_shared_sfx(string filename)
{
    // own key: a game sound and a shared sound with the same file name are different files
    const std::string key = "shared/" + filename;
    std::map<std::string, SoundChunk*>::iterator it = sfx_map.find(key);
    if (it == sfx_map.end()) {
        SoundChunk* sfx = soundManager.load_shared_sfx_from_file(filename);
        sfx_map.insert(std::pair<std::string, SoundChunk*>(key, sfx));
        return sfx;
    } else {
        return it->second;
    }
}

void GameMediator::preload_projectile_sfx()
{
    PS3_STEP("enter: GameMediator::preload_projectile_sfx", NULL);
    // Same file-name rules as projectilelib.cpp (valid audio extension). The first use of a sound
    // otherwise loads and converts the file while playing: a visible stall on slow storage (PSP).
    for (size_t i = 0; i < projectile_list.size(); i++) {
        std::string name(projectile_list.at(i).sfx_filename);
        if (name.length() == 0) {
            continue;
        }
        if (name.find(".wav") == std::string::npos && name.find(".mp3") == std::string::npos &&
            name.find(".ogg") == std::string::npos && name.find(".aiff") == std::string::npos) {
            continue;
        }
        get_sfx(name);
    }
}

// Sounds played from game code by name; the first play would otherwise read and convert the file mid-game
// (a visible stall on slow storage). Only files that exist are loaded, so a game without them stays quiet.
void GameMediator::preload_gameplay_sfx()
{
    PS3_STEP("enter: GameMediator::preload_gameplay_sfx", NULL);
    const char *game_sfx[] = { "classic_style_door_open.wav", "enter_platform.wav", "teleporter_activated.wav" };
    const char *shared_sfx[] = { "thunder.wav", "dinosaur_growl.wav" };
    for (size_t i = 0; i < sizeof(game_sfx) / sizeof(game_sfx[0]); i++) {
        std::ifstream f(StringUtils::clean_filename(FILEPATH + "/sfx/" + game_sfx[i]).c_str(), std::ios::binary);
        if (f.good()) {
            get_sfx(game_sfx[i]);
        }
    }
    for (size_t i = 0; i < sizeof(shared_sfx) / sizeof(shared_sfx[0]); i++) {
        std::ifstream f(StringUtils::clean_filename(GAMEPATH + "/shared/sfx/" + shared_sfx[i]).c_str(), std::ios::binary);
        if (f.good()) {
            get_shared_sfx(shared_sfx[i]);
        }
    }
}

CURRENT_FILE_FORMAT::file_projectilev3 GameMediator::get_projectile(int n)
{
    if (n < 0 || n >= projectile_list.size()) {
        if (projectile_list.empty()) {
            return CURRENT_FILE_FORMAT::file_projectilev3();
        }
        return projectile_list.at(0);
    }
    return projectile_list.at(n);
}

int GameMediator::get_projectile_list_size()
{
    return projectile_list.size();
}

CURRENT_FILE_FORMAT::file_npc_v3_1_2* GameMediator::get_enemy(int n)
{
    if (enemy_list.size() == 0) {
        std::cout << "Error: Enemy_list is empty" << std::endl;
        soundManager.close_audio();
        graphicsLib::safe_sdl_quit();
        exit(0);
    }
    // boss not yet set
    if (n < 0 || n >= (int)enemy_list.size()) {
        // return first NPC to avoid errors
        if (enemy_list.empty()) {
            return NULL;
        }
        n = 0;
    }
    return &enemy_list.at(n);
}

format_v4::file_npc_extra_data *GameMediator::get_enemy_extra_data(int n)
{
    if (enemy_extra_data_list.size() == 0) {
        std::cout << "Error: Enemy_extra_data_list is empty, filling with empty datas" << std::endl;
        for (int i=0; i<enemy_list.size(); i++) {
            enemy_extra_data_list.push_back(format_v4::file_npc_extra_data());
        }

    }
    // boss not yet set
    if (n < 0 || n >= enemy_extra_data_list.size()) {
        // return first NPC to avoid errors
        n = 0;
    }
    //std::cout << "#GameMediator::get_enemy_extra_data - n[" << n << "], max[" << enemy_extra_data_list.size() << "]" << std::endl;
    return &enemy_extra_data_list.at(n);
}

int GameMediator::get_enemy_list_size()
{
    return enemy_list.size();
}

#if defined(WII) || defined(PS3)
void GameMediator::short_to_little_endian(short &s)
{
    // unsigned: shifting a negative short filled the high byte with ones, so values with a low byte >= 128 came out wrong
    unsigned short u = (unsigned short)s;
    s = (short)__builtin_bswap16(u);
}

void GameMediator::u_short_to_little_endian(unsigned short &s)
{
    short temp_short = s;
    short_to_little_endian(temp_short);
    s = temp_short;
}

void GameMediator::sint16_to_little_endian(int16_t &i)
{
    i = (i << 8) | ((i >> 8) & 0xFF);
}


void GameMediator::int_to_little_endian(int &i)
{
    // unsigned: (i>>24) of a negative int filled the upper bytes with ones (wrong for every value with a low byte >= 128,
    // e.g. the animated tiles' frame delays, which made the light bulbs blink too fast)
    i = (int)__builtin_bswap32((unsigned int)i);
}

void GameMediator::uint16_to_little_endian(Uint16 &i)
{
    int16_t temp = i;
    sint16_to_little_endian(temp);
    i = temp;
}


void GameMediator::wii_convert_npc_list() {
    for (int i=0; i<enemy_list.size(); i++) {
        short_to_little_endian(enemy_list.at(i).hp.total);
        short_to_little_endian(enemy_list.at(i).hp.current);

        sint16_to_little_endian(enemy_list.at(i).walk_range);

        sint16_to_little_endian(enemy_list.at(i).start_point.x);
        sint16_to_little_endian(enemy_list.at(i).start_point.y);
        for (int j=0; j<ANIM_TYPE_COUNT; j++) {
            for (int k=0; k<ANIM_FRAMES_COUNT; k++) {
                uint16_to_little_endian(enemy_list.at(i).sprites[j][k].duration);
                sint16_to_little_endian(enemy_list.at(i).sprites[j][k].collision_rect.x);
                sint16_to_little_endian(enemy_list.at(i).sprites[j][k].collision_rect.y);
                sint16_to_little_endian(enemy_list.at(i).sprites[j][k].collision_rect.w);
                sint16_to_little_endian(enemy_list.at(i).sprites[j][k].collision_rect.h);
            }
        }
        sint16_to_little_endian(enemy_list.at(i).sprites_pos_bg.x);
        sint16_to_little_endian(enemy_list.at(i).sprites_pos_bg.y);
        // (walk_range was converted a second time here, which undid the first conversion: the ranges were wrong)
        int_to_little_endian(enemy_list.at(i).respawn_delay);
        // the area that can be hit was never converted: garbage values made shots hit an enemy at once
        sint16_to_little_endian(enemy_list.at(i).vulnerable_area.x);
        sint16_to_little_endian(enemy_list.at(i).vulnerable_area.y);
        sint16_to_little_endian(enemy_list.at(i).vulnerable_area.w);
        sint16_to_little_endian(enemy_list.at(i).vulnerable_area.h);

    }
}

void GameMediator::wii_convert_object_list() {
    for (int i=0; i<object_list.size(); i++) {
        sint16_to_little_endian(object_list.at(i).distance);
        sint16_to_little_endian(object_list.at(i).limit);
        sint16_to_little_endian(object_list.at(i).frame_duration);
        int_to_little_endian(object_list.at(i).timer);

    }
}

void GameMediator::wii_convert_ai_list() {
    for (int i=0; i<ai_list.size(); i++) {
        for (int j=0; j<AI_MAX_STATES; j++) {
            int_to_little_endian(ai_list.at(i).states[j].chance);
            int_to_little_endian(ai_list.at(i).states[j].action);
            int_to_little_endian(ai_list.at(i).states[j].go_to);
            int_to_little_endian(ai_list.at(i).states[j].go_to_delay);
            int_to_little_endian(ai_list.at(i).states[j].extra_parameter);
        }
        for (int j=0; j<MAX_AI_REACTIONS; j++) {
            int_to_little_endian(ai_list.at(i).reactions[j].action);
            int_to_little_endian(ai_list.at(i).reactions[j].go_to);
            int_to_little_endian(ai_list.at(i).reactions[j].go_to_delay);
            int_to_little_endian(ai_list.at(i).reactions[j].extra_parameter);
        }
    }
}


void GameMediator::wii_convert_projectile_list() {


    for (int i=0; i<projectile_list.size(); i++) {
        sint16_to_little_endian(projectile_list.at(i).size.width);
        sint16_to_little_endian(projectile_list.at(i).size.height);

        Uint16 trajectory = projectile_list.at(i).trajectory;
        uint16_to_little_endian(trajectory);
    }
}

void GameMediator::wii_convert_player_list() {
    for (int i=0; i<player_list_v3_1.size(); i++) {
        sint16_to_little_endian(player_list_v3_1.at(i).sprite_hit_area.x);
        sint16_to_little_endian(player_list_v3_1.at(i).sprite_hit_area.y);
        sint16_to_little_endian(player_list_v3_1.at(i).sprite_hit_area.w);
        sint16_to_little_endian(player_list_v3_1.at(i).sprite_hit_area.h);
        for (int j=0; j<ANIM_TYPE_COUNT; j++) {
            for (int k=0; k<ANIM_FRAMES_COUNT; k++) {
                uint16_to_little_endian(player_list_v3_1.at(i).sprites[j][k].duration);
                sint16_to_little_endian(player_list_v3_1.at(i).sprites[j][k].collision_rect.x);
                sint16_to_little_endian(player_list_v3_1.at(i).sprites[j][k].collision_rect.y);
                sint16_to_little_endian(player_list_v3_1.at(i).sprites[j][k].collision_rect.w);
                sint16_to_little_endian(player_list_v3_1.at(i).sprites[j][k].collision_rect.h);
            }
        }
        for (int j=0; j<MAX_WEAPON_N; j++) {
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color1.r);
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color1.g);
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color1.b);
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color2.r);
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color2.g);
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color2.b);
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color3.r);
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color3.g);
            sint16_to_little_endian(player_list_v3_1.at(i).weapon_colors[j].color3.b);
        }
    }
}

void GameMediator::wii_convert_anim_tile_list() {
    for (int i=0; i<anim_tile_list.size(); i++) {
        for (int j=0; j<FS_ANIM_TILE_MAX_FRAMES; j++) {
            int_to_little_endian(anim_tile_list.at(i).frame_delay[j]);
        }
    }
}

void GameMediator::wii_convert_enemy_extra_data_list() {
    for (unsigned int i=0; i<enemy_extra_data_list.size(); i++) {
        CURRENT_FILE_FORMAT::file_npc_extra_data &data = enemy_extra_data_list.at(i);
        int_to_little_endian(*reinterpret_cast<int *>(&data.jump_accel_x));
        int_to_little_endian(*reinterpret_cast<int *>(&data.jump_accel_y));
        int_to_little_endian(*reinterpret_cast<int *>(&data.jump_speed_x));
        int_to_little_endian(*reinterpret_cast<int *>(&data.jump_speed_y));
        int_to_little_endian(data.extra_data_001);
        int_to_little_endian(data.extra_data_002);
        int_to_little_endian(data.extra_data_003);
        int_to_little_endian(data.extra_data_004);
        int_to_little_endian(data.extra_data_005);
        int_to_little_endian(data.extra_data_006);
        int_to_little_endian(*reinterpret_cast<int *>(&data.extra_data_007));
        int_to_little_endian(*reinterpret_cast<int *>(&data.extra_data_008));
        int_to_little_endian(*reinterpret_cast<int *>(&data.extra_data_009));
        int_to_little_endian(*reinterpret_cast<int *>(&data.extra_data_010));
        int_to_little_endian(*reinterpret_cast<int *>(&data.extra_data_011));
        int_to_little_endian(*reinterpret_cast<int *>(&data.extra_data_012));
    }
}
#endif

GameMediator::GameMediator()
{
    enemy_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_npc_v3_1_2>("game_enemy_list_3_1_2.dat");
    enemy_extra_data_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_npc_extra_data>("game_enemy_extra_data_list_4.dat");

    object_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_object>("game_object_list.dat");
    ai_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_artificial_inteligence>("game_ai_list.dat");
    projectile_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_projectilev3>("data/game_projectile_list_v3.dat");

    anim_tile_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_anim_block>("anim_block_list.dat");
    player_list_v3_1 = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_player_v3_1_1>("player_list_v3_1_1.dat");

#if defined(WII) || defined(PS3)
    wii_convert_npc_list();
    wii_convert_object_list();
    wii_convert_ai_list();
    wii_convert_projectile_list();
    wii_convert_player_list();
    wii_convert_anim_tile_list();
    wii_convert_enemy_extra_data_list();
#endif
    // add some dummy data for game not to crash
    if (projectile_list.size() == 0) {
        projectile_list.push_back(CURRENT_FILE_FORMAT::file_projectilev3());
    }
    if (player_list_v3_1.size() == 0) {
        for (int i=0; i<FS_MAX_PLAYERS; i++) {
            player_list_v3_1.push_back(CURRENT_FILE_FORMAT::file_player_v3_1_1(i));
        }
    }
}

