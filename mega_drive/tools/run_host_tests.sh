#!/usr/bin/env bash
# Host cost tests: compile the REAL port sources against counting stubs and run
# them natively. No emulator, no SGDK — see tests/host/.
set -eu
cd "$(dirname "$0")/.."
OUT=/tmp/opencode/host-tests
mkdir -p "$OUT"
CC=${CC:-gcc}
CFLAGS="-std=gnu11 -O1 -DMD_HOST_TEST -I tests/host -I src -I res"

# keep the room fixture in step with the converted data
/home/iuri/python3/bin/python3 tools/emit_host_fixture.py 0 1 >/dev/null

echo "== objects cost (work per frame)"
$CC $CFLAGS -o "$OUT/objects_cost" \
    src/object.c tests/host/stubs.c tests/host/fixtures/stage0_map1.c \
    tests/host/objects_cost.c
"$OUT/objects_cost"

echo "== boss door collision (report: DESTRIN SHIP inside the door)"
$CC $CFLAGS -o "$OUT/door_block_test" \
    src/object.c tests/host/stubs.c tests/host/door_block_test.c
"$OUT/door_block_test"

echo "== stale sprite handles across a pool restart"
$CC $CFLAGS -o "$OUT/stale_sprite_test" \
    src/object.c tests/host/stubs.c tests/host/stale_sprite_test.c
"$OUT/stale_sprite_test"

echo "== large beam layout"
$CC $CFLAGS -o "$OUT/beam_test" tests/host/beam_test.c
"$OUT/beam_test"

echo "== castle path (PC draw_castle_path parity)"
python3 tools/convert_castle_path.py >/dev/null
$CC $CFLAGS -o "$OUT/castle_path_test" \
    src/castle_path_draw.c src/castle_path_data.c tests/host/castle_path_test.c
"$OUT/castle_path_test"
