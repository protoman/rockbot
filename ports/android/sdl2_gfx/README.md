SDL2_rotozoom.c / SDL2_rotozoom.h are copied unchanged from SDL2_gfx (https://github.com/ferzkopp/SDL2_gfx, zlib license,
(C) Andreas Schiffler). Pelya's commandergenius only has the SDL 1.2 version of SDL_gfx, so the Android SDL2 build (`android_build.sh --sdl2`)
compiles these two files into the game (`./ports/android/sdl2_gfx` is added to AppSubdirsBuild). The desktop SDL2 builds link the system SDL2_gfx.
