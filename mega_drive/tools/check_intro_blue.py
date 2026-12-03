#!/usr/bin/env python3
"""BUG-065: the boss-intro backdrop (stage intro + ending parade) looked green.

The art has no colorkey pixel; rounding each channel to the nearest MD level
moved its two main blues towards green. For both, the converted colour must not
be greener (G relative to B) than the PC art. Run after tools/build_assets.py.
"""
import os
import re
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVELS = (0, 36, 73, 109, 146, 182, 219, 255)

src = Image.open(os.path.join(ROOT, "images/backgrounds/boss_intro/boss_intro_bg.png"))
src = src.convert("RGB").crop((0, 0, 320, 224))
strip = Image.open(os.path.join(ROOT, "res/boss_intro_bg_tiles.png")).convert("RGB")
text = open(os.path.join(ROOT, "src/boss_intro_bg_map.c")).read()
body = text[text.index("{") + 1:text.rindex("}")]
cells = [int(v, 0) for v in re.findall(r"0x[0-9A-Fa-f]+|\d+", body)]

bad = 0
for want in ((30, 92, 154), (8, 25, 42)):          # panel, bottom band
    got = {}
    for y in range(224):
        for x in range(320):
            if src.getpixel((x, y)) != want:
                continue
            tile = cells[(y // 8) * 40 + x // 8] & 0x7FF
            c = strip.getpixel((tile * 8 + x % 8, y % 8))
            got[c] = got.get(c, 0) + 1
    if not got:
        sys.exit(f"FAIL  {want} not found in the art")
    r, g, b = max(got, key=got.get)
    ok = b > 0 and g / b <= want[1] / want[2] + 0.01
    bad += not ok
    print(f"{'ok  ' if ok else 'FAIL'}  PC {want} -> MD {(r, g, b)}")
sys.exit(1 if bad else 0)
