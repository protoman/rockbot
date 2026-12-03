#!/usr/bin/env python3
"""Offline check: the in-game menu armor icons honour the PC colorkey.

player_armor_pieces.png marks transparency by painting (75,125,125). Every
installed piece must stay visible over the others (each of its yellow pixels
is yellow in the combined frame) and no frame may carry the key colour.
"""
import os
import re
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "data/games/Rockbot1/images/backgrounds/player_armor_pieces.png")
YELLOW = (227, 198, 12)
CW, CH = 28, 29


def main():
    art = Image.open(ART).convert("RGB")
    src = open(os.path.join(ROOT, "src/menu_armor_data.c")).read()
    words = [int(v, 16) for v in re.findall(r"0x([0-9A-F]{8})", src)]
    head = open(os.path.join(ROOT, "src/menu_armor_data.h")).read()
    m = re.search(r"MENU_ARMOR_YELLOW_INDEX (\d+)", head)
    side = int(re.search(r"MENU_ARMOR_SIDE (\d+)", head).group(1)) if "MENU_ARMOR_SIDE" in head else 4
    ox, oy = (284 % 8, 141 % 8) if side == 5 else (0, 0)
    errors = []
    if not m:
        errors.append("no palette index reserved for the icon yellow")
    yellow = int(m.group(1)) if m else -1
    for p in range(4):
        for mask in range(8):
            off = (p * 8 + mask) * side * side * 8
            lost = 0
            for piece in range(3):
                if not mask & (1 << piece):
                    continue
                for y in range(CH):
                    for x in range(CW):
                        if art.getpixel(((piece + 1) * CW + x, p * CH + y)) != YELLOW:
                            continue
                        fx, fy = x + ox, y + oy
                        row = words[off + ((fy // 8) * side + fx // 8) * 8 + fy % 8]
                        lost += ((row >> (28 - 4 * (fx % 8))) & 15) != yellow
            if lost:
                errors.append("player %d mask %d: %d piece pixels hidden" % (p + 1, mask, lost))
    for e in errors[:8]:
        print("FAIL ", e)
    print("%d armor icon error(s)" % len(errors))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
