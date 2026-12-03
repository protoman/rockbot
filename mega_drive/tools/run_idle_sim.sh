#!/usr/bin/env bash
# Soak test: real enemy/projectile code, idle player, ASan/UBSan.
# See tests/host/idle_sim.c. Run: tools/run_idle_sim.sh
set -eu
cd "$(dirname "$0")/.."
OUT=/tmp/opencode/host-tests/idle
mkdir -p "$OUT"
F="-std=gnu11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DMD_HOST_TEST -I tests/host -I src -I res"
OBJS=""
for f in src/enemy.c src/eshot.c src/effects.c src/explosion.c \
         src/object.c src/stage6_enemies.c src/stage6_objects.c \
         src/stage6_data.c tests/host/idle_sim.c; do
    o="$OUT/$(basename "$f" .c).o"
    gcc $F -w -c "$f" -o "$o"
    OBJS="$OBJS $o"
done
# every sprite definition and map blob the data references: dummies
ld -r $OBJS -o "$OUT/all.part"
{
    echo '#include <genesis.h>'
    echo 'static AnimationFrame f0={6};'
    echo 'static AnimationFrame *fr[8]={&f0,&f0,&f0,&f0,&f0,&f0,&f0,&f0};'
    echo 'static Animation a8={8,fr};'
    echo 'static Animation *an[16]={&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8,&a8};'
    nm -u "$OUT/all.part" | awk '{print $2}' | grep '_sprite$' |
        sed 's/.*/SpriteDefinition &={16,an,0,0};/'
    nm -u "$OUT/all.part" | awk '{print $2}' | grep '^stage6_' |
        sed 's/.*/char &[65536];/'
} > "$OUT/syms.c"
gcc $F -w -c "$OUT/syms.c" -o "$OUT/syms.o"
gcc $F $OBJS "$OUT/syms.o" -o "$OUT/sim"
"$OUT/sim"
