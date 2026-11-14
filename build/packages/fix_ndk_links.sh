#!/usr/bin/env bash
# Repairs the symbolic links of an Android NDK that were flattened into small text files when the NDK was unpacked
# (for example from a zip onto a file system or tool that drops links): "llvm-strip" is then a 12-byte file that holds the
# text "llvm-objcopy", so it cannot run and Gradle warns "Unable to strip the following libraries, packaging them as
# they are" (the APK carries the debug symbols, ~160 MB of libraries instead of ~23 MB).
# Each tool of the LLVM multi-call list below is replaced by a link to the program it stands for, only when it is a plain file
# under 100 bytes whose content is exactly that program's name (and the program exists), so nothing else is touched.
# Usage: ./fix_ndk_links.sh [NDK folder]     (default: android-ndk-r29 in $ANDROID_BASE or the SDK folder of android_build.sh)
# Prints what it repaired; exits 0 when nothing was needed.
set -euo pipefail
NDK="${1:-${ANDROID_BASE:-/mnt/SamsungEXT4/development/SDK/Android}/android-ndk-r29}"
BIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
[ -d "$BIN" ] || { echo "NDK tools folder not found: $BIN" >&2; exit 1; }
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
exit 0
