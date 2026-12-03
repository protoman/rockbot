#!/usr/bin/env python3
"""Offline check: APE QUAKE damage per use matches the PC.

PC: the quake lives 51 shake steps of QUAKE_TIMER (20 ms, so one every 2
frames at 60 fps, projectilelib.cpp move_quake) = 102 frames and hits every
grounded enemy whenever its hit window is over; the boss window is 1500 ms, so
one use hits a boss twice. A full gauge (28, 4 per use) must therefore kill
every boss weak to it. The weapon also honours its max_shots (1).
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PC_QUAKE_FRAMES = 51 * 2
COST = 4


def read(p):
    return open(os.path.join(ROOT, p)).read()


def define(text, name):
    return int(re.search(r"#define\s+%s\s+(\d+)" % name, text).group(1))


def main():
    shot = read("src/shot.c")
    life = define(shot, "SHOT_QUAKE_LIFE")
    window = define(read("src/enemy.c"), "BOSS_HURT_FRAMES")
    gauge = define(read("src/player.h"), "PLAYER_INITIAL_HP")
    hits = lambda frames: 1 + (frames - 1) // (window + 1)
    errors = 0
    if hits(life) != hits(PC_QUAKE_FRAMES):
        print("FAIL  one quake hits a boss %d time(s), PC %d (life %d frames)"
              % (hits(life), hits(PC_QUAKE_FRAMES), life))
        errors += 1
    for path in sorted(glob.glob(os.path.join(ROOT, "src/stage*_enemies.c"))):
        for line in open(path):
            m = re.match(r"\s+/\* \d+ \*/ \{ &\w+, (.*?)\{ ([\d, ]+) \}.*// (.* BOT)$",
                         line.rstrip())
            if not m:
                continue
            hp = int(m.group(1).split(",")[1])
            mul = int(m.group(2).split(",")[1])
            if not mul or hp < 20:
                continue
            uses = gauge // COST
            total = uses * hits(life) * mul
            if total < hp <= uses * hits(PC_QUAKE_FRAMES) * mul:
                print("FAIL  %s: a full gauge deals %d of %d HP" % (m.group(3), total, hp))
                errors += 1
    if not re.search(r"pd->max_shots && live >= pd->max_shots", shot):
        print("FAIL  src/shot.c ignores the weapon projectile's max_shots")
        errors += 1
    print("%d quake error(s)" % errors)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
