# Replay tests

Deterministic runs of the game, used to check that a refactoring did not change behaviour.

* The game has a virtual clock and a scripted input (`aux_tools/replay.h`, PC builds only, off unless
  `ROCKBOT_REPLAY` is set). Nothing sleeps, so a run of minutes takes seconds.
* Each game frame writes one line to the trace: stage, map, scroll, the player (position, animation type/frame,
  direction, HP, jump/fall state, platform, shots) and every enemy on screen.
* The same script and the same build always give the same trace.

## Check a change

```
git worktree add /tmp/rockbot_old <commit before the change>      # or any other copy of the old code
# build both with the same options (cmake -S . -B <dir> -DUSE_SDL_VERSION=2 && cmake --build <dir>)
tests/replay/compare.sh /tmp/old_build/rockbot_linux /tmp/new_build/rockbot_linux
```

`same` = identical traces. `DIFFERENT` shows the first lines that differ (frame time, then what changed).

## One run

```
tests/replay/run.sh <binary> tests/replay/intro_rockbot1.replay /tmp/trace.txt [Rockbot1|Rockbot2] [stage]
```

The run uses an empty temporary HOME and the `games/` folder of this repository; your saves and config are not touched.

## Scripts

`<ms> +BUTTON|-BUTTON ... | END`, times in virtual milliseconds (see the header of `aux_tools/replay.h`). The
included script presses START for the player selection, then walks right pressing jump, shoot and dash at
pseudo-random moments, which also reaches stage select, enemies and deaths.

## Projectile paths

`compare.sh` also has two "proj" scenarios (`projectiles.replay`): with `ROCKBOT_REPLAY_PROJECTILES=1` the first frame moves
every projectile type of the game for up to 200 steps (both directions, with an owner and a target) and writes
`PRJ <id>/<direction> step=... pos=... moved=... fin=... refl=... dir=...` lines. Use it before touching
`projectile::move`/`draw`, whose trajectories the normal scenarios hardly reach.

## Test helpers (environment)

* `ROCKBOT_REPLAY_WEAPON=<n>`: the player starts with weapon `n` selected and full energy (9 = frog coil). See `coil.replay`, which
  places the coil and jumps onto it.
* `ROCKBOT_REPLAY_DROP=<ms>,<pixels>`: at that virtual time the player is lifted by that many pixels and falls (to test landings).
* `ROCKBOT_REPLAY_ABILITIES=jump|dash|jump,dash`: gives every player double jump and/or air dash.
* `coil_check.sh <binary> [game]`: lands on the frog coil and checks that the jump rises about 110 px (a regular jump rises about 55);
  the old code printed `FAIL ... 59 px`.

## Pictures

`ROCKBOT_FRAME_DUMP=<dir>@<ms>,<ms>,...` saves the screen as `<dir>/frame_<ms>.bmp` the first time it is presented at or after each
virtual time. `compare_frames.sh` runs the same replay twice (two binaries, or one binary with an environment switch for the second run)
and compares the pictures pixel by pixel:

```
tests/replay/compare_frames.sh build/rockbot_linux build/rockbot_linux tests/replay/mixed.replay Rockbot2 3 "3000,9000,20000" ROCKBOT_NO_FAST_ALPHA=1
tests/replay/compare_frames.sh build/rockbot_linux build/rockbot_linux tests/replay/mixed.replay Rockbot2 1 "500,3000,25500" ROCKBOT_NO_TEXT_CACHE=1
```

`ROCKBOT_NO_FAST_ALPHA=1` turns off the hand-written colour key + alpha blit (graphic/sdl2_fast_alpha.h, sdl3_fast_alpha.h) and
`ROCKBOT_NO_TEXT_CACHE=1` the cache of rendered strings, so each can be compared with the plain SDL way. Differences of one level per
channel are expected for the alpha blit (5-bit/8-bit rounding); the text cache must give identical pictures.
