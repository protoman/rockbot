/* Host test: no module may release a sprite handle from an earlier sprite
 * engine generation (report 2026-12-03: after leaving DYNAMITE through the
 * menu, APE's enemies showed as energy tanks and save points).
 *
 * SPR_end/SPR_initEx hand the same slots out again. objects_reset() released
 * the previous stage's DOOR slices after enemies_reset() had already spawned
 * into those slots: the enemies lost their sprites to the objects spawned next
 * and then moved the objects' sprites around.
 *
 * Runs the REAL src/object.c. Run: tools/run_host_tests.sh
 */
#include <genesis.h>
#include <stdio.h>
#include <string.h>

#include "stage_data.h"
#include "object.h"
#include "player.h"
#include "stage.h"
#include "resources.h"

extern void host_terrain_fill(u8 value);
extern void host_obj_door_set(u8 i, u8 started, u8 door_open);

/* Stage 13 map 0, the DR. DESTRIN room: "Door [Size4]" 16x64 at (2864,112). */
#define DOOR_X 2864
#define DOOR_Y 112
#define DOOR_W 16
#define DOOR_H 64

/* DESTRIN SHIP box (EnemyDef: box_l 0, box_t 0, box_w 44, box_h 48) sitting on
 * the row it inherits from the tank (y = 83). */
#define SHIP_X 2856
#define SHIP_Y 83
#define SHIP_W 44
#define SHIP_H 48

static ObjectDef defs[2];
static ObjectSpawn spawns[2];
static StageBgInfo bg_info[1];
static StageDef stage;

static u8 failures;

static void build_stage(void)
{
    memset(defs, 0, sizeof defs);
    defs[0].spr = &object_door_4_sprite;
    defs[0].type = 30;                 /* OBJ boss door */
    defs[0].frames = 1;
    defs[0].frame_t = 1;
    defs[0].w = DOOR_W;
    defs[0].h = DOOR_H;

    spawns[0].def = 0;
    spawns[0].map = 0;
    spawns[0].x = DOOR_X;
    spawns[0].y = DOOR_Y;

    memset(&stage, 0, sizeof stage);
    stage.map_count = 1;
    stage.map_w = 200;
    stage.map_h = 14;
    stage.tile = 16;
    stage.terrain = NULL;
    stage.object_defs = defs;
    stage.object_def_count = 1;
    stage.object_spawns = spawns;
    stage.object_spawn_count = 1;
    stage.bg_info = bg_info;
    stage_def = &stage;
    stage_current_map = 0;
    camera.x = 0;
    camera.y = 0;
    player.x = 8;
    player.y = 96;
    player.hp = 28;
}

extern u32 host_sprite_releases;

int main(void)
{
    host_terrain_fill(TERRAIN_UNBLOCKED);
    build_stage();
    objects_reset();             /* stage 1: the door allocates its slices */
    spr_gen++;                   /* leave stage: the sprite pool is rebuilt */
    host_sprite_releases = 0;
    objects_reset();             /* stage 2 */
    if (host_sprite_releases) {
        printf("  FAIL  %u stale sprite handle(s) released into the new pool\n",
               (unsigned)host_sprite_releases);
        return 1;
    }
    objects_reset();             /* same pool: the slices ARE released */
    if (!host_sprite_releases) {
        printf("  FAIL  door slices leaked within one pool generation\n");
        return 1;
    }
    printf("  ok    only current-generation sprites are released\n");
    return 0;
}
