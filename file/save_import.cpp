#include "save_import.h"

#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <vector>

#if defined(ANDROID) && defined(SDL2)
#include <SDL2/SDL.h>
#include <android/log.h>
#endif

namespace save_import {

static bool is_save_name(const std::string &name)
{
    if (name.size() < 5 || name.compare(name.size() - 4, 4, ".sav") != 0) {
        return false;
    }
    return name.compare(0, 8, "config_v") != 0;
}

static bool exists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

static bool copy_file(const std::string &from, const std::string &to)
{
    FILE *in = fopen(from.c_str(), "rb");
    if (in == NULL) {
        return false;
    }
    const std::string tmp = to + ".tmp";
    FILE *out = fopen(tmp.c_str(), "wb");
    bool ok = (out != NULL);
    char buffer[4096];
    size_t n;
    while (ok && (n = fread(buffer, 1, sizeof(buffer), in)) > 0) {
        ok = (fwrite(buffer, 1, n, out) == n);
    }
    ok = ok && !ferror(in);
    fclose(in);
    if (out != NULL) {
        ok = (fclose(out) == 0) && ok;
    }
    if (ok) {
        ok = (rename(tmp.c_str(), to.c_str()) == 0);
    }
    if (!ok) {
        remove(tmp.c_str());
    }
    return ok;
}

int copy_missing_saves(const std::string &src_dir, const std::string &dst_dir)
{
    DIR *dir = opendir(src_dir.c_str());
    if (dir == NULL) {
        return -1;
    }
    std::vector<std::string> names;
    for (dirent *entry = readdir(dir); entry != NULL; entry = readdir(dir)) {
        names.push_back(std::string(entry->d_name));
    }
    closedir(dir);

    int copied = 0;
    for (size_t i = 0; i < names.size(); i++) {
        if (!is_save_name(names[i])) {
            continue;
        }
        const std::string from = src_dir + "/" + names[i];
        const std::string to = dst_dir + "/" + names[i];
        struct stat st;
        if (stat(from.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || exists(to)) {
            continue;
        }
        if (copy_file(from, to)) {
            copied++;
        }
    }
    return copied;
}

void import_sdl12_saves(const std::string &dst_dir)
{
#if defined(ANDROID) && defined(SDL2)
    std::string dst = dst_dir;
    while (dst.size() > 1 && dst[dst.size() - 1] == '/') {
        dst.erase(dst.size() - 1);
    }
    const std::string marker = dst + "/.saves_imported";
    if (exists(marker)) {
        return;
    }
    const char *external = SDL_AndroidGetExternalStoragePath();
    int copied = -1;
    if (external != NULL && std::string(external) != dst) {
        std::string src(external);
        while (src.size() > 1 && src[src.size() - 1] == '/') {
            src.erase(src.size() - 1);
        }
        copied = copy_missing_saves(src, dst);
        __android_log_print(ANDROID_LOG_INFO, "###ROCKBOT###", "save import: %d save file(s) copied from '%s' to '%s'", copied, src.c_str(), dst.c_str());
    }
    // once only (also when there was nothing to copy), so a save the player deletes later does not come back
    FILE *fp = fopen(marker.c_str(), "wb");
    if (fp != NULL) {
        fprintf(fp, "%d\n", copied);
        fclose(fp);
    }
#else
    (void)dst_dir;
#endif
}

}
