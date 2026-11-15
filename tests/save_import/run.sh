#!/usr/bin/env bash
# Compiles and runs the test of file/save_import.cpp on this machine.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
OUT="${TMPDIR:-/tmp}/rockbot_save_import_test"
mkdir -p "$OUT"
g++ -O1 -std=c++11 -Wall -Wextra -o "$OUT/save_import_test" test.cpp ../../file/save_import.cpp
"$OUT/save_import_test"
