#!/usr/bin/env bash
# Everything for the Android packages in one script (Pelya's commandergenius + NDK + Gradle on this machine, no Docker by default).
#
#   ./android.sh [1|2|3] [--no-sign] [--no-aab] [--firetv] [--sdl1|--sdl2]     build the package(s)   (3 = both games; asks which game if omitted)
#   ./android.sh sign <file.apk|file.aab> ...                                  sign (or re-sign) release packages with the release keystore
#   ./android.sh check <file.apk> [--version M.NN.PPP] [--allow-unsigned]      check that an APK can be installed
#   ./android.sh check-data <package.apk|.aab> <version> <game 1|2>            check that the package carries the game data zip
#   ./android.sh fix-ndk [NDK folder]                                          repair the symbolic links of an NDK unpacked without them
#
# BUILD. Output in build/packages: Rockbot<N>_Android_<version>.apk and the Google Play bundle Rockbot<N>_Android_<version>.aab (signed with the same keystore
# by jarsigner; --no-aab skips the bundle), plus the native debug symbols zip.
# Signing: the release APK is signed with ~/.android/my-release-key.keystore when ANDROID_KEYSTORE_PASS is set or the password is in KWallet (entry
# apk-keystore, folder Rockbot; see common.sh), or when run from a terminal, which prompts for the password. Android and Google Play refuse an unsigned
# package: without a password and without a terminal, or without the keystore, the build fails. With --no-sign the aligned APK is left unsigned and named
# ..._UNSIGNED.apk (the bundle ..._UNSIGNED.aab); "sign" signs it and gives it the normal name.
# --firetv builds the Fire TV (Amazon Appstore) package Rockbot<N>_FireTV_<version>.apk: the same game with the LEANBACK_LAUNCHER entry
# (ports/android/overlay-firetv/); no bundle, no symbols zip. The default (Google Play) build has no TV launcher entry, so it is not a Google TV / Android TV app.
# SDL2 (Pelya's SDL2 port) is the default for --firetv; --sdl1 builds the Fire TV package with SDL 1.2 (Rockbot<N>_FireTV_SDL1_<version>.apk).
# The Android (phone) package is SDL 1.2 unless --sdl2 is given (Rockbot<N>_Android_SDL2_<version>.apk).
# ANDROID_BUILD=docker builds the Google Play package (SDL 1.2) in the Docker image instead (../../build-android.sh).
# Every package is checked at the end: data zip inside, valid, zip-aligned, signed (see "check" and "check-data").

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"
# at the top level (not in a function): choose_game remembers the arguments of the script to run it again for each game ("3")
source "$SCRIPT_DIR/common.sh"

usage() { sed -n '2,/^$/p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

# Is another Android build running: a build.sh rockbot started by hand, or another android.sh build (not this one, nor the ones that started it:
# "3" runs this script again for each game). The sign / check / fix-ndk commands do not count.
another_build_running() {
    pgrep -f "[b]uild.sh rockbot" > /dev/null && return 0
    local ancestors=" " p=$$ pid args
    while [ "${p:-0}" -gt 1 ]; do ancestors="$ancestors$p "; p="$(ps -o ppid= -p "$p" 2> /dev/null | tr -d ' ')"; done
    while read -r pid args; do
        case "$ancestors" in *" $pid "*) continue ;; esac
        case "$args" in *android.sh\ sign*|*android.sh\ check*|*android.sh\ fix-ndk*) continue ;; esac
        return 0
    done < <(pgrep -af "[a]ndroid\.sh")
    return 1
}

# the checks run in a subshell when the build uses them: their "exit" must only end the check, not the build
check_data_step() { ( cmd_check_data "$@" ); }
check_apk_step() { ( cmd_check_apk "$@" ); }
fix_ndk_step() { ( cmd_fix_ndk "$@" ); }

# ------------------------------------------------------------------------------------------------------------------------------
# check-data: the package carries the game data zip
# ------------------------------------------------------------------------------------------------------------------------------
# Fails (exit 1) when an Android package (.apk or .aab) does not carry the game data.
# The app opens its data zip from the package; without it, it tries to download data_<version>.zip and shows
# "Failed connecting to data_<version>.zip" (the first start just closes).
# Checks: the zip is in the package (assets/ in an APK, base/assets/ in a bundle), it is at least 1 MB, it is a valid zip and it holds
# games/Rockbot<N>/ (so a zip of the other game, or an empty one, is refused too).
cmd_check_data() {
    PKG="${1:?package (.apk or .aab)}"; VERSION="${2:?version name}"; GAME="${3:?game number (1 or 2)}"
    [ -s "$PKG" ] || { echo "ERROR: $PKG does not exist or is empty" >&2; exit 1; }
    case "$PKG" in
        *.aab) ENTRY="base/assets/data_${VERSION}.zip" ;;
        *)     ENTRY="assets/data_${VERSION}.zip" ;;
    esac
    LIST="$(unzip -l "$PKG")"   # into a variable: "unzip | grep -q" under pipefail fails when grep stops reading early
    if ! grep -q " ${ENTRY}\$" <<< "$LIST"; then
        echo "ERROR: $(basename "$PKG") does not contain ${ENTRY}: the app would fail with 'Failed connecting to data_${VERSION}.zip'" >&2
        exit 1
    fi
    TMP="$(mktemp)"; trap 'rm -f "$TMP"' EXIT
    unzip -p "$PKG" "$ENTRY" > "$TMP"
    SIZE="$(stat -c %s "$TMP")"
    if [ "$SIZE" -lt 1000000 ]; then
        echo "ERROR: ${ENTRY} in $(basename "$PKG") is only ${SIZE} bytes: the game data is missing from it" >&2
        exit 1
    fi
    if ! unzip -tq "$TMP" > /dev/null 2>&1; then
        echo "ERROR: ${ENTRY} in $(basename "$PKG") is not a valid zip file" >&2
        exit 1
    fi
    INNER="$(unzip -l "$TMP")"
    if ! grep -q " games/Rockbot${GAME}/" <<< "$INNER"; then
        echo "ERROR: ${ENTRY} in $(basename "$PKG") has no games/Rockbot${GAME}/ folder" >&2
        exit 1
    fi
    echo "Game data check ok: $(basename "$PKG") has ${ENTRY} (${SIZE} bytes, games/Rockbot${GAME}/)"
}

# ------------------------------------------------------------------------------------------------------------------------------
# check: the APK can be installed
# ------------------------------------------------------------------------------------------------------------------------------
# Fails (exit 1, "NOT INSTALLABLE") when an APK is not a valid zip, has no AndroidManifest.xml / classes.dex / libapplication.so, is not signed or the
# signature does not verify (Android refuses an unsigned APK: "the package looks invalid"), is signed only with the v1 scheme (Android 11+ needs v2 or v3),
# is not zip-aligned or has another version name than the expected one. --allow-unsigned is for a build made with --no-sign.
cmd_check_apk() {
    APK="${1:-}"
    [ -n "$APK" ] || { usage; exit 1; }
    shift
    VERSION=""; ALLOW_UNSIGNED=false
    while [ $# -gt 0 ]; do
        case "$1" in
            --version) VERSION="${2:-}"; shift 2 ;;
            --allow-unsigned) ALLOW_UNSIGNED=true; shift ;;
            *) echo "Usage: ./android.sh check <file.apk> [--version M.NN.PPP] [--allow-unsigned]" >&2; exit 1 ;;
        esac
    done
    NAME="$(basename "$APK")"
    fail() { echo "ERROR: $NAME is NOT INSTALLABLE: $1" >&2; exit 1; }

    [ -s "$APK" ] || fail "the file is missing or empty"

    # apksigner / zipalign / aapt2: from PATH, otherwise from the newest build-tools of the Android SDK (as the sign command does)
    if ! command -v apksigner > /dev/null || ! command -v zipalign > /dev/null || ! command -v aapt2 > /dev/null; then
        for sdk in "${ANDROID_HOME:-}" "${ANDROID_BASE:+$ANDROID_BASE/SDK}" /mnt/SamsungEXT4/development/SDK/Android/SDK /mnt/ExtraData/Devel/SDK/Android/SDK; do
            [ -n "$sdk" ] || continue
            bt="$(ls -d "$sdk"/build-tools/*/ 2>/dev/null | sort -V | while read -r d; do [ -x "${d}apksigner" ] && [ -x "${d}zipalign" ] && [ -x "${d}aapt2" ] && echo "${d%/}"; done | tail -1)"
            if [ -n "$bt" ]; then PATH="$bt:$PATH"; break; fi
        done
    fi
    for tool in apksigner zipalign aapt2 unzip; do
        command -v "$tool" > /dev/null || { echo "ERROR: the check needs $tool (set ANDROID_HOME to the Android SDK folder)" >&2; exit 1; }
    done

    # 1. a valid zip with what an Android game package needs
    unzip -tq "$APK" > /dev/null 2>&1 || fail "not a valid zip file (broken or cut short)"
    LIST="$(unzip -Z1 "$APK" 2>/dev/null)"
    grep -qx "AndroidManifest.xml" <<< "$LIST" || fail "no AndroidManifest.xml inside"
    grep -q "^classes.*\.dex$" <<< "$LIST" || fail "no classes.dex inside"
    grep -q "^lib/[^/]*/libapplication\.so$" <<< "$LIST" || fail "no lib/<abi>/libapplication.so inside (the game library)"

    # 2. the manifest is readable and has the expected version
    BADGING="$(aapt2 dump badging "$APK" 2>&1)" || fail "aapt2 cannot read the manifest: $(head -n 1 <<< "$BADGING")"
    PKG_LINE="$(grep -m1 '^package:' <<< "$BADGING")"
    [ -n "$PKG_LINE" ] || fail "the manifest has no package"
    GOT_VERSION="$(sed -n "s/.*versionName='\([^']*\)'.*/\1/p" <<< "$PKG_LINE")"
    if [ -n "$VERSION" ] && [ "$GOT_VERSION" != "$VERSION" ]; then
        fail "the version name is '$GOT_VERSION', expected '$VERSION'"
    fi

    # 3. zip alignment (Android maps uncompressed files straight from the package)
    ALIGN="$(zipalign -c 4 "$APK" 2>&1)" || fail "not zip-aligned (run zipalign -f 4 first): $(tail -n 1 <<< "$ALIGN")"

    # 4. the signature
    SIGNED=true
    VERIFY="$(apksigner verify --verbose "$APK" 2>&1)" || SIGNED=false
    if ! $SIGNED; then
        # no signature at all (what --no-sign makes), or one that does not verify
        if $ALLOW_UNSIGNED && grep -qE "Missing META-INF|no signature|No JAR signature|Missing signature" <<< "$VERIFY"; then
            echo "NOTE: $NAME is built (version ${GOT_VERSION:-?}) but UNSIGNED, so Android will refuse to install it (\"the package looks invalid\")." >&2
            echo "      Sign it first: ./android.sh sign $APK" >&2
            exit 0
        fi
        if grep -qE "Missing META-INF|no signature|No JAR signature|Missing signature" <<< "$VERIFY"; then
            fail "it is not signed (Android refuses an unsigned package: \"the package looks invalid\"). Sign it with ./android.sh sign $APK"
        fi
        fail "the signature does not verify: $(grep -m1 -E "ERROR|DOES NOT VERIFY" <<< "$VERIFY")"
    fi
    grep -qE "Verified using v[23](\.[0-9])? scheme.*: true" <<< "$VERIFY" || fail "signed only with the old v1 scheme (Android 11+ needs v2 or v3)"

    echo "Android package check ok: $NAME (version ${GOT_VERSION:-?}, signed, zip-aligned)"
}

# ------------------------------------------------------------------------------------------------------------------------------
# fix-ndk: the symbolic links of the NDK
# ------------------------------------------------------------------------------------------------------------------------------
# An NDK unpacked without its symbolic links (for example from a zip onto a file system or tool that drops links) has "llvm-strip" as a 12-byte file
# that holds the text "llvm-objcopy": it cannot run and Gradle warns "Unable to strip the following libraries" (the APK carries the debug symbols,
# ~160 MB of libraries instead of ~23 MB). Each tool of the list below is replaced by a link to the program it stands for, only when it is a plain file
# under 100 bytes whose content is exactly that program's name (and the program exists), so nothing else is touched.
cmd_fix_ndk() {
    NDK="${1:-${ANDROID_BASE:-/mnt/SamsungEXT4/development/SDK/Android}/android-ndk-r29}"
    BIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
    [ -d "$BIN" ] || { echo "NDK tools folder not found: $BIN" >&2; return 1; }
    fixed=0
    # tool:program (the tool needs the symlink, the program is the file that has the code and picks its role from the name it is called by)
    for pair in llvm-strip:llvm-objcopy llvm-readelf:llvm-readobj llvm-ranlib:llvm-ar llvm-addr2line:llvm-symbolizer; do
        tool="${pair%%:*}"; prog="${pair##*:}"; f="$BIN/$tool"
        [ -f "$f" ] && [ ! -L "$f" ] || continue
        [ "$(stat -c %s "$f")" -lt 100 ] || continue
        [ "$(tr -d '[:space:]' < "$f")" = "$prog" ] || continue
        [ -f "$BIN/$prog" ] || continue
        ln -sf "$prog" "$f"
        echo "NDK repaired: $tool was a text file, now a link to $prog"
        fixed=$((fixed + 1))
    done
    [ "$fixed" -eq 0 ] && echo "NDK links ok ($BIN)"
    return 0
}

# ------------------------------------------------------------------------------------------------------------------------------
# sign
# ------------------------------------------------------------------------------------------------------------------------------
# Signs (or re-signs) release APKs and Google Play bundles (.aab, with jarsigner) with the release keystore and verifies the result.
# The keystore is $ANDROID_KEYSTORE (default ~/.android/my-release-key.keystore); the password comes from $ANDROID_KEYSTORE_PASS, KWallet (apk-keystore
# in the folder Rockbot, see common.sh) or is asked on the terminal. Existing signatures are removed first and the APK is zip-aligned, so it can be used on
# an APK that was left unsigned by --no-sign. A file named ..._UNSIGNED gets its normal name once it is signed.
cmd_sign() {
    [ $# -gt 0 ] || { usage; exit 1; }
    KEYSTORE="${ANDROID_KEYSTORE:-$HOME/.android/my-release-key.keystore}"
    [ -f "$KEYSTORE" ] || { echo "Keystore not found: $KEYSTORE" >&2; exit 1; }
    # apksigner/zipalign: from PATH, otherwise from the newest build-tools of the Android SDK (same folders as
    # the build; override with ANDROID_BASE or ANDROID_HOME).
    if ! command -v apksigner > /dev/null || ! command -v zipalign > /dev/null; then
        bt=""
        for sdk in "${ANDROID_HOME:-}" "${ANDROID_BASE:+$ANDROID_BASE/SDK}" /mnt/SamsungEXT4/development/SDK/Android/SDK /mnt/ExtraData/Devel/SDK/Android/SDK; do
            [ -n "$sdk" ] || continue
            cand="$(ls -d "$sdk"/build-tools/*/ 2>/dev/null | sort -V | while read -r d; do [ -x "${d}apksigner" ] && [ -x "${d}zipalign" ] && echo "${d%/}"; done | tail -1)"
            if [ -n "$cand" ]; then bt="$cand"; break; fi
        done
        [ -n "$bt" ] || { echo "apksigner/zipalign not found in PATH or in the Android SDK (set ANDROID_HOME to the SDK folder)" >&2; exit 1; }
        echo "Using $bt"
        export PATH="$bt:$PATH"
    fi
    for tool in apksigner zipalign zip java; do
        command -v "$tool" > /dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
    done
    if ! android_keystore_password; then
        read -r -s -p "Keystore password: " ANDROID_KEYSTORE_PASS; echo
        export ANDROID_KEYSTORE_PASS
    fi
    for apk in "$@"; do
        case "$apk" in
            *.aab)
                sign_aab "$apk" "$KEYSTORE"
                # ..._UNSIGNED.aab (android.sh --no-sign) gets its normal name once it is signed
                if [ "${apk%_UNSIGNED.aab}.aab" != "$apk" ]; then mv -f "$apk" "${apk%_UNSIGNED.aab}.aab"; echo "Renamed to ${apk%_UNSIGNED.aab}.aab"; fi
                continue ;;
        esac
        tmp="$(mktemp -d)"
        cp "$apk" "$tmp/in.apk"
        zip -q -d "$tmp/in.apk" 'META-INF/*' 2>/dev/null || true
        zipalign -f 4 "$tmp/in.apk" "$tmp/aligned.apk"
        apksigner sign --ks "$KEYSTORE" --ks-pass env:ANDROID_KEYSTORE_PASS \
            --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true "$tmp/aligned.apk"
        apksigner verify --print-certs "$tmp/aligned.apk" | grep -E "certificate SHA-256" | head -1
        # a file named ..._UNSIGNED.apk (made by android.sh --no-sign) gets its normal name once it is signed
        out="${apk%_UNSIGNED.apk}.apk"
        mv -f "$tmp/aligned.apk" "$out"
        [ "$out" = "$apk" ] || rm -f "$apk"
        rm -rf "$tmp"
        echo "Signed: $out"
        check_apk_step "$out" || exit 1
    done
}

# ------------------------------------------------------------------------------------------------------------------------------
# build
# ------------------------------------------------------------------------------------------------------------------------------
cmd_build() {
    NO_SIGN=false
    BUILD_AAB=true
    FIRETV=false
    SDL2_OPT=""
    game=""
    for arg in "$@"; do
        case "$arg" in
            1|2|3|[Aa][Ll][Ll]) game="$arg" ;;
            --no-sign) NO_SIGN=true ;;
            --no-aab) BUILD_AAB=false ;;
            --firetv) FIRETV=true; BUILD_AAB=false ;;
            --sdl2) SDL2_OPT=yes ;;
            --sdl1) SDL2_OPT=no ;;
            *) echo "Usage: ./android.sh [1|2|3] [--no-sign] [--no-aab] [--firetv] [--sdl2|--sdl1]" >&2; exit 1 ;;
        esac
    done
    if $FIRETV; then PACKAGE_KIND="FireTV"; else PACKAGE_KIND="Android"; fi
    # SDL2 is the default for Fire TV (remote and game pad need no touch controls); the Android (phone) package stays on SDL 1.2 until the game has its own
    # touch controls. The name of the package only says so when it is not the default: ..._FireTV_SDL1_..., ..._Android_SDL2_...
    if [ -z "$SDL2_OPT" ]; then if $FIRETV; then SDL2_OPT=yes; else SDL2_OPT=no; fi; fi
    if [ "$SDL2_OPT" = yes ]; then SDL2=true; else SDL2=false; fi
    if $FIRETV; then $SDL2 || PACKAGE_KIND="${PACKAGE_KIND}_SDL1"; else $SDL2 && PACKAGE_KIND="${PACKAGE_KIND}_SDL2"; fi

    # One build at a time: every build uses the same commandergenius project (its app/build, obj and libs folders), and a second one deletes or
    # overwrites the files the first is still using (a bundle build failed with "finalBundleFile ... doesn't exist" because of that).
    if another_build_running; then
        echo "ERROR: another Android build is running (build.sh rockbot / android.sh). Wait for it to finish, then run this again." >&2
        exit 1
    fi
    choose_game "$game" || exit 1

    # the Docker build (ANDROID_BUILD=docker) makes the Google Play package with SDL 1.2 only
    if [ "${ANDROID_BUILD:-native}" = "docker" ]; then
        if $FIRETV || $SDL2; then
            echo "--firetv and --sdl2 need the native build (the Docker image builds the Google Play package with SDL 1.2 only)" >&2
            exit 1
        fi
        DOCKER_ARGS=(); $NO_SIGN && DOCKER_ARGS+=(--no-sign)
        exec "$SCRIPT_DIR/../../build-android.sh" "$version_number" release "${DOCKER_ARGS[@]+"${DOCKER_ARGS[@]}"}"
    fi

    GAME_NAME="Rockbot$version_number"
    GAME_DIR="$SCRIPT_DIR/../games/$GAME_NAME"
    if [ ! -d "$GAME_DIR" ]; then
        echo "Game folder not found: $GAME_DIR"
        exit 1
    fi

    # Expect icon and logo in images/ within the chosen game folder
    ICON_SRC="$GAME_DIR/images/icon_android.png"
    LOGO_SRC="$GAME_DIR/images/logo_android.png"

    if [ ! -f "$ICON_SRC" ]; then
        echo "Icon not found: $ICON_SRC"
        exit 1
    fi
    if [ ! -f "$LOGO_SRC" ]; then
        echo "Logo not found: $LOGO_SRC"
        exit 1
    fi

    # Android SDK folder (override with ANDROID_BASE): the first one that has the commandergenius project.
    if [ -z "${ANDROID_BASE:-}" ]; then
        for d in /mnt/SamsungEXT4/development/SDK/Android /mnt/ExtraData/Devel/SDK/Android; do
            if [ -d "$d/commandergenius" ]; then ANDROID_BASE="$d"; break; fi
        done
    fi
    if [ -z "${ANDROID_BASE:-}" ] || [ ! -d "$ANDROID_BASE/commandergenius" ]; then
        echo "Android SDK folder not found (set ANDROID_BASE to the folder with commandergenius/, SDK/ and android-ndk-r29/)" >&2
        exit 1
    fi
    export PELYA_ANDROID_SDK="$ANDROID_BASE/commandergenius"

    # Patches for the commandergenius tree that are newer than the Docker image / the pinned commit
    # (ports/android/overlay/0003-*.patch and up: mikmod types). Applied once; a patch that is already there is skipped.
    for overlay_patch in "$SCRIPT_DIR/../../ports/android/overlay/"000[3-9]-*.patch; do
        [ -f "$overlay_patch" ] || continue
        if git -C "$PELYA_ANDROID_SDK" apply --check "$overlay_patch" 2>/dev/null; then
            git -C "$PELYA_ANDROID_SDK" apply "$overlay_patch" && echo "Applied $(basename "$overlay_patch") to $PELYA_ANDROID_SDK"
        fi
    done
    # Fire TV only: the TV launcher entry. It is applied for a --firetv build and taken out again when the script ends, and a
    # leftover from an interrupted Fire TV build is removed before a normal build, so the Google Play package never has it.
    FIRETV_PATCH="$SCRIPT_DIR/../../ports/android/overlay-firetv/0001-leanback-launcher.patch"
    if git -C "$PELYA_ANDROID_SDK" apply -R --check "$FIRETV_PATCH" 2>/dev/null; then
        git -C "$PELYA_ANDROID_SDK" apply -R "$FIRETV_PATCH" && echo "Removed the Fire TV launcher entry left over in $PELYA_ANDROID_SDK"
    fi
    if $FIRETV; then
        git -C "$PELYA_ANDROID_SDK" apply "$FIRETV_PATCH" || { echo "ERROR: the Fire TV patch does not apply to $PELYA_ANDROID_SDK" >&2; exit 1; }
        trap 'git -C "$PELYA_ANDROID_SDK" apply -R "$FIRETV_PATCH" 2>/dev/null' EXIT
        echo "Fire TV build: LEANBACK_LAUNCHER entry added to the manifest template"
    fi
    export ANDROID_HOME="$ANDROID_BASE/SDK"
    NDK_REAL="$ANDROID_BASE/android-ndk-r29"
    # The commandergenius scripts write the NAME of the folder in ANDROID_NDK_HOME as Gradle's ndkVersion, and the Android Gradle plugin wants a
    # version number: with "android-ndk-r29" it warns "[CXX1103] Requested NDK version 'android-ndk-r29' could not be parsed".
    # The plugin no longer reads ANDROID_NDK_HOME ("Not considering ANDROID_NDK_HOME because support was removed after deprecation period"):
    # it finds the NDK only as <SDK>/ndk/<revision>, android.ndkPath or local.properties. Without it Gradle cannot find llvm-strip ("Unable to
    # strip the following libraries"), packages the libraries as they are and the APK grows from ~45 MB to ~200 MB. So the NDK is linked into the
    # SDK as ndk/<revision> (the revision comes from source.properties), the place where sdkmanager would put it.
    NDK_REV="$(sed -n 's/^Pkg\.Revision *= *//p' "$NDK_REAL/source.properties" 2>/dev/null | head -n 1)"
    if [ -n "$NDK_REV" ] && mkdir -p "$ANDROID_HOME/ndk" && ln -sfn "$NDK_REAL" "$ANDROID_HOME/ndk/$NDK_REV"; then
        export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/$NDK_REV"
    else
        echo "WARNING: could not link the NDK into $ANDROID_HOME/ndk/<revision>: Gradle will not find the NDK, the libraries stay unstripped" >&2
        export ANDROID_NDK_HOME="$NDK_REAL"
    fi
    # An NDK unpacked without its symbolic links has llvm-strip as a 12-byte text file: Gradle then cannot strip the libraries (see cmd_fix_ndk).
    fix_ndk_step "$NDK_REAL" || echo "WARNING: could not repair the NDK links, the libraries may stay unstripped" >&2
    # add NDK to path
    #export PATH=$PATH:$PELYA_ANDROID_SDK:$ANDROID_NDK_HOME/build:$ANDROID_HOME/build-tools/29.0.3
    export PATH=$PATH:$PELYA_ANDROID_SDK:$ANDROID_NDK_HOME/build:$ANDROID_HOME/build-tools/36.1.0


    response=y   # the data version is the version file, bumped by release.sh
    case $response in
    	[yY][eE][sS]|[yY])
    		ROCKDROIDDIR=`pwd`
    		export ROCKDROIDDIR

    		#copy icon (from selected game folder)
    		cp "$ICON_SRC" "$SCRIPT_DIR/../../icon.png"

    		#read -p "Press any key to continue..." -n1 -s
    		#copy data
    		rm -r -f ./Android
    		if [ -e ./Android ]; then
    			echo "ERROR: cannot remove $(pwd)/Android (owned by root? a Docker build creates it as root): the game data would be left out of the package." >&2
    			echo "       Remove it first, e.g.: docker run --rm --entrypoint /bin/rm -v \"\$PWD\":/w rockbot-android:latest -rf /w/Android" >&2
    			exit 1
    		fi
    		mkdir ./Android
    		mkdir ./Android/data
    		mkdir ./Android/data/games
    		rsync -r --exclude=.svn ../fonts ./Android/data
    		rsync -r --exclude=.svn ../shared ./Android/data
    		rsync -r --exclude=.svn "$GAME_DIR" ./Android/data/games

    		#mkdir $PELYA_ANDROID_SDK/project/jni/application/rockbot
    		cp -r ./files/android $PELYA_ANDROID_SDK/project/jni/application/rockbot
    		cp ./files/android/AndroidAppSettings.cfg $PELYA_ANDROID_SDK/project/jni/application/src/
            cp ./files/android/AndroidAppSettings.cfg $PELYA_ANDROID_SDK/project/jni/application/rockbot/

    		#export GRADLE_OPTS="org.gradle.jvmargs=-Xmx2000m -Xms1724m -Xmx5048m"
    		rm ./Android/data/game*.sav
    		rm ./Android/data/config_v*.sav
    		cd ./Android/data
    		zip -r ../data_$VERSIONNAME.zip ./fonts ./games ./shared
    		cd ..

    		if [ ! -d "$PELYA_ANDROID_SDK/project/jni/application/rockbot/AndroidData/" ]; then
    			mkdir $PELYA_ANDROID_SDK/project/jni/application/rockbot/AndroidData/
    		fi
    		rm $PELYA_ANDROID_SDK/project/jni/application/rockbot/AndroidData/*.zip
    		cp ./data_$VERSIONNAME.zip $PELYA_ANDROID_SDK/project/jni/application/rockbot/AndroidData/
    		if [ ! -s "$PELYA_ANDROID_SDK/project/jni/application/rockbot/AndroidData/data_$VERSIONNAME.zip" ]; then
    			echo "ERROR: the game data zip data_$VERSIONNAME.zip was not made or not copied into the Android project: the app would try to download it." >&2
    			exit 1
    		fi
    		#copy splashscreen (from selected game folder)
    		cp "$LOGO_SRC" $PELYA_ANDROID_SDK/project/jni/application/src/AndroidData/logo.png
    		# Android TV / Fire TV banner (320x180, shown in the TV launcher); the source folder is the repository root
    		cp "$SCRIPT_DIR/files/android/banner_v$version_number.png" $PELYA_ANDROID_SDK/project/jni/application/src/banner.png

    		cd $PELYA_ANDROID_SDK

    		LINENUMBER=`grep -n "AppDataDownloadUrl=" AndroidAppSettings.cfg | cut -f1 -d:`
    		LINENUMBERVERSION=`grep -n "AppVersionName=" AndroidAppSettings.cfg | cut -f1 -d:`
    		LINENUMBERAPPNAME=`grep -n "AppName=" AndroidAppSettings.cfg | cut -f1 -d:`
    		LINENUMBERFULLNAME=`grep -n "AppFullName=" AndroidAppSettings.cfg | cut -f1 -d:`
    		LINEVERSIONNUMBER=`grep -n "AppVersionCode=" AndroidAppSettings.cfg | cut -f1 -d:`

    		LINEVERSIONSTRING="$(version_code)" || exit 1
    		echo "$LINEVERSIONSTRING"

    		if [[ -z "$LINENUMBER" ]]
    		then
                        echo "Error getting LINENUMBER"
                        exit 1
    		fi
    		if [[ -z "$LINENUMBERVERSION" ]]
    		then
                        echo "Error getting LINENUMBERVERSION"
                        exit 1
    		fi
    		if [[ -z "$LINENUMBERAPPNAME" ]]
    		then
                        echo "Error getting LINENUMBERAPPNAME"
                        exit 1
    		fi
    		if [[ -z "$LINENUMBERFULLNAME" ]]
    		then
                        echo "Error getting LINENUMBERFULLNAME"
                        exit 1
    		fi

    		sed $LINENUMBER'c\'"AppDataDownloadUrl=\"!Game Data|data_$VERSIONNAME.zip\"" ./AndroidAppSettings.cfg > ./AndroidAppSettings.cfg.temp1
    		sed $LINENUMBERVERSION'c\'"AppVersionName=\"$VERSIONNAME\"" AndroidAppSettings.cfg.temp1 > AndroidAppSettings.cfg.temp2
    		sed $LINENUMBERAPPNAME'c\'"AppName=\"Rockbot $version_number\"" AndroidAppSettings.cfg.temp2 > AndroidAppSettings.cfg.temp3
    		# Rockbot 1 is net.upperland.rockdroid on Google Play and net.upperland.rockbot on the Amazon Appstore (--firetv,
    		# the package of the existing Amazon listing). Rockbot 2 is net.upperland.rockdroid2 on both.
    		if [ "$version_number" == "1" ]; then
    			if $FIRETV; then APP_PACKAGE="net.upperland.rockbot"; else APP_PACKAGE="net.upperland.rockdroid"; fi
    			sed $LINENUMBERFULLNAME'c\'"AppFullName=$APP_PACKAGE" AndroidAppSettings.cfg.temp3 > AndroidAppSettings.cfg.temp4
    		else
    			sed $LINENUMBERFULLNAME'c\'"AppFullName=net.upperland.rockdroid$version_number" AndroidAppSettings.cfg.temp3 > AndroidAppSettings.cfg.temp4
    		fi
    		sed $LINEVERSIONNUMBER'c\'"AppVersionCode=$LINEVERSIONSTRING" AndroidAppSettings.cfg.temp4 > AndroidAppSettings.cfg.new
    		# keep the native libs compressed in the APK (the commandergenius default stores them uncompressed: ~170 MB instead of ~60 MB)
    		grep -q '^ExtractNativeLibs=' AndroidAppSettings.cfg.new || echo 'ExtractNativeLibs=y' >> AndroidAppSettings.cfg.new
    		sed -i 's/^ExtractNativeLibs=.*/ExtractNativeLibs=y/' AndroidAppSettings.cfg.new
    		# Fire TV package: -DFIRETV turns on the remote's media-key mapping (inputlib.cpp). inputlib.cpp is touched so the
    		# next build of the other kind compiles it again with the right flags.
    		$FIRETV && sed -i "s/^AppCppflags='-DANDROID /AppCppflags='-DANDROID -DFIRETV /" AndroidAppSettings.cfg.new
    		touch "$SCRIPT_DIR/../../inputlib.cpp"
    		if $SDL2; then
    			# Pelya's SDL2: libraries have upper-case names (the lower-case ones are the SDL 1.2 versions), the game gets -DSDL2 and the
    			# <SDL2/...> header names (ports/android/sdl2_include), and SDL2_gfx's rotozoom is compiled into the game (Pelya has only the SDL 1.2 SDL_gfx).
    			SDL2_INCLUDE="$(cd "$SCRIPT_DIR/../../ports/android/sdl2_include" && pwd)"
    			sed -i 's/^LibSdlVersion=.*/LibSdlVersion=2.0/' AndroidAppSettings.cfg.new
    			sed -i 's/^CompiledLibraries=.*/CompiledLibraries="SDL2_image SDL2_mixer SDL2_ttf"/' AndroidAppSettings.cfg.new
    			# on a version change Pelya's launcher code restarts through RestartMainActivity, which only the SDL 1.2 manifest declares (it crashed on start-up);
    			# the setting only resets Pelya's own launcher config, not the game's saves or configuration
    			sed -i 's/^ResetSdlConfigForThisVersion=.*/ResetSdlConfigForThisVersion=n/' AndroidAppSettings.cfg.new
    			sed -i "s|^AppCppflags='-DANDROID |AppCppflags='-DANDROID -DSDL2 -I$SDL2_INCLUDE |" AndroidAppSettings.cfg.new
    			sed -i "s|^AppSubdirsBuild='\(.*\)'|AppSubdirsBuild='\1 ./ports/android/sdl2_gfx'|" AndroidAppSettings.cfg.new
    			grep -q -- '-DSDL2' AndroidAppSettings.cfg.new && grep -q 'sdl2_gfx' AndroidAppSettings.cfg.new && grep -q '^LibSdlVersion=2.0' AndroidAppSettings.cfg.new \
    				|| { echo "ERROR: could not switch the settings to SDL2" >&2; exit 1; }
    			# SDL2_mixer plays the .mod music with libxmp (off by default in its Android.mk; it uses ?=, so the environment sets it)
    			export SUPPORT_MOD_XMP=true
    			# codecs the game does not use: Pelya's WavPack module assembles 32-bit ARM code for the 64-bit ABI and fails; the game music is .mod
    			export SUPPORT_WAVPACK=false SUPPORT_GME=false
    		fi


            cd $PELYA_ANDROID_SDK
    #       pwd
    #		read -p "Press any key to continue... " -n1 -s

    		cp AndroidAppSettings.cfg AndroidAppSettings.cfg.old
    		cp AndroidAppSettings.cfg.new AndroidAppSettings.cfg

    		# Switching between SDL 1.2 and SDL2 (or changing the SDL2_mixer codecs): the objects were compiled with the other headers and flags (ndk-build does not notice
    		# a change of flags), so they are removed and the game is compiled again. The SDL libraries are separate modules.
    		SDL_VARIANT="sdl12"; $SDL2 && SDL_VARIANT="sdl2-xmp-nowavpack-nogme"   # the name also records the SDL2_mixer codec set (SUPPORT_* above)
    		VARIANT_FILE="$PELYA_ANDROID_SDK/project/obj/.rockbot_sdl_variant"
    		if [ "$(cat "$VARIANT_FILE" 2>/dev/null || echo sdl12)" != "$SDL_VARIANT" ]; then
    			echo "Switching to $SDL_VARIANT: compiling the game again"
    			rm -rf "$PELYA_ANDROID_SDK"/project/obj/local/*/objs/application "$PELYA_ANDROID_SDK"/project/obj/local/*/objs-debug/application \
    				"$PELYA_ANDROID_SDK"/project/obj/local/*/objs/SDL2_mixer "$PELYA_ANDROID_SDK"/project/obj/local/*/objs-debug/SDL2_mixer
    		fi
    		mkdir -p "$PELYA_ANDROID_SDK/project/obj" && echo "$SDL_VARIANT" > "$VARIANT_FILE"

    		./changeAppSettings.sh rockbot -a

    		if $SDL2 && $FIRETV; then
    			# the SDL2 manifest template comes from the SDL2 submodule (not patched like the SDL 1.2 template above): add the TV entries to
    			# the generated project/AndroidManifest.xml, which is written again by every changeAppSettings.sh run
    			MANIFEST="$PELYA_ANDROID_SDK/project/AndroidManifest.xml"
    			sed -i 's|<application |<application android:banner="@drawable/banner" android:isGame="true" |' "$MANIFEST"
    			sed -i '0,/<category android:name="android.intent.category.LAUNCHER" \/>/s||&\n                <category android:name="android.intent.category.LEANBACK_LAUNCHER" />|' "$MANIFEST"
    			sed -i 's|<uses-feature android:glEsVersion|<uses-feature android:name="android.software.leanback" android:required="false" />\n    <uses-feature android:glEsVersion|' "$MANIFEST"
    			grep -q LEANBACK_LAUNCHER "$MANIFEST" && grep -q 'android:banner' "$MANIFEST" && grep -q 'software.leanback' "$MANIFEST" \
    				|| { echo "ERROR: could not add the Fire TV entries to $MANIFEST" >&2; exit 1; }
    			echo "Fire TV SDL2 build: LEANBACK_LAUNCHER entry, banner and leanback feature added to the manifest"
    		fi

    		# build debug and copy library so we can track
    		./build.sh rockbot debug

    		# build release
    		./build.sh rockbot release
    		APK_NAME="Rockbot${version_number}_${PACKAGE_KIND}_$VERSIONNAME.apk"
    		rm -f "$ROCKDROIDDIR/$APK_NAME" "$ROCKDROIDDIR/${APK_NAME%.apk}_UNSIGNED.apk"
    		cp ./project/app/build/outputs/apk/release/app-release-unsigned.apk "$ROCKDROIDDIR/TEMP_$APK_NAME"
    		# remove as assinaturas do Android (caso haja alguma, por engano)
    		zip -d "$ROCKDROIDDIR/TEMP_$APK_NAME" 'META-INF/*'
    		# realinha o APK
    		zipalign -f -v 4 "$ROCKDROIDDIR/TEMP_$APK_NAME" "$ROCKDROIDDIR/$APK_NAME"
    		rm -f "$ROCKDROIDDIR/TEMP_$APK_NAME"
    		# assina o APK (v1 + v2)
    		KEYSTORE="${ANDROID_KEYSTORE:-$HOME/.android/my-release-key.keystore}"
    		$NO_SIGN || android_keystore_password || true   # KWallet when the variable is not set (common.sh)
    		if $NO_SIGN; then
    			# Android refuses an unsigned APK ("the package looks invalid"): the name says so, so it cannot be mistaken for an installable one
    			mv -f "$ROCKDROIDDIR/$APK_NAME" "$ROCKDROIDDIR/${APK_NAME%.apk}_UNSIGNED.apk"
    			APK_NAME="${APK_NAME%.apk}_UNSIGNED.apk"
    			echo "Leaving the APK unsigned (--no-sign): $APK_NAME cannot be installed until it is signed (./android.sh sign $APK_NAME)"
    		elif [ ! -f "$KEYSTORE" ]; then
    			echo "ERROR: the release keystore $KEYSTORE does not exist, so the APK cannot be signed and Android would refuse to install it." >&2
    			echo "       Set ANDROID_KEYSTORE to the keystore, or build with --no-sign to get an unsigned package (named ..._UNSIGNED.apk)." >&2
    			exit 1
    		elif [ -n "${ANDROID_KEYSTORE_PASS:-}" ]; then
    			apksigner sign --ks "$KEYSTORE" --ks-pass env:ANDROID_KEYSTORE_PASS --v1-signing-enabled true --v2-signing-enabled true "$ROCKDROIDDIR/$APK_NAME"
    		elif [ -t 0 ]; then
    			apksigner sign --ks "$KEYSTORE" --v1-signing-enabled true --v2-signing-enabled true "$ROCKDROIDDIR/$APK_NAME"
    		else
    			echo "ERROR: no ANDROID_KEYSTORE_PASS and no terminal to ask the keystore password: the APK would be left unsigned" >&2
    			echo "       (Google Play and Android refuse it). Set ANDROID_KEYSTORE_PASS (or store it in KWallet: apk-keystore in the folder Rockbot), or sign it afterwards with ./android.sh sign $APK_NAME, or use --no-sign." >&2
    			exit 1
    		fi
    		if ! $NO_SIGN && [ -f "$KEYSTORE" ]; then
    			apksigner verify --print-certs "$ROCKDROIDDIR/$APK_NAME" > /dev/null || { echo "ERROR: $APK_NAME has an invalid signature" >&2; exit 1; }
    		fi
    		if [ ! -s "$ROCKDROIDDIR/$APK_NAME" ]; then
    			echo "ERROR: the Android build did not produce $APK_NAME (see the compiler errors above)" >&2
    			exit 1
    		fi
    		# the data zip is an asset of the package: without it the app says "Failed connecting to data_<version>.zip" and closes
    		check_data_step "$ROCKDROIDDIR/$APK_NAME" "$VERSIONNAME" "$version_number" || exit 1
    		# the package can be installed: valid zip, the game library, version, zip-aligned and signed (unsigned only with --no-sign)
    		APK_CHECK_ARGS=(--version "$VERSIONNAME")
    		$NO_SIGN && APK_CHECK_ARGS+=(--allow-unsigned)
    		check_apk_step "$ROCKDROIDDIR/$APK_NAME" "${APK_CHECK_ARGS[@]}" || exit 1
    		# copy mappings.txt so we can use for later debugging
    		cp ./project/app/build/outputs/mapping/release/mapping.txt "$ROCKDROIDDIR/Rockbot${version_number}_mappings_$($FIRETV && echo FireTV_)$VERSIONNAME.txt"
    		# Google Play bundle (.aab): same native libraries and assets, built by Gradle from the project the APK came from.
    		# The releaseWithDebugInfo variant also embeds the native debug symbols in the bundle, so Play needs no separate upload.
    		if $BUILD_AAB; then
    			AAB_NAME="Rockbot${version_number}_Android_$VERSIONNAME.aab"
    			( cd "$PELYA_ANDROID_SDK/project" && ./gradlew bundleReleaseWithDebugInfo ) || { echo "ERROR: the bundle build failed" >&2; exit 1; }
    			AAB_BUILT="$PELYA_ANDROID_SDK/project/app/build/outputs/bundle/releaseWithDebugInfo/app-releaseWithDebugInfo.aab"
    			[ -s "$AAB_BUILT" ] || { echo "ERROR: $AAB_BUILT was not produced" >&2; exit 1; }
    			( cd "$PELYA_ANDROID_SDK/project" && ../copyAssets.sh pack-binaries-bundle "app/build/outputs/bundle/releaseWithDebugInfo/app-releaseWithDebugInfo.aab" )
    			rm -f "$ROCKDROIDDIR/$AAB_NAME"
    			cp "$AAB_BUILT" "$ROCKDROIDDIR/$AAB_NAME"
    			if $NO_SIGN; then
    				mv -f "$ROCKDROIDDIR/$AAB_NAME" "$ROCKDROIDDIR/${AAB_NAME%.aab}_UNSIGNED.aab"
    				AAB_NAME="${AAB_NAME%.aab}_UNSIGNED.aab"
    				echo "Leaving the bundle unsigned (--no-sign): $AAB_NAME is not accepted by Google Play until it is signed (./android.sh sign $AAB_NAME)"
    			elif [ ! -f "$KEYSTORE" ]; then
    				echo "ERROR: the release keystore $KEYSTORE does not exist, so the bundle cannot be signed" >&2
    				exit 1
    			elif [ -n "${ANDROID_KEYSTORE_PASS:-}" ]; then
    				sign_aab "$ROCKDROIDDIR/$AAB_NAME" "$KEYSTORE" || exit 1
    			else
    				echo "ERROR: no keystore password for the bundle (see the APK message above)" >&2
    				exit 1
    			fi
    			check_data_step "$ROCKDROIDDIR/$AAB_NAME" "$VERSIONNAME" "$version_number" || exit 1
    			echo "Bundle: $ROCKDROIDDIR/$AAB_NAME"
    		fi
    		# native debug symbols for Google Play (Play Console > release > Native debug symbols): the unstripped
    		# libraries of every ABI plus the NDK's libc++_shared.so, in <abi>/<lib>.so folders. Play matches them to
    		# the app by Build ID, so they must come from this very build (the next build overwrites obj/local).
    		if $FIRETV; then   # Amazon takes no symbols zip
    			echo "Package: $ROCKDROIDDIR/$APK_NAME"
    			exit 0
    		fi
    		SYMBOLS_ZIP="$ROCKDROIDDIR/Rockbot${version_number}_Android_native-debug-symbols_$VERSIONNAME.zip"
    		SYMBOLS_DIR="$(mktemp -d)"
    		NDK_LIBS="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib"
    		for pair in arm64-v8a:aarch64-linux-android armeabi-v7a:arm-linux-androideabi x86:i686-linux-android x86_64:x86_64-linux-android; do
    			abi="${pair%%:*}"
    			mkdir -p "$SYMBOLS_DIR/$abi"
    			cp "$PELYA_ANDROID_SDK"/project/obj/local/$abi/*.so "$SYMBOLS_DIR/$abi/"
    			cp "$NDK_LIBS/${pair##*:}/libc++_shared.so" "$SYMBOLS_DIR/$abi/" 2>/dev/null || echo "Warning: libc++_shared.so of $abi not found in the NDK"
    		done
    		# the engine library must be the one inside the APK
    		apk_id="$(unzip -p "$ROCKDROIDDIR/$APK_NAME" lib/arm64-v8a/libapplication.so | file -b - | grep -o 'BuildID\[sha1\]=[0-9a-f]*')"
    		sym_id="$(file -b "$SYMBOLS_DIR/arm64-v8a/libapplication.so" | grep -o 'BuildID\[sha1\]=[0-9a-f]*')"
    		if [ -n "$apk_id" ] && [ "$apk_id" = "$sym_id" ]; then
    			rm -f "$SYMBOLS_ZIP"
    			(cd "$SYMBOLS_DIR" && zip -qr -9 "$SYMBOLS_ZIP" .)
    			echo "Symbols: $SYMBOLS_ZIP"
    		else
    			echo "Warning: the symbols do not match the APK (APK $apk_id, symbols $sym_id): no symbols zip written" >&2
    		fi
    		rm -rf "$SYMBOLS_DIR"
    		echo "Package: $ROCKDROIDDIR/$APK_NAME"
    		;;
    	*)
    		echo "Aborted."
    		;;
    esac
}

# ------------------------------------------------------------------------------------------------------------------------------
case "${1:-}" in
    sign)       shift; set -euo pipefail; cmd_sign "$@" ;;
    check)      shift; set -uo pipefail; cmd_check_apk "$@" ;;
    check-data) shift; set -euo pipefail; cmd_check_data "$@" ;;
    fix-ndk)    shift; set -euo pipefail; cmd_fix_ndk "$@" ;;
    -h|--help|help) usage ;;
    *)          cmd_build "$@" ;;
esac
