// Renders the first seconds of a tracker module the way the PSP does (22050 Hz stereo, nearest, no DSP) and prints a hash of the samples.
#include <xmp.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
int main(int argc, char **argv)
{
    if (argc < 3) { return 2; }
    const int seconds = atoi(argv[2]);
    xmp_context c = xmp_create_context();
    if (xmp_load_module(c, argv[1]) < 0) { printf("load failed\n"); return 1; }
    xmp_start_player(c, 22050, 0);
    xmp_set_player(c, XMP_PLAYER_INTERP, XMP_INTERP_NEAREST);
    xmp_set_player(c, XMP_PLAYER_DSP, 0);
    std::vector<unsigned char> b(2048);
    unsigned long long h = 1469598103934665603ULL;
    for (int i = 0; i < (22050 * seconds) / 512; i++) {
        if (xmp_play_buffer(c, b.data(), (int)b.size(), 0) < 0) { break; }
        for (unsigned char x : b) { h = (h ^ x) * 1099511628211ULL; }
    }
    printf("%016llx\n", h);
    return 0;
}
