# Releasing RockBot

Everything is driven from `build/packages/`:

```bash
build/packages/release_all.sh                      # asks: version bump (mini/minor/major) and game(s)
build/packages/release_all.sh --bump minor --game both
build/packages/release_all.sh --bump none --game 1 --only psp,ps3
build/packages/release_all.sh --list               # target names; --skip a,b / --dry-run also exist
```

The version lives in `build/packages/version_name.txt` (`M.NN.PPP`; `release.sh` bumps it and syncs
`file/version.h`). `release_all.sh` bumps it first, then runs every platform script for each chosen
game. A failing target does not stop the others: a summary is printed and a log per build is kept in
`build/packages/release_logs/<version>/`.

## Platform scripts

All take the game number (`1` or `2`) as the first argument (they ask when it is omitted) and write
`build/packages/Rockbot<N>_<Platform>_<version>.<ext>`:

| Target | Script | Output | Toolchain |
|---|---|---|---|
| PS2 | `PS2.sh` | `.zip` | ps2dev (`/mnt/ExtraData/Devel/SDK/PS2.new`) |
| PSP | `PSP.sh` | `.zip` | pspdev (`.../SDK/PSP`) |
| PS Vita | `Vita.sh` | `.vpk` | VitaSDK (`.../SDK/Vita/vitasdk`) |
| Switch | `Switch.sh` | `.zip` (folder for `/switch/rockbot/`) | devkitA64 (`.../SDK/Switch/devkitpro`) |
| PS3 | `PS3.sh` | `.pkg` | ps3dev (`.../SDK/PS3`) |
| Dingux | `Dingux.sh` | `.zip` | OpenDingux gcw0 (`.../SDK/opendingux-gcw0-*`) |
| PocketGo | `PocketGo.sh` | `.zip` | Buildroot (`.../SDK/PocketGo`) |
| OpenPandora | `Pandora.sh` | `.pnd` | GCC 16 built by `ports/pandora/build-toolchain.sh` + OpenPandora SDK sysroot (`.../SDK/Pandora`, `.../SDK/OpenPandora`) |
| Wii | `Wii.sh` | `.zip` (Homebrew Channel) | current devkitPro (`.../SDK/Wii/devkitpro-current`) |
| GameCube | `GameCube.sh` | `.zip` (SD card root) | same devkitPro as the Wii (`.../SDK/Wii`); Wii port with `-DGAMECUBE` |
| Linux x64 | `linux.sh` / `deb.sh` / `appimage.sh` | `.tar.gz` / `.deb` / `.AppImage` | host g++ + SDL2 dev packages |
| Windows | `win32.sh [1\|2] [sdl2\|sdl3] [x86_64\|i686]` | `_Win64_.zip` / `_Win32_.zip` | llvm-mingw (`.../SDK/Windows`) |
| Android | `android.sh [1\|2\|3] [--no-sign] [--no-aab] [--firetv] [--sdl1\|--sdl2]` | `.apk`, `.aab`, symbols `.zip`; `--firetv`: `_FireTV_.apk` (SDL2; `--sdl1`: `_FireTV_SDL1_.apk`); `--sdl2` on the phone package: `_Android_SDL2_` | commandergenius + NDK r29 + Gradle (`.../SDK/Android`) |
| Fire TV / Android TV | `firetv.sh [1\|2\|3] [--no-sign] [--sdl1]` | `Rockbot<N>_FireTV_<version>.apk` (SDL2; `--sdl1`: `_FireTV_SDL1_`) | same as Android (it calls `android.sh --firetv`) |
| Raspberry Pi | `Raspberry.sh [1\|2] [armhf\|arm64]` | `.tar.gz` | Docker (`ports/raspberry`) |
| Source code | `source.sh` (not per game; `release_all.sh` runs it once, target `source`) | `Rockbot_Source_<version>.tar.gz` (`rockbot-<version>/`: every file tracked by git, as in the working tree) | `git`, `tar` |

Notes:
- **AppImage:** `appimagetool` is downloaded into `/mnt/ExtraData/Devel/SDK/Linux` the first time.
- **Android:** native build with your SDK (`ANDROID_BASE` overrides the folder). The APK is signed with
  `~/.android/my-release-key.keystore` (`ANDROID_KEYSTORE` overrides) when `ANDROID_KEYSTORE_PASS` is
  set (a terminal run prompts for the password instead); otherwise, or with `--no-sign`, it is left
  unsigned. `ANDROID_BUILD=docker` uses the Docker build instead.
  The keystore password comes from `ANDROID_KEYSTORE_PASS`, else KWallet (entry `apk-keystore`, folder `Rockbot`).
  Besides the APK the build writes the Google Play bundle `Rockbot<N>_Android_<version>.aab` (signed with jarsigner;
  upload this one to Play, keep the APK for GitHub) and `Rockbot<N>_Android_native-debug-symbols_<version>.zip`
  (Play Console > release > Native debug symbols; Gradle does not embed them in the bundle here).
  `build/packages/android.sh sign <file>` signs an existing `.apk` or `.aab` (a file named `..._UNSIGNED`, made by `--no-sign`, gets its normal name); `android.sh check <apk>` checks that an APK can be installed (signed, aligned, right version) and `android.sh check-data` that it carries the game data; the build runs both.
  Package names: Rockbot 1 is `net.upperland.rockdroid` on Google Play and `net.upperland.rockbot` in the `--firetv` package (Amazon); Rockbot 2 is `net.upperland.rockdroid2` in both.
  `firetv.sh [1|2|3] [--no-sign] [--sdl1]` (`android.sh --firetv`) builds the Amazon Appstore package `Rockbot<N>_FireTV_<version>.apk` (adds the TV launcher entry, no bundle, no symbols;
  Amazon re-signs it). The Google Play package has no TV launcher entry on purpose: it is not a Google TV / Android TV app.
  `release_all.sh` has it as its own target, `android-firetv` (runs `firetv.sh <N>`, which calls `android.sh <N> --firetv`, natively, also with `--docker`: the Android image builds the Google Play package only).
- **Wii:** builds `boot.dol` (the SDL 1.2 Wii ports) natively. If `WII_SDK` is missing it is installed once
  by copying devkitPro out of the `devkitpro/devkitppc` Docker image (the only use of Docker). Not tested
  on hardware or an emulator yet.
- **Raspberry Pi:** needs Raspberry Pi OS bookworm or newer and the `libsdl2*` packages.
- The Qt editor is not part of any release package.

## Adding a port

1. `ports/<name>/build.sh [1|2]` builds and stages the package; `build/packages/<Name>.sh` calls it and writes `Rockbot<N>_<Name>_<version>.<ext>` (copy `Vita.sh`).
   Every `build/packages/<Name>.sh` takes `1`, `2` or `3` (also `all`): `3` runs the script for Rockbot 1 and then Rockbot 2 (other arguments are passed on, it stops at the first failure); without an argument it asks, with option `3) All`. This is done by `choose_game` in `common.sh`, so a new script gets it by calling `choose_game`.
2. Add `"<name>|./<Name>.sh"` to `TARGETS` in `build/packages/release_all.sh`.
3. For `--docker`: add a stage `<name>` to `ports/docker/Dockerfile`, add it to `build/docker/build_images.sh` and `build/docker/run.sh`. The target then runs in the image `rockbot-<name>` automatically.
4. Add a row to the table above and in `docs/Docker.md` and `docs/DockerImages.md`.

## Binary names

Every build writes `rockbot_<platform><ext>` (set once in `CMakeLists.txt`, `ROCKBOT_PLATFORM_NAME`):
`rockbot_linux`, `rockbot_windows.exe`, `rockbot_osx`, `rockbot_raspberry_<arch>`, `rockbot_playstation2.elf`,
`rockbot_playstation3`, `rockbot_psp`, `rockbot_vita`, `rockbot_switch.nro`, `rockbot_wii.dol`,
`rockbot_gamecube.dol`, `rockbot_dingux.dge`, `rockbot_pocketgo`, `rockbot_pandora`. The package scripts keep
that name inside the package, except where the loader demands a fixed one: `boot.dol` (Wii Homebrew
Channel), `EBOOT.PBP` (PSP), `EBOOT.BIN` (PS3) and `eboot.bin` (Vita). A new port gets its name from the same
block in `CMakeLists.txt`.
