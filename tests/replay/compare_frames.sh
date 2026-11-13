#!/usr/bin/env bash
# Compare the pictures of two builds (or of one build with and without a switch) pixel by pixel on the same replay.
# Usage: tests/replay/compare_frames.sh <binary A> <binary B> <script.replay> <game folder> <stage> <ms,ms,...> [env for B, e.g. ROCKBOT_NO_FAST_ALPHA=1]
# Saves frame_<ms>.bmp of both runs (ROCKBOT_FRAME_DUMP) and prints, per picture, how many pixels differ and by how much.
# Needs python3 with PIL (python3-pil).
set -euo pipefail
A="$(readlink -f "${1:?binary A}")"; B="$(readlink -f "${2:?binary B}")"; SCRIPT="$(readlink -f "${3:?script}")"
GAME="${4:?game}"; STAGE="${5:?stage}"; TIMES="${6:?ms list}"; ENVB="${7:-}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$(mktemp -d)"; mkdir -p "$OUT/a" "$OUT/b"
run() { # binary, dump dir, extra env
    local bin="$1" dir="$2" extra="$3" work; work="$(mktemp -d)"
    mkdir -p "$work/home" "$work/run"; cp "$bin" "$work/run/rockbot_linux"
    for d in games fonts shared; do ln -s "$ROOT/build/$d" "$work/run/$d"; done
    ( cd "$work/run" && env $extra ROCKBOT_REPLAY="$SCRIPT" ROCKBOT_FRAME_DUMP="$dir@$TIMES" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME="$work/home" \
        timeout -s KILL "${REPLAY_TIMEOUT:-600}" ./rockbot_linux --quickload --stage "$STAGE" --gamename "$GAME" > "$dir/log.txt" 2>&1 || true )
}
run "$A" "$OUT/a" ""
run "$B" "$OUT/b" "$ENVB"
python3 - "$OUT" <<'PY'
import sys,glob,os
from PIL import Image
out=sys.argv[1]
for fa in sorted(glob.glob(out+'/a/frame_*.bmp')):
    fb=fa.replace('/a/','/b/')
    if not os.path.exists(fb): print(os.path.basename(fa),'missing in B'); continue
    a=Image.open(fa).convert('RGB'); b=Image.open(fb).convert('RGB')
    if a.size!=b.size: print(os.path.basename(fa),'different sizes',a.size,b.size); continue
    pa,pb=a.load(),b.load(); w,h=a.size; n=0; worst=0
    for y in range(h):
        for x in range(w):
            d=max(abs(pa[x,y][i]-pb[x,y][i]) for i in range(3))
            if d: n+=1; worst=max(worst,d)
    print(f'{os.path.basename(fa)}: {n} of {w*h} pixels differ, largest channel difference {worst}')
print('pictures kept in',out)
PY
