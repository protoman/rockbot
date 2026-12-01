#!/usr/bin/env python3
"""A death with no checkpoint must reload the stage's start map (map 0), not
respawn in the room the player died in (DYNAMITE BOT report). Static check of
respawn_player(): the !cp_active branch has to call stage_load(STAGE_START_MAP)
when stage_current_map differs, and STAGE_START_MAP has to match runStage."""
import re, sys, os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
p = open(os.path.join(R, "src/player.c")).read()
m = open(os.path.join(R, "src/main.c")).read()
body = p[p.index("static void respawn_player"):]
body = body[:body.index("\n}\n")]
ok = True
if not re.search(r"if \(!cp_active\) \{.*?stage_current_map != STAGE_START_MAP.*?stage_load\(STAGE_START_MAP\)", body, re.S):
    print("FAIL: no-checkpoint respawn does not reload the start map"); ok = False
if not re.search(r"#else\s*stage_load\(0\);", m):
    print("FAIL: runStage no longer starts on map 0; update STAGE_START_MAP"); ok = False
print("ok" if ok else "respawn start-map check FAILED")
sys.exit(0 if ok else 1)
