#ifndef SAVE_IMPORT_H
#define SAVE_IMPORT_H

#include <string>

// Saves of the Android SDL 1.2 build, for the SDL2 build.
//
// With SDL 1.2 (Pelya's port) the game ran in the external app folder (/storage/emulated/0/Android/data/<package>/files); Pelya's SDL2 port
// runs in the private one (/data/data/<package>/files). The first time the SDL2 build starts, the saves are copied from the old folder.
// The configuration is not copied: the game resets it on purpose when the SDL major version of the file differs (file_io::load_config).
namespace save_import {

// Copies every "*.sav" file of src_dir (except config_v*.sav) that dst_dir does not have yet; existing files are never overwritten and
// a file is written under a temporary name and renamed, so an interrupted copy leaves no broken save. Returns the number of files
// copied, or -1 when src_dir cannot be read.
int copy_missing_saves(const std::string &src_dir, const std::string &dst_dir);

// Android SDL2 build: copies the saves of the SDL 1.2 build (SDL_AndroidGetExternalStoragePath()) into dst_dir, once: a marker file
// (".saves_imported") is written in dst_dir, so saves the player deleted do not come back. Does nothing in other builds.
void import_sdl12_saves(const std::string &dst_dir);

}

#endif // SAVE_IMPORT_H
