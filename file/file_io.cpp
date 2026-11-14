#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <sys/stat.h>
#include <cstdlib>

#include "logger.h"
#include "file_io.h"
#ifdef PS3
#include "../ports/ps3/ps3_platform.h"
#include <sys/file.h>
#endif
#ifdef PSP
#include "../ports/psp/psp_platform.h"
#endif
#include "fio_diag.h"
#include "convert.h"
#include "../aux_tools/stringutils.h"
#include "../aux_tools/exception_manager.h"

#ifdef DREAMCAST
#include <kos.h>
#elif PLAYSTATION2
typedef struct {
    char displayname[64];
    int  dircheck;
    char filename[256];
} entries;
#endif

#ifdef ANDROID
#include <android/log.h>
#endif

extern std::string FILEPATH;
extern std::string SAVEPATH;
extern std::string GAMEPATH;
extern std::string GAMENAME;
extern bool GAME_FLAGS[FLAG_COUNT];

// versioned file for config, so we can force resetting it
#define CONFIG_FILENAME "/config_v205.sav"
#define CONFIG_FILENAME_OLD "/config_v204.sav"

// ************************************************************************************************************* //


#if defined(WII) || defined(PS3)
void short_to_little_endian(short &s)
{
    // unsigned: shifting a negative short filled the high byte with ones, so values with a low byte >= 128 came out wrong
    unsigned short u = (unsigned short)s;
    s = (short)__builtin_bswap16(u);
}

void u_short_to_little_endian(unsigned short &s)
{
    short temp_short = s;
    short_to_little_endian(temp_short);
    s = temp_short;
}

void int_to_little_endian(int &i)
{
    // unsigned: (i>>24) of a negative int filled the upper bytes with ones (wrong for every value with a low byte >= 128,
    // e.g. the animated tiles' frame delays, which made the light bulbs blink too fast)
    i = (int)__builtin_bswap32((unsigned int)i);
}

void u_int_to_little_endian(unsigned int &s)
{
    int temp_int = s;
    int_to_little_endian(temp_int);
    s = temp_int;
}

void sint16_to_little_endian(int16_t &i)
{
     i = (i << 8) | ((i >> 8) & 0xFF);
}
/*
to convert from big endian to little endian a signed short this function may be used
(from: convert big endian to little endian in C [without using provided func] )
int16_t swap_int16( int16_t val )
{
return (val << 8) | ((val >> 8) & 0xFF);
}
So going back to your code
uint8_t buffer[4];
[inputStream read:buffer maxLength:4];
You may try:
int16_t *value1;
int16_t *value2;
// set the pointers to the correct buffer location
value1 = (int16_t *)(&buffer[0]);
value2 = (int16_t *)(&buffer[2]);
// perform the conversion
*value1 = swap_int16( *value1 );
*value2 = swap_int16( *value2 );
// finally you may want to check the result
printf("Value1: %d\n", *value1 );
printf("Value2: %d\n", *value2 );
Note that this approach will swap the original bytes in buffer



>> MAP::LOAD_NPCS.map[0].id[0] converted-x[193] <<
>> MAP::LOAD_NPCS.map[0].id[1] converted-x[34] <<
>> MAP::LOAD_NPCS.map[0].id[3] converted-x[2] <<
>> MAP::LOAD_NPCS.map[2].id[0] converted-x[17] <<


2 -> 2
6 -> 17
35 -> 34
194 -> 193

*/
#endif

namespace format_v4 {

    file_io::file_io()
    {
        sufix = "_v301";
    }



    void file_io::write_game(format_v4::file_game& data_in) const {
        std::ofstream fp;
        std::string filename = "";


// -------------------------------------- GAME -------------------------------------- //
        filename = std::string(FILEPATH) + "/game_properties" + sufix + ".dat";
        fio_diag::open_out(fp, __func__, filename);



        fp.write(reinterpret_cast<char *>(&data_in.version), sizeof(float));
        fp.write(reinterpret_cast<char *>(&data_in.name), sizeof(char) * FS_CHAR_NAME_SIZE);
        fp.write(reinterpret_cast<char *>(&data_in.semi_charged_projectile_id), sizeof(Sint8));
        fp.write(reinterpret_cast<char *>(&data_in.player_items), sizeof(Sint8) * FS_PLATER_ITEMS_N);
        fp.write(reinterpret_cast<char *>(&data_in.stage_face_filename), sizeof(char) * MAX_STAGES * FS_FACE_FILENAME_MAX);
        fp.write(reinterpret_cast<char *>(&data_in.stages_face_name), sizeof(char) * MAX_STAGES * FS_CHAR8_NAME_SIZE);

        fp.write(reinterpret_cast<char *>(&data_in.boss_music_filename), sizeof(char) * FS_CHAR_NAME_SIZE);
        fp.write(reinterpret_cast<char *>(&data_in.final_boss_music_filename), sizeof(char) * FS_CHAR_NAME_SIZE);
        fp.write(reinterpret_cast<char *>(&data_in.got_weapon_music_filename), sizeof(char) * FS_CHAR_NAME_SIZE);
        fp.write(reinterpret_cast<char *>(&data_in.game_over_music_filename), sizeof(char) * FS_CHAR_NAME_SIZE);
        fp.write(reinterpret_cast<char *>(&data_in.stage_select_music_filename), sizeof(char) * FS_CHAR_NAME_SIZE);
        fp.write(reinterpret_cast<char *>(&data_in.game_start_screen_music_filename), sizeof(char) * FS_CHAR_NAME_SIZE);

        fp.write(reinterpret_cast<char *>(&data_in.use_second_castle), sizeof(bool));
        fp.write(reinterpret_cast<char *>(&data_in.game_style), sizeof(Uint8));
        fp.write(reinterpret_cast<char *>(&data_in.final_boss_id), sizeof(Uint8));

        fio_diag::stream_write_ok(__func__, filename, fp);
        fp.close();



// -------------------------------------- WEAPONS -------------------------------------- //
        // file_weapon weapons[FS_MAX_WEAPONS]
        filename = std::string(FILEPATH) + "/game_weapons" + sufix + ".dat";
        fio_diag::open_out(fp, __func__, filename);
        fp.write(reinterpret_cast<char *>(&data_in.weapons), sizeof(file_weapon) * FS_MAX_WEAPONS);
        fio_diag::stream_write_ok(__func__, filename, fp);
        fp.close();


// -------------------------------------- TROPHIES -------------------------------------- //
        // st_file_trophy trophies[TROPHIES_MAX]
        filename = std::string(FILEPATH) + "/game_trophies" + sufix + ".dat";
        fio_diag::open_out(fp, __func__, filename);
        fp.write(reinterpret_cast<char *>(&data_in.trophies), sizeof(st_file_trophy) * TROPHIES_MAX);
        fio_diag::stream_write_ok(__func__, filename, fp);
        fp.close();


// -------------------------------------- ARMOR PIECES -------------------------------------- //
        // st_armor_piece armor_pieces[FS_PLAYER_ARMOR_PIECES_MAX]
        filename = std::string(FILEPATH) + "/game_armorPieces" + sufix + ".dat";
        fio_diag::open_out(fp, __func__, filename);
        fp.write(reinterpret_cast<char *>(&data_in.armor_pieces), sizeof(st_armor_piece) * FS_PLAYER_ARMOR_PIECES_MAX);
        fio_diag::stream_write_ok(__func__, filename, fp);
        fp.close();


// -------------------------------------- WEAPON MENU COLORS -------------------------------------- //
        // st_color weapon_menu_colors[MAX_WEAPON_N];
        filename = std::string(FILEPATH) + "/game_weaponMenuColors" + sufix + ".dat";
        fio_diag::open_out(fp, __func__, filename);
        fp.write(reinterpret_cast<char *>(&data_in.weapon_menu_colors), sizeof(st_color) * MAX_WEAPON_N);
        fio_diag::stream_write_ok(__func__, filename, fp);
        fp.close();

    }




    void file_io::write_all_stages(format_v4::file_stages &stages_data_in) const
    {
        std::ofstream fp;
        std::string filename = std::string(FILEPATH) + "/stages" + sufix + ".dat";
        fio_diag::open_out(fp, __func__, filename);
        fp.write(reinterpret_cast<char *>(&stages_data_in), sizeof(struct format_v4::file_stages));
        fio_diag::stream_write_ok(__func__, filename, fp);
        fp.close();
    }



    void file_io::read_game(format_v4::file_game& data_out) const {
        FILE *fp;
        std::string filename = "";


        bool USE_NEW_READ = true;
        if (USE_NEW_READ == false) {
            filename = std::string(FILEPATH) + "/game" + sufix + ".dat";
            fp = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename), "rb");
            if (!fp) {
                std::cout << "ERROR: file_io::read_game - file '" << filename << "' not found." << std::endl;
                fflush(stdout);
                return;
            }
            int read_result = fio_diag::fread_logged(__func__, filename, &data_out, sizeof(struct format_v4::file_game), 1, fp);
            if (read_result < 1) {
                std::cout << "ERROR: file_io::read_game - Error reading struct data from game file '" << filename << "'." << std::endl;
                fflush(stdout);
                fclose(fp);
                exception_manager::throw_general_exception(std::string("file_io::read_game - Error reading data from file."), filename);
            }
            fclose(fp);
            return;
        }
// -------------------------------------- GAME -------------------------------------- //
        // float version;
        // char name[FS_CHAR_NAME_SIZE];
        // Sint8 semi_charged_projectile_id;
        // Sint8 player_items[FS_PLATER_ITEMS_N];
        // char stage_face_filename[MAX_STAGES][FS_FACE_FILENAME_MAX]
        filename = std::string(FILEPATH) + "/game_properties" + sufix + ".dat";
        fp = fio_diag::fopen_required(__func__, StringUtils::clean_filename(filename), "rb");
        if (!fp) {
            std::cout << "ERROR: file_io::read_game - file '" << filename << "' not found." << std::endl;
            return;
        }


        unsigned int res;
        res = fio_diag::fread_logged(__func__, filename, &data_out.version, sizeof(float), 1, fp);
        if (res != 1) {
            std::cout << "ERROR: file_io::read_game - res: " << res << ", sizeof(float): " << sizeof(float) << ", Error reading struct data [version2] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        res = fio_diag::fread_logged(__func__, filename, &data_out.name, sizeof(char), FS_CHAR_NAME_SIZE, fp);
        if (res != FS_CHAR_NAME_SIZE) {
            std::cout << "ERROR: file_io::read_game - res: " << res << ", sizeof(char): " << sizeof(char) << ", Error reading struct data from [name] game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.semi_charged_projectile_id, sizeof(Sint8), 1, fp) != 1) {
            std::cout << "ERROR: file_io::read_game - Error reading struct data [semi_charged_projectile_id] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.player_items, sizeof(Sint8), FS_PLATER_ITEMS_N, fp) != FS_PLATER_ITEMS_N) {
            std::cout << "ERROR: file_io::read_game - Error reading struct data [player_items] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.stage_face_filename, sizeof(char), (MAX_STAGES*FS_FACE_FILENAME_MAX), fp) != MAX_STAGES*FS_FACE_FILENAME_MAX) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [stage_face_filename] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.stages_face_name, sizeof(char), (MAX_STAGES*FS_CHAR8_NAME_SIZE), fp) != MAX_STAGES*FS_CHAR8_NAME_SIZE) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [stages_face_name] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }

        if (fio_diag::fread_logged(__func__, filename, &data_out.boss_music_filename, sizeof(char), (FS_CHAR_NAME_SIZE), fp) != FS_CHAR_NAME_SIZE) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [boss_music_filename] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.final_boss_music_filename, sizeof(char), (FS_CHAR_NAME_SIZE), fp) != FS_CHAR_NAME_SIZE) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [final_boss_music_filename] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.got_weapon_music_filename, sizeof(char), (FS_CHAR_NAME_SIZE), fp) != FS_CHAR_NAME_SIZE) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [got_weapon_music_filename] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.game_over_music_filename, sizeof(char), (FS_CHAR_NAME_SIZE), fp) != FS_CHAR_NAME_SIZE) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [game_over_music_filename] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.stage_select_music_filename, sizeof(char), (FS_CHAR_NAME_SIZE), fp) != FS_CHAR_NAME_SIZE) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [stage_select_music_filename] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }

        if (fio_diag::fread_logged(__func__, filename, &data_out.game_start_screen_music_filename, sizeof(char), (FS_CHAR_NAME_SIZE), fp) != FS_CHAR_NAME_SIZE) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [stage_select_music_filename] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }

        if (fio_diag::fread_logged(__func__, filename, &data_out.use_second_castle, sizeof(bool), 1, fp) != 1) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [use_second_castle] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.game_style, sizeof(Uint8), 1, fp) != 1) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [game_style] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.final_boss_id, sizeof(Uint8), 1, fp) != 1) {
            std::cout << "ERROR: file_io::read_game res: - Error reading struct data [final_boss_id] from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }

        fclose(fp);


// -------------------------------------- WEAPONS -------------------------------------- //
        // file_weapon weapons[FS_MAX_WEAPONS]
        filename = std::string(FILEPATH) + "/game_weapons" + sufix + ".dat";
        filename = StringUtils::clean_filename(filename);
        fp = fio_diag::fopen_required(__func__, StringUtils::clean_filename(filename), "rb");
        if (!fp) {
            std::cout << "ERROR: file_io::read_game - file '" << filename << "' not found." << std::endl;
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.weapons, sizeof(file_weapon), FS_MAX_WEAPONS, fp) != FS_MAX_WEAPONS) {
            std::cout << "ERROR: file_io::read_game[weapons] - Error reading data from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        fclose(fp);


// -------------------------------------- TROPHIES -------------------------------------- //
        // st_file_trophy trophies[TROPHIES_MAX]
        filename = std::string(FILEPATH) + "/game_trophies" + sufix + ".dat";
        filename = StringUtils::clean_filename(filename);
        fp = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename), "rb");
        if (!fp) {
            std::cout << "ERROR: file_io::read_game - file '" << filename << "' not found." << std::endl;
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.trophies, sizeof(st_file_trophy), TROPHIES_MAX, fp) != TROPHIES_MAX) {
            std::cout << "ERROR: file_io::read_game[trophies] - Error reading data from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        fclose(fp);


// -------------------------------------- ARMOR PIECES -------------------------------------- //
        // st_armor_piece armor_pieces[FS_PLAYER_ARMOR_PIECES_MAX]
        filename = std::string(FILEPATH) + "/game_armorPieces" + sufix + ".dat";
        filename = StringUtils::clean_filename(filename);
        fp = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename), "rb");
        if (!fp) {
            std::cout << "ERROR: file_io::read_game - file '" << filename << "' not found." << std::endl;
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.armor_pieces, sizeof(st_armor_piece), FS_PLAYER_ARMOR_PIECES_MAX, fp) != FS_PLAYER_ARMOR_PIECES_MAX) {
            std::cout << "ERROR: file_io::read_game[armor_pieces] - Error reading data from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        fclose(fp);



// -------------------------------------- WEAPON MENU COLORS -------------------------------------- //
        // st_color weapon_menu_colors[MAX_WEAPON_N];
        filename = std::string(FILEPATH) + "/game_weaponMenuColors" + sufix + ".dat";
        filename = StringUtils::clean_filename(filename);

        fp = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename), "rb");
        if (!fp) {
            std::cout << "ERROR: file_io::read_game - file '" << filename << "' not found." << std::endl;
            return;
        }
        if (fio_diag::fread_logged(__func__, filename, &data_out.weapon_menu_colors, sizeof(st_color), MAX_WEAPON_N, fp) != MAX_WEAPON_N) {
            std::cout << "ERROR: file_io::read_game[armor_pieces] - Error reading data from game file '" << filename << "'." << std::endl;
            fclose(fp);
            return;
        }
        fclose(fp);

#if defined(WII) || defined(PS3)
        wii_convert_game_data(data_out);
#endif
    }


    void file_io::read_all_stages(format_v4::file_stages& stages_data_out)
    {
        std::ifstream fp;
        std::string filename = std::string(FILEPATH) + "/stages" + sufix + ".dat";
        filename = StringUtils::clean_filename(filename);
        if (fio_diag::open_in(fp, __func__, filename) == false) {
            return;
        }
        fp.read(reinterpret_cast<char *>(&stages_data_out), sizeof(struct format_v4::file_stages));
        fio_diag::stream_read_ok(__func__, filename, fp, sizeof(struct format_v4::file_stages));
        fp.close();
    }


    void file_io::read_stage(format_v4::file_stage &stages_data_out, unsigned short stage_n)
    {
        FILE *fp;
        std::string filename = std::string(FILEPATH) + "/stages" + sufix + ".dat";
        filename = StringUtils::clean_filename(filename);

        // The stage list screens ask for every stage one by one (60+ opens of the same small file per visit,
        // slow on SD cards): the file is read once and served from memory while the file name stays the same.
        static std::string cached_filename;
        static std::vector<format_v4::file_stage> cached_stages;
        if (cached_filename != filename) {
            cached_stages.clear();
            cached_filename = filename;
            FILE *cfp = fopen(filename.c_str(), "rb");
            if (cfp) {
                format_v4::file_stage one;
                while (fread(&one, sizeof(format_v4::file_stage), 1, cfp) == 1) /*EOF ends the loop*/ {
                    cached_stages.push_back(one);
                }
                fclose(cfp);
            }
            if (cached_stages.empty()) {
                cached_filename.clear(); // nothing usable: try the file again next time
            }
        }
        if (stage_n < cached_stages.size()) {
            stages_data_out = cached_stages[stage_n];
            return;
        }

        fp = fio_diag::fopen_required(__func__, StringUtils::clean_filename(filename), "rb");
        if (!fp) {
            printf("ERROR.read_stage: Could not read stage '%s'\n", filename.c_str());
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### ERROR.read_stage: Could not read stage '%s'] ###", filename.c_str());
#endif

            fflush(stdout);
            return;
        }

#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### file_io::read_stage, stage_n[%d]] ###", stage_n);
#endif


        fseek(fp, sizeof(format_v4::file_stage) * stage_n, SEEK_SET);
        size_t read_result = fio_diag::fread_logged(__func__, filename, &stages_data_out, sizeof(struct format_v4::file_stage), 1, fp);
        if (read_result != 1) {
            std::cout << "ERROR: file_io::read_game - Error reading struct data from stage file, read_result[" << read_result << "], expected[" << sizeof(struct format_v4::file_stage) << "]" << std::endl;
#ifdef ANDROID
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "### ERROR.read_stage:Error reading struct data from stage file ###");
#endif
            fflush(stdout);
            fclose(fp);
            return;
        }
        fclose(fp);
    }

    void file_io::read_all_maps(file_map (&data_out)[FS_MAX_STAGES][FS_STAGE_MAX_MAPS])
    {
        std::ifstream fp;
        std::string filename = std::string(FILEPATH) + std::string("/maps.dat");
        filename = StringUtils::clean_filename(filename);
        if (fio_diag::open_in(fp, __func__, filename) == false) {
            return;
        }
        // SWOKE //
        for (int i=0; i<4; i++) {
            for (int j=0; j<5; j++) {
                // ignore extra maps
                if (j >= 3) {
                    file_map temp_map;
                    fp.read(reinterpret_cast<char *>(&temp_map), sizeof(file_map));
                    fio_diag::stream_read_ok(__func__, filename, fp, sizeof(file_map));
                }
            }
        }

        fp.close();
    }


    void file_io::read_all_maps_v2(file_map_v2 (&data_out)[FS_MAX_STAGES][FS_STAGE_MAX_MAPS])
    {
        std::ifstream fp;
        std::string filename = std::string(FILEPATH) + std::string("/maps_v2.dat");
        filename = StringUtils::clean_filename(filename);
        if (fio_diag::open_in(fp, __func__, filename) == false) {
            return;
        }
        for (int i=0; i<FS_MAX_STAGES; i++) {
            for (int j=0; j<FS_STAGE_MAX_MAPS; j++) {
                fp.read(reinterpret_cast<char *>(&data_out[i][j]), sizeof(file_map_v2));
                if (fio_diag::stream_read_ok(__func__, filename, fp, sizeof(file_map_v2)) == false) {
                    fp.close();
                    return;
                }
            }
        }
        fp.close();
    }

    void file_io::write_all_maps_v2(file_map_v2 (&data_in)[FS_MAX_STAGES][FS_STAGE_MAX_MAPS])
    {
        std::string filename = std::string(FILEPATH) + "/maps_v2.dat";
        std::ofstream fp;
        fio_diag::open_out(fp, __func__, filename);
        for (int i=0; i<FS_MAX_STAGES; i++) {
            for (int j=0; j<FS_STAGE_MAX_MAPS; j++) {
                fp.write(reinterpret_cast<char *>(&data_in[i][j]), sizeof(file_map_v2));
            }
        }
        fio_diag::stream_write_ok(__func__, filename, fp);
        fp.close();
    }

    void file_io::read_stage_maps_v2(int stage_id, file_map_v2 (&data_out)[FS_STAGE_MAX_MAPS])
    {
        std::ifstream fp;
        std::string filename = std::string(FILEPATH) + std::string("/maps_v2.dat");
        filename = StringUtils::clean_filename(filename);
        if (fio_diag::open_in_required(fp, __func__, filename) == false) {
            return;
        }

        int fpos = stage_id * FS_STAGE_MAX_MAPS * sizeof(file_map_v2);
        fp.seekg(fpos, std::ios::beg);

        for (int j=0; j<FS_STAGE_MAX_MAPS; j++) {
            fp.read(reinterpret_cast<char *>(&data_out[j]), sizeof(file_map_v2));
            if (fio_diag::stream_read_ok(__func__, filename, fp, sizeof(file_map_v2)) == false) {
                break;
            }
        }

        #if defined(WII) || defined(PS3)
        wii_convert_map_data(data_out);
        #endif
        fp.close();
    }

    // TODO: optimize to read only the data we need //
    std::vector<CURRENT_FILE_FORMAT::file_map_npc_v2> file_io::read_map_enemy_list(int stage_id)
    {
        std::vector<CURRENT_FILE_FORMAT::file_map_npc_v2> res;
        std::vector<CURRENT_FILE_FORMAT::file_map_npc_v2> temp = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_map_npc_v2>(std::string("/map_npc_data.dat"));
        for (unsigned int i=0; i<temp.size(); i++) {
#if defined(WII) || defined(PS3)
            wii_convert_map_npc_data(temp[i]);
#endif
            if (temp[i].stage_id == stage_id) {
                res.push_back(temp[i]);
            }
        }
        return res;
    }

    // TODO: optimize to read only the data we need //
    std::vector<CURRENT_FILE_FORMAT::file_map_object_v2> file_io::read_map_object_list(int stage_id)
    {
        std::vector<CURRENT_FILE_FORMAT::file_map_object_v2> res;
        std::vector<CURRENT_FILE_FORMAT::file_map_object_v2> temp = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_map_object_v2>(std::string("/map_object_data.dat"));
        for (unsigned int i=0; i<temp.size(); i++) {
#if defined(WII) || defined(PS3)
            wii_convert_map_object_data(temp[i]);
#endif
            if (temp[i].stage_id == stage_id) {
                res.push_back(temp[i]);
            }
        }
        return res;
    }

    // TODO: improve this in new engine
    int file_io::get_last_stage()
    {
        int res = CASTLE1_STAGE5;
        CURRENT_FILE_FORMAT::file_game temp_game_data;
        read_game(temp_game_data);
        std::vector<CURRENT_FILE_FORMAT::file_map_npc_v2> npc_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_map_npc_v2>(std::string("/map_npc_data.dat"));
        std::vector<CURRENT_FILE_FORMAT::file_npc_v3_1_2> temp_enemy_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_npc_v3_1_2>("game_enemy_list_3_1_2.dat");

        for (unsigned int i=0; i<npc_list.size(); i++) {
            // TODO: check for spawns that are final boss but not in map-data
            if (npc_list.at(i).stage_id >= CASTLE1_STAGE1 && npc_list.at(i).id_npc >= 0 && (unsigned int)npc_list.at(i).id_npc < temp_enemy_list.size() && temp_game_data.final_boss_id == npc_list.at(i).id_npc) {
                return npc_list.at(i).stage_id;
            }
        }

        // search through npcs spawn actions or reactions
        std::vector<CURRENT_FILE_FORMAT::file_artificial_inteligence> ai_list = fio_cmm.load_from_disk<CURRENT_FILE_FORMAT::file_artificial_inteligence>("game_ai_list.dat");
        int spanwer_npc = -1;
        for (unsigned int i=0; i<ai_list.size(); i++) {
            if ((ai_list.at(i).reactions[AI_REACTION_DEAD].action == AI_ACTION_REPLACE_NPC || ai_list.at(i).reactions[AI_REACTION_DEAD].action == AI_ACTION_SPAWN_NPC) && ai_list.at(i).reactions[AI_REACTION_DEAD].extra_parameter == temp_game_data.final_boss_id) {
                spanwer_npc = i;
                break;
            }
        }

        if (spanwer_npc != -1) {
            for (unsigned int i=0; i<npc_list.size(); i++) {
                // TODO: check for spawns that are final boss but not in map-data
                if (npc_list.at(i).id_npc == spanwer_npc) {
                    return npc_list.at(i).stage_id;
                }
            }
        }
        return res;
    }

    bool file_io::file_exists(std::string filename) const
    {
        //log::get_instance()->write(std::string("file_io::file_exists.filename[").append(filename).append(std::string("]")));
        bool res = false;
        FILE *fp;
        fp = fopen(StringUtils::clean_filename(filename).c_str(), "rb"); // an existence probe: a missing file is a normal answer, so no log
        if (fp) {
            res = true;
            fclose(fp);
        }
        return res;
    }

    // The game folders were called RockDroid1/RockDroid2 until the rename to Rockbot1/Rockbot2. The folder name is also part of
    // the save file names, so the old name is still needed to find saves and to ignore the old folder left behind by an update.
    static std::string legacy_game_name(const std::string &name)
    {
        if (name.size() == 8 && name.compare(0, 7, "Rockbot") == 0) {
            return std::string("RockDroid") + name.substr(7);
        }
        return std::string();
    }

    std::vector<std::string> file_io::read_game_list()
    {
        std::string filename = GAMEPATH + "/games/";
        filename = StringUtils::clean_filename(filename);
        std::vector<std::string> res = read_directory_list(filename, true);
        // an update of the Android app extracts the new Rockbot1 next to the old RockDroid1 folder (same game, stale copy):
        // do not offer it as a second game
        for (size_t i = 0; i < res.size(); i++) {
            std::string legacy = legacy_game_name(res[i]);
            if (legacy.empty()) {
                continue;
            }
            for (size_t j = res.size(); j-- > 0; ) {
                if (res[j] == legacy) {
                    res.erase(res.begin() + j);
                    if (j < i) {
                        i--;
                    }
                }
            }
        }
        return res;
    }

    // Saves of the game GAMENAME written under its old name (RockDroid1_00.sav) are copied to the new name (Rockbot1_00.sav),
    // unless a save with the new name already exists. The old files stay where they are.
    void file_io::migrate_legacy_saves()
    {
#if !defined(PSP) && !defined(PLAYSTATION2)
        std::string legacy = legacy_game_name(GAMENAME);
        if (legacy.empty()) {
            return;
        }
        std::string dir_path = StringUtils::clean_filename(std::string(SAVEPATH) + "/");
        DIR *dir = opendir(dir_path.c_str());
        if (dir == NULL) {
            return;
        }
        std::vector<std::string> names;
        for (dirent *entry = readdir(dir); entry != NULL; entry = readdir(dir)) {
            names.push_back(std::string(entry->d_name));
        }
        closedir(dir);
        for (size_t i = 0; i < names.size(); i++) {
            const std::string &name = names[i];
            if (name.size() < legacy.size() + 4 || name.compare(0, legacy.size(), legacy) != 0 || name.compare(name.size() - 4, 4, ".sav") != 0) {
                continue;
            }
            std::string rest = name.substr(legacy.size());   // ".sav" or "_00.sav"
            if (rest[0] != '.' && rest[0] != '_') {
                continue;
            }
            std::string from = StringUtils::clean_filename(std::string(SAVEPATH) + "/" + name);
            std::string to = StringUtils::clean_filename(std::string(SAVEPATH) + "/" + GAMENAME + rest);
            if (file_exists(to)) {
                continue;
            }
            FILE *in = fopen(from.c_str(), "rb");
            if (in == NULL) {
                continue;
            }
            FILE *out = fopen(to.c_str(), "wb");
            bool ok = (out != NULL);
            char buffer[4096];
            size_t n;
            while (ok && (n = fread(buffer, 1, sizeof(buffer), in)) > 0) {
                ok = (fwrite(buffer, 1, n, out) == n);
            }
            fclose(in);
            if (out != NULL) {
                ok = (fclose(out) == 0) && ok;
            }
            if (!ok) {
                remove(to.c_str());   // never leave a half-copied save under the new name
            }
        }
#endif
    }

    // @TODO: make this work in multiplatform
    // http://stackoverflow.com/questions/612097/how-can-i-get-the-list-of-files-in-a-directory-using-c-or-c
    std::vector<std::string> file_io::read_directory_list(std::string filename, bool dir_only)
    {
        std::vector<std::string> res;
        filename = StringUtils::clean_filename(filename);

#ifdef PSP
        (void)dir_only;
        return psp_platform::read_games_directory(filename);
#endif

        DIR *dir = opendir(filename.c_str());
        if (dir == NULL) {
            return res;
        }

#if !defined(PLAYSTATION2)
        dirent *entry = readdir(dir);

        while (entry != NULL) {
            std::string dir_name = std::string(entry->d_name);
            if (dir_name != "." && dir_name != "..") {
                DIR *child_dir;
                std::string child_dir_path = filename + std::string("/") + dir_name;
                child_dir = opendir (child_dir_path.c_str());

                if (dir_only == true && child_dir != NULL) {
                    res.push_back(dir_name);
                } else if (dir_only == false && child_dir == NULL) {
                    res.push_back(dir_name);
                }
                if (child_dir != NULL) {
                    closedir(child_dir);
                }
            }
            entry = readdir(dir);

        }
        closedir(dir);
#else
        // TODO: support both
        res.push_back(std::string("Rockbot1"));
        res.push_back(std::string("Rockbot2"));
        /*
        if (filename.find("cdfs:") != std::string::npos) {
            // @TODO
            //ps2_listcdvd(filename, res);
        } else {
            ps2_listfiles(filename, res);
        }
        */
#endif
        return res;

    }



    std::vector<std::string> file_io::read_file_list(std::string filename)
    {
        return read_directory_list(filename, false);
    }




    bool file_io::can_access_castle(st_save &data_in)
    {
        for (int i=0; i<CASTLE1_STAGE1; i++) {
            if (data_in.stages[i] == 0) {
                return false;
            }
        }
        return true;
    }

    static std::string newest_variant(const std::string &path); // defined with the save writers below

    void file_io::load_config(format_v4::st_game_config& config)
    {
        std::string filename = std::string(SAVEPATH) + CONFIG_FILENAME;
        filename = StringUtils::clean_filename(filename);

        std::string filename_old = std::string(SAVEPATH) + CONFIG_FILENAME_OLD;
        filename_old = StringUtils::clean_filename(filename_old);


        if (!file_exists(filename) && file_exists(filename_old)) {
            FILE *fp_old = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename_old), "rb");
            if (!fp_old) {
                std::cout << "WARNING: Could not read config file '" << filename.c_str() << "'." << std::endl;
            } else {
                format_v4_old::st_game_config config_old;
                int read_result = fio_diag::fread_logged(__func__, filename_old, &config_old, sizeof(struct format_v4_old::st_game_config), 1, fp_old);
                if (read_result < 1) {
                    printf("ERROR: file_io::read_game - Error reading struct data from game file '%s'.\n", filename.c_str());
                    fflush(stdout);
                    fclose(fp_old);
                    return;
                }
                fclose(fp_old);
                config = config_old;
            }
        } else {
            const std::string config_path = newest_variant(StringUtils::clean_filename(filename));
            FILE *fp = fio_diag::fopen_logged(__func__, config_path, "rb", true);
            if (!fp) {
                std::cout << "WARNING: Could not read config file '" << filename.c_str() << "'." << std::endl;
            } else {
                int read_result = fio_diag::fread_logged(__func__, config_path, &config, sizeof(struct format_v4::st_game_config), 1, fp);
                if (read_result < 1) {
                    printf("ERROR: file_io::read_game - Error reading struct data from game file '%s'.\n", filename.c_str());
                    fflush(stdout);
                    fclose(fp);
                    return;
                }
                fclose(fp);
            }
        }

        fio_diag::say("NOTE: load_config: values after reading '%s' (defaults if it could not be read): platform %d (this build %d), sdl_version %d, performance mode %d", filename.c_str(),
                      (int)config.platform, (int)config.get_current_platform(), (int)config.sdl_version, (int)config.graphics_performance_mode);
        if (config.get_current_platform() != config.platform) {
            config.reset();
        }
        if (config.sdl_version != SDL_MAJOR_VERSION) {
//            std::cout << "INFO: SDL version changed (config=" << (int)config.sdl_version << ", build=" << SDL_MAJOR_VERSION << "), resetting config." << std::endl;
            config.reset();
        }
#ifndef PC
        config.video_filter = VIDEO_FILTER_NOSCALE;
//        std::cout << "IO::load_config - SET video_filter to " << VIDEO_FILTER_NOSCALE << ", value: " << config.video_filter << std::endl;
#endif
#ifdef PLAYSTATION2
        config.reset();
#endif
        if (config.volume_music == 0) {
            config.volume_music = 128;
        }
        if (config.volume_sfx == 0) {
            config.volume_sfx = 128;
        }

    }

    // ---- writing saves and config ------------------------------------------------------------------------------
    // On a real PS3 a save file the game had created itself could not be opened for writing again (errno 13), so every save
    // failed. The cause is not known (PSL1GHT's open() chmods every created file, its write() hides lv2 write errors), so on
    // the PS3 the file is written with several methods in turn, the first that works wins, and what happened is logged:
    //   1. fopen "wb"   2. fopen "r+b" (rewrite in place, no truncation; the saves have a fixed size)
    //   3. write "<name>.tmp" and rename it over the file   4. write "<name>.new" (the readers use the newest of both files)
    // Every method checks fwrite/fclose and the size on disk. Other platforms use method 1 only, as before.
    static long size_on_disk(const std::string &path)
    {
        fio_diag::OpMark mark_op("size check", path);
        FILE *fp = fopen(path.c_str(), "rb");
        if (fp == NULL) {
            return -1;
        }
        fseek(fp, 0, SEEK_END);
        long size = ftell(fp);
        fclose(fp);
        return size;
    }

    // PSL1GHT's open() chmods every file it creates to 0644 and the game's own process is not allowed to open such a file for
    // writing again (errno 13: the saves the game created itself could never be overwritten, only an FTP client could).
    // Making the file writable for everybody after it is created, and before a failed overwrite is tried again, fixes that
    // if the chmod is allowed; the raw lv2 result is logged (0 = done) to find out when it is not.
    static void make_writable(const std::string &path, const char *why)
    {
#ifdef PS3
        const s32 r = sysLv2FsChmod(path.c_str(), 0666);
        static unsigned int logged = 0;
        if (logged < 20 || r != 0) {
            logged++;
            fio_diag::say("%s: chmod 0666 of '%s' (%s) -> 0x%08X (0 = done)", r == 0 ? "NOTE" : "ERROR", path.c_str(), why, (unsigned)r);
        }
#else
        (void)path;
        (void)why;
#endif
    }

    static bool write_file_with_mode(const std::string &path, const void *data, size_t size, const char *mode)
    {
        FILE *fp = fio_diag::fopen_logged("write_file", path, mode);
        if (fp == NULL) {
            return false;
        }
        bool ok = (fio_diag::fwrite_logged("write_file", path, data, 1, size, fp) == size);
        errno = 0;
        if (fflush(fp) != 0) {
            fio_diag::say("ERROR: write_file: fflush of '%s' failed: errno %d (%s)", path.c_str(), errno, strerror(errno));
            ok = false;
        }
        if (fio_diag::fclose_logged("write_file", path, fp) == false) {
            ok = false;
        }
        if (ok == true) {
            make_writable(path, "after writing"); // the call verified on the console; fio_diag also does it at open time
        }
#ifdef PS3
        // PSL1GHT's write() returns the byte count even when the lv2 write failed: read the size back
        if (ok == true && size_on_disk(path) != (long)size) {
            fio_diag::say("ERROR: write_file: '%s' written with \"%s\" but the size on disk is %ld, expected %d", path.c_str(), mode, size_on_disk(path), (int)size);
            ok = false;
        }
#endif
        return ok;
    }

    static bool write_file_with_fallbacks_once(const std::string &path, const void *data, size_t size)
    {
        if (write_file_with_mode(path, data, size, "wb") == true) {
            return true;
        }
#ifdef PS3
        // the file exists but the game may not write it: open the permissions and try the plain overwrite again
        make_writable(path, "after a refused overwrite");
        if (write_file_with_mode(path, data, size, "wb") == true) {
            fio_diag::say("NOTE: write_file: '%s' written after the chmod", path.c_str());
            return true;
        }
        static unsigned int fallbacks_logged = 0;
        const bool log_it = (fallbacks_logged < 12);
        fallbacks_logged++;
        // 2. rewrite in place (only when the file already has the right size)
        if (size_on_disk(path) == (long)size && write_file_with_mode(path, data, size, "r+b") == true) {
            if (log_it) { ps3_platform::log("save: written in place (r+b)"); }
            return true;
        }
        // 3. a new file, renamed over the old one
        const std::string tmp_path = path + ".tmp";
        if (write_file_with_mode(tmp_path, data, size, "wb") == true) {
            errno = 0;
            if (rename(tmp_path.c_str(), path.c_str()) == 0 && size_on_disk(path) == (long)size) {
                if (log_it) { ps3_platform::log("save: written through .tmp and rename"); }
                return true;
            }
            if (log_it) { ps3_platform::log("save: rename of '%s' failed, errno %d", tmp_path.c_str(), errno); }
            remove(tmp_path.c_str());
        }
        // 4. a separate file that the readers prefer when it is newer
        const std::string new_path = path + ".new";
        if (write_file_with_mode(new_path, data, size, "wb") == true) {
            if (log_it) { ps3_platform::log("save: written to '%s' (the original could not be written)", new_path.c_str()); }
            return true;
        }
        ps3_platform::log("save: all write methods failed for '%s'", path.c_str());
        ps3_platform::log_flush();
#endif
        return false;
    }

    // the whole sequence above is tried up to 3 times (the file system may fail once and work on the next call)
    static bool write_file_with_fallbacks(const std::string &path, const void *data, size_t size)
    {
        for (int attempt = 1; attempt <= fio_diag::RETRY_ATTEMPTS; attempt++) {
            if (write_file_with_fallbacks_once(path, data, size) == true) {
                if (attempt > 1) {
                    fio_diag::say("NOTE: write_file: '%s' written on attempt %d", path.c_str(), attempt);
                }
                return true;
            }
            if (attempt < fio_diag::RETRY_ATTEMPTS) {
                fio_diag::pause_ms(fio_diag::retry_delay_ms(attempt));
            }
        }
        fio_diag::say("ERROR: write_file: '%s' could not be written after %d attempts", path.c_str(), fio_diag::RETRY_ATTEMPTS);
        return false;
    }

    // the file to read: on the PS3 "<name>.new" when it exists and is newer than "<name>" (see above)
    static std::string newest_variant(const std::string &path)
    {
#ifdef PS3
        const std::string new_path = path + ".new";
        struct stat st_new;
        if (stat(new_path.c_str(), &st_new) == 0) {
            struct stat st_main;
            if (stat(path.c_str(), &st_main) != 0 || st_new.st_mtime >= st_main.st_mtime) {
                return new_path;
            }
        }
#endif
        return path;
    }

    void file_io::save_config(st_game_config &config) const
    {
        std::string filename = std::string(SAVEPATH) + CONFIG_FILENAME;
        filename = StringUtils::clean_filename(filename);
        if (write_file_with_fallbacks(filename, &config, sizeof(struct format_v4::st_game_config)) == false) {
            std::cout << "ERROR: Could not write config file '" << filename << "'." << std::endl;
            fio_diag::say("ERROR: save_config: could not write '%s'", filename.c_str());
        } else {
            fio_diag::say("NOTE: save_config: wrote '%s' (performance mode %d, volume sfx %d music %d)", filename.c_str(),
                          (int)config.graphics_performance_mode, (int)config.volume_sfx, (int)config.volume_music);
        }
    }


    std::string file_io::get_save_filename(short save_n)
    {
        char numbered_file[50];

        snprintf(numbered_file, sizeof(numbered_file), "_0%d", save_n);
        std::string filename = std::string(SAVEPATH) + std::string("/") + GAMENAME + std::string(numbered_file) + std::string(".sav");
        filename = StringUtils::clean_filename(filename);

        return filename;
    }

    bool file_io::read_save(format_v4::st_save& data_out, short save_n)
    {
        FILE *fp;

        std::string filename = newest_variant(StringUtils::clean_filename(get_save_filename(save_n)));

        fp = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename), "rb");
        if (!fp) {
            std::cout << "ERROR: Could not read save" << std::endl;
            return false;
        }
        int read_result = fio_diag::fread_logged(__func__, filename, &data_out, sizeof(struct format_v4::st_save), 1, fp);
        if (read_result < 1) {
            printf("ERROR: file_io::read_game - Error reading struct data from game file '%s'.\n", filename.c_str());
            fflush(stdout);
            fclose(fp);
            return false;
        }


        // ------- DEBUG ------- //
/*
        data_out.stages[INTRO_STAGE] = 1;
        for (int i=STAGE1; i<=STAGE8; i++) {
            data_out.stages[i] = 0;
        }
        for (int i=CASTLE1_STAGE1; i<CASTLE1_STAGE5; i++) {
            data_out.stages[i] = 1;
        }
*/


        //data_out.stages[STAGE1] = 1; // APE: coil
        //data_out.stages[STAGE6] = 1; // TECHNO: jet

        //data_out.stages[INTRO_STAGE] = 1;
        //data_out.stages[STAGE1] = 1;
        //data_out.stages[STAGE2] = 1;
        //data_out.stages[STAGE3] = 1;
        //data_out.stages[STAGE4] = 0;
        //data_out.stages[CASTLE1_STAGE1] = 1;
        //data_out.stages[CASTLE1_STAGE2] = 1;
        //data_out.stages[CASTLE1_STAGE3] = 1;
        //data_out.stages[CASTLE1_STAGE4] = 1;
        //data_out.stages[STAGE3] = 0;
        //data_out.armor_pieces[ARMOR_ARMS] = true;
        //data_out.armor_pieces[ARMOR_BODY] = true;
        //data_out.armor_pieces[ARMOR_LEGS] = true;

        //data_out.items.energy_tanks = 1;
        //data_out.items.weapon_tanks = 2;
        //data_out.items.special_tanks = 9;

        // ------- DEBUG ------- //


        if (data_out.items.lifes > 9) {
            data_out.items.lifes = 3;
        }
        if (data_out.items.weapon_tanks > 9) {
            data_out.items.weapon_tanks = 9;
        }
        if (data_out.items.energy_tanks > 9) {
            data_out.items.energy_tanks = 9;
        }
        if (data_out.items.special_tanks > 9) { // the pickup allows up to 9 (it was capped to 1 here, so loading lost them)
            data_out.items.special_tanks = 9;
        }

        fclose(fp);

        return true;
    }



    bool file_io::write_save(format_v4::st_save& data_in, short save_n)
    {
        std::string filename = StringUtils::clean_filename(get_save_filename(save_n));
        if (write_file_with_fallbacks(filename, &data_in, sizeof(struct format_v4::st_save)) == false) {
            std::cout << "ERROR: Could not write save-file '" << filename << "'." << std::endl;
            return false;
        }
        return true;
    }

    bool file_io::save_exists(short save_n)
    {
        FILE *fp;
        std::string filename = newest_variant(StringUtils::clean_filename(get_save_filename(save_n)));

        fp = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename), "rb", true); // a slot without a save is normal
        if (fp) {
            fclose(fp);
            return true;
        }
        return false;
    }

    bool file_io::have_one_save_file()
    {
        for (int i=0; i<5; i++) {
            if (save_exists(i) == true) {
                return true;
            }
        }
        // check if we can convert an old-format save to new one
        return check_convert_old_format_save();
    }

    bool file_io::check_convert_old_format_save()
    {
        std::string filename = std::string(SAVEPATH) + std::string("/") + GAMENAME + std::string(".sav");
        filename = StringUtils::clean_filename(filename);
        FILE* old_format_fp;
        old_format_fp = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename), "rb", true);
        if (old_format_fp) {
             // convert v301 save to CURRENT_FORMAT save
             CURRENT_FILE_FORMAT::st_save old_format_save;
             int read_result = fio_diag::fread_logged(__func__, filename, &old_format_save, sizeof(struct CURRENT_FILE_FORMAT::st_save), 1, old_format_fp);
             if (read_result < 1) { // could not read v1 save
                 fclose(old_format_fp);
                 return false;
             }
             if (old_format_save.items.lifes > 9) {
                 old_format_save.items.lifes = 3;
             }
             fclose(old_format_fp);
             write_save(old_format_save, 0);

             return true;
         }

        return false;
    }


    int file_io::read_stage_boss_id(Uint8 stage_n, file_stage &stages_data_out)
    {
        /// @NOTE: desabilitei essa função pois quando o formato de arquivo muda, causa um crash
        /// Isso provavelmente causará estouro de memória no PSP
        /// Então estou sobrescrevendo o próprio stage_data, passado como referência
        FILE *fp;

        std::string filename = std::string(FILEPATH) + "/stages" + sufix + ".dat";
        filename = StringUtils::clean_filename(filename);

        fp = fio_diag::fopen_logged(__func__, StringUtils::clean_filename(filename), "rb");
        if (!fp) {
            printf("ERROR.read_stage: Could not read stage '%s'\n", filename.c_str());
            fflush(stdout);
            return -1;
        }
        fseek(fp, sizeof(format_v4::file_stage) * stage_n, SEEK_SET);
        int read_result = fio_diag::fread_logged(__func__, filename, &stages_data_out, sizeof(struct format_v4::file_stage), 1, fp);
        if (read_result < 1) {
            printf("ERROR: reading struct data from stage file.\n");
            fflush(stdout);
            fclose(fp);
            return -1;
        }
        fclose(fp);
        return stages_data_out.boss.id_npc;
    }




    // create and save empty files for new-game
    void file_io::generate_files()
    {
        CURRENT_FILE_FORMAT::file_game data_in;
        write_game(data_in);
        CURRENT_FILE_FORMAT::file_stages stages_data_in;
        write_all_stages(stages_data_in);

        CURRENT_FILE_FORMAT::file_map_v2 maps_data_in[FS_MAX_STAGES][FS_STAGE_MAX_MAPS];
        write_all_maps_v2(maps_data_in);
    }

    int file_io::get_heart_pieces_number(CURRENT_FILE_FORMAT::st_save game_save)
    {
        int res = PLAYER_INITIAL_HP;
        for (int i=0; i<WEAPON_COUNT; i++) {
            if (game_save.items.heart_pieces[i] == true) {
                res++;
            }
        }
        return res;
    }

    void file_io::read_castle_data(file_castle &data_out)
    {
        std::ifstream fp;
        std::string filename = std::string(FILEPATH) + "/castle_data" + sufix + ".dat";
        filename = StringUtils::clean_filename(filename);
        if (fio_diag::open_in(fp, __func__, filename) == false) {
            return;
        }
        fp.read(reinterpret_cast<char *>(&data_out), sizeof(struct format_v4::file_castle));
        fio_diag::stream_read_ok(__func__, filename, fp, sizeof(struct format_v4::file_castle));
#if defined(WII) || defined(PS3)
        for (int i=0; i<CASTLE_STAGES_MAX; i++) {
            sint16_to_little_endian(data_out.points[i].x);
            sint16_to_little_endian(data_out.points[i].y);
        }
        // the boss-defeated dialog holds string ids (int): they were never converted
        for (int i=0; i<3; i++) {
            int_to_little_endian(data_out.boss_defeated_dialog.text1_string_ids[i]);
            int_to_little_endian(data_out.boss_defeated_dialog.text2_string_ids[i]);
        }
        for (int i=0; i<4; i++) {
            for (int j=0; j<3; j++) {
                int_to_little_endian(data_out.boss_defeated_dialog.answer1_string_ids[i][j]);
                int_to_little_endian(data_out.boss_defeated_dialog.answer2_string_ids[i][j]);
            }
        }
#endif
        fp.close();
    }

    void file_io::write_castle_data(file_castle &data_in)
    {
        std::ofstream fp;
        std::string filename = std::string(FILEPATH) + "/castle_data" + sufix + ".dat";
        fio_diag::open_out(fp, __func__, filename);
        fp.write(reinterpret_cast<char *>(&data_in), sizeof(struct format_v4::file_castle));
        fio_diag::stream_write_ok(__func__, filename, fp);
        fp.close();
    }

    std::string file_io::get_sufix()
    {
        return sufix;
    }




#if defined(WII) || defined(PS3)
    void file_io::wii_convert_game_data(file_game &data_out)
    {
        int_to_little_endian(*reinterpret_cast<int *>(&data_out.version));
        for (int i=0; i<MAX_WEAPON_N; i++) {
            sint16_to_little_endian(data_out.weapon_menu_colors[i].r);
            sint16_to_little_endian(data_out.weapon_menu_colors[i].g);
            sint16_to_little_endian(data_out.weapon_menu_colors[i].b);
        }
        for (int i=0; i<FS_PLAYER_ARMOR_PIECES_MAX; i++) {
            for (int j=0; j<FS_MAX_PLAYERS; j++) {
                int_to_little_endian(data_out.armor_pieces[i].special_ability[j]);
                for (int k=0; k<FS_DIALOG_LINES; k++) {
                    int_to_little_endian(data_out.armor_pieces[i].got_message[j][k]);
                }
            }
        }
    }


    void file_io::wii_convert_map_data(file_map_v2 (&data_out)[FS_STAGE_MAX_MAPS])
    {
        for (int i=0; i<FS_STAGE_MAX_MAPS; i++) {
            for (int j=0; j<MAP_BACKGROUND_COUNT; j++) {
                sint16_to_little_endian(data_out[i].backgrounds[j].adjust_y);
            }
            sint16_to_little_endian(data_out[i].background_color.r);
            sint16_to_little_endian(data_out[i].background_color.g);
            sint16_to_little_endian(data_out[i].background_color.b);
        }
    }

    void file_io::wii_convert_map_npc_data(file_map_npc_v2 &data_out)
    {
        sint16_to_little_endian(data_out.start_point.x);
        sint16_to_little_endian(data_out.start_point.y);
    }

    void file_io::wii_convert_map_object_data(file_map_object_v2 &data_out)
    {
        sint16_to_little_endian(data_out.start_point.x);
        sint16_to_little_endian(data_out.start_point.y);
        sint16_to_little_endian(data_out.link_dest.x);
        sint16_to_little_endian(data_out.link_dest.y);
    }
#endif
}

