// Test of file/save_import.cpp: copies only the saves that are missing, never overwrites, skips the configuration, leaves no temporary files.
#include "../../file/save_import.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void write_file(const std::string &path, const std::string &content)
{
    FILE *f = fopen(path.c_str(), "wb");
    fwrite(content.data(), 1, content.size(), f);
    fclose(f);
}
static std::string read_file(const std::string &path)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (f == NULL) return "<missing>";
    std::string s;
    char b[256];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}
static bool exists(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0; }

int main()
{
    char tmpl[] = "/tmp/rockbot_save_import_XXXXXX";
    const std::string root = mkdtemp(tmpl);
    const std::string src = root + "/old", dst = root + "/new";
    mkdir(src.c_str(), 0777);
    mkdir(dst.c_str(), 0777);

    write_file(src + "/Rockbot2_00.sav", "slot0");
    write_file(src + "/Rockbot2_03.sav", "slot3 old");
    write_file(src + "/Rockbot2.sav", "main");
    write_file(src + "/config_v205.sav", "config");   // not copied
    write_file(src + "/errors.log", "log");           // not a save
    write_file(src + "/notes.sav.bak", "x");          // not a .sav
    mkdir((src + "/folder.sav").c_str(), 0777);        // a directory named like a save
    write_file(dst + "/Rockbot2_03.sav", "slot3 NEW"); // already there: kept

    CHECK(save_import::copy_missing_saves(src, dst) == 2);
    CHECK(read_file(dst + "/Rockbot2_00.sav") == "slot0");
    CHECK(read_file(dst + "/Rockbot2.sav") == "main");
    CHECK(read_file(dst + "/Rockbot2_03.sav") == "slot3 NEW");
    CHECK(!exists(dst + "/config_v205.sav") && !exists(dst + "/errors.log") && !exists(dst + "/notes.sav.bak") && !exists(dst + "/folder.sav"));
    CHECK(!exists(dst + "/Rockbot2_00.sav.tmp"));
    CHECK(read_file(src + "/Rockbot2_00.sav") == "slot0"); // the old files stay

    // second run: nothing more to copy
    CHECK(save_import::copy_missing_saves(src, dst) == 0);
    // a source that does not exist
    CHECK(save_import::copy_missing_saves(root + "/nothing", dst) == -1);
    // an unwritable destination: no crash, nothing copied
    CHECK(save_import::copy_missing_saves(src, root + "/no_such_dir") == 0);

    // the Android entry point does nothing outside Android
    save_import::import_sdl12_saves(dst);
    CHECK(!exists(dst + "/.saves_imported"));

    std::string cmd = "rm -rf '" + root + "'";
    if (system(cmd.c_str()) != 0) {}
    if (failures == 0) { printf("save import: all checks passed\n"); return 0; }
    printf("save import: %d checks FAILED\n", failures);
    return 1;
}
