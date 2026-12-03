/* Host soak test (report 2026-12-03: "left the game running without moving in
 * the DYNAMITE stage and the game crashed"). Runs the REAL enemy/eshot/effects
 * code over the stage data with the player standing still at many spots, under
 * ASan/UBSan, with a model sprite engine that aborts on a stale or double
 * release and counts the live sprites.
 */
#include <genesis.h>
#include <stdio.h>
#include <string.h>
#include "stage_data.h"
#include "enemy.h"
#include "eshot.h"
#include "effects.h"
#include "explosion.h"
#include "object.h"
#include "player.h"
#include "stage.h"

extern const StageDef stage6_def;

Player player;
Vect2D_s16 camera;
const StageDef *stage_def = &stage6_def;
u8 stage_current_map;
u16 spr_gen = 1;

/* ---- model sprite engine: 80 hardware sprites ------------------------- */
#define POOL 80
static Sprite pool[POOL];
static bool used[POOL];
static int live_peak, live, add_failed;
static AnimationFrame frame0 = { 6 };
static AnimationFrame *frames8[8] = { &frame0, &frame0, &frame0, &frame0,
                                      &frame0, &frame0, &frame0, &frame0 };
static Animation anim8 = { 8, frames8 };

static void check(const Sprite *s, const char *what)
{
    if (s < pool || s >= pool + POOL || !used[s - pool]) {
        printf("  FAIL  %s on a sprite that is not allocated\n", what);
        fflush(stdout);
        abort();
    }
}
Sprite *SPR_addSprite(const SpriteDefinition *def, s16 x, s16 y, u16 attr)
{
    (void)attr;
    for (int i = 0; i < POOL; i++) {
        if (used[i]) continue;
        used[i] = true;
        pool[i] = (Sprite){ .definition = def, .animation = &anim8, .x = x, .y = y };
        if (++live > live_peak) live_peak = live;
        return &pool[i];
    }
    add_failed++;
    return NULL;
}
Sprite *SPR_addSpriteSafe(const SpriteDefinition *def, s16 x, s16 y, u16 attr)
{ return SPR_addSprite(def, x, y, attr); }
void SPR_releaseSprite(Sprite *s) { check(s, "release"); used[s - pool] = false; live--; }
void SPR_setPosition(Sprite *s, s16 x, s16 y) { check(s, "move"); s->x = x; s->y = y; }
void SPR_setVisibility(Sprite *s, u16 v) { check(s, "visibility"); s->vis = v; }
void SPR_setHFlip(Sprite *s, bool f) { check(s, "flip"); (void)f; }
void SPR_setAutoAnimation(Sprite *s, bool on) { check(s, "auto-anim"); (void)on; }
void SPR_setAnimationLoop(Sprite *s, bool on) { check(s, "loop"); (void)on; }
void SPR_setFrame(Sprite *s, s16 f) { check(s, "frame"); s->frameInd = f; }
void spr_set_frame(Sprite *s, s16 f) { if (s) SPR_setFrame(s, f); }
void spr_set_anim(Sprite *s, s16 a) { if (s) { check(s, "anim"); s->animInd = a; } }

/* ---- the rest of the game, inert -------------------------------------- */
u16 sdk_random(void)
{
    static u32 x = 12345;
    x = x * 1103515245u + 12345u;
    return (u16)(x >> 16);
}
u16 stage_terrain_at(u8 map, s16 tx, s16 ty)
{
    if (tx < 0 || tx >= stage_def->map_w) return TERRAIN_SOLID;
    if (ty < 0 || ty >= stage_def->map_h) return TERRAIN_UNBLOCKED;
    return stage_def->terrain[(map * stage_def->map_h + ty) * stage_def->map_w + tx];
}
void stage_room_span(s16 x, s16 *lo, s16 *hi) { (void)x; *lo = -1; *hi = stage_def->map_w; }  /* tile columns */
void player_get_box(s16 *l, s16 *t, s16 *r, s16 *b)
{ *l = player.x; *t = player.y; *r = (s16)(player.x + 16); *b = (s16)(player.y + 24); }
void player_take_damage(u8 d) { (void)d; }
void player_block_jump(u16 f) { (void)f; }
void player_freeze(void) {}
bool player_freeze_active(void) { return FALSE; }
bool player_is_shielding(void) { return FALSE; }
bool shots_circle_absorb(void) { return FALSE; }
u32 host_spr_calls, host_terrain_calls;
void SPR_update(void) {}
void SYS_doVBlankProcess(void) {}
void VDP_setReg(u16 r, u8 v) { (void)r; (void)v; }
void VDP_drawText(const char *s, u16 x, u16 y) { (void)s; (void)x; (void)y; }
void dialog_show_armor(u8 kind) { (void)kind; }
void player_add_armor(u8 kind) { (void)kind; }
void player_add_life(void) {}
void player_add_special_tank(void) {}
void player_add_tank(bool hp) { (void)hp; }
void player_crush(void) {}
u16 player_pad(void) { return 0; }
void player_set_checkpoint(s16 x, s16 y) { (void)x; (void)y; }
void player_use_weapon_ammo(void) {}
u8 player_weapon(void) { return 0; }
u8 player_weapon_ammo(void) { return 0; }
void stage_horizontal_screen_move(s16 d) { (void)d; }
void stage_teleport_boss(u8 m, u8 x, u8 y) { (void)m; (void)x; (void)y; }
void sfx_play(u8 id) { (void)id; }

#define FRAMES 72000          /* 20 minutes at 60 fps */

int main(void)
{
    int spots = 0, worst_enemies = 0, worst_sprites = 0;
    for (u8 map = 0; map < stage_def->map_count; map++) {
        for (s16 px = 40; px < stage_def->map_w * 16; px += 160) {
            /* stand on the first floor found from the top */
            s16 ty = 1;
            while (ty < 13 && !(stage_terrain_at(map, px >> 4, ty) == TERRAIN_SOLID &&
                                stage_terrain_at(map, px >> 4, ty - 1) == TERRAIN_UNBLOCKED))
                ty++;
            if (ty >= 13) continue;
            stage_current_map = map;
            player.x = px;
            player.y = (s16)(ty * 16 - 24);
            camera.x = (s16)(px - 152);
            if (camera.x < 0) camera.x = 0;
            if (camera.x > stage_def->map_w * 16 - 320) camera.x = (s16)(stage_def->map_w * 16 - 320);
            eshots_reset();
            explosion_reset();
            effects_reset();
            enemies_reset();
            objects_reset();
            live_peak = live;
            printf("  map %u x %4d ...", map, px);
            fflush(stdout);
            for (long f = 0; f < FRAMES; f++) {
                enemies_update();
                eshots_update();
                explosion_update();
                effects_update();
                objects_update();
            }
            printf(" enemies %2u sprites %2d (peak %2d)\n", enemies_live(), live, live_peak);
            if (enemies_live() > worst_enemies) worst_enemies = enemies_live();
            if (live_peak > worst_sprites) worst_sprites = live_peak;
            spots++;
        }
    }
    printf("  %d spots, worst %d live enemies, %d sprites, %d failed adds\n",
           spots, worst_enemies, worst_sprites, add_failed);
    return 0;
}
