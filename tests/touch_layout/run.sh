#!/usr/bin/env bash
# Checks of the Android touch-button layout (ports/android/touch_layout.h) on this machine: no SDL needed.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
OUT="${TMPDIR:-/tmp}/rockbot_touch_layout_test"
mkdir -p "$OUT"
g++ -O2 -std=c++11 -Wall -Wextra -o "$OUT/touch_layout_test" touch_layout_test.cpp
"$OUT/touch_layout_test"
