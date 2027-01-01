#include <rp6502.h>
#include <stdlib.h>
#include "compounds.h"
#include "enemies.h"
#include "game.h"
#include "hostages.h"
#include "level.h"
#include "player.h"
#include "projectiles.h"
#include "sfx.h"
#include "sprites.h"
#include "xram.h"

typedef struct
{
    bool active;
    int32_t x, y; /* subpixels */
    int16_t vx, vy;
    uint8_t age;
    uint8_t kind; /* enemy fire only: EB_* */
} shot_t;

typedef struct
{
    bool active;
    int16_t x, y; /* world, top left */
    uint8_t frame, timer;
} boom_t;

uint8_t mg_life;
static shot_t bullets[SPR_BULLET_COUNT];
static shot_t bombs_out[SPR_BOMB_COUNT];
static shot_t ebullets[SPR_EBULLET_COUNT];
static boom_t booms[SPR_EXPLOSION_COUNT];
static boom_t pops[SPR_SMALLEXP_COUNT];

void projectiles_init(void)
{
    for (uint8_t i = 0; i < SPR_BULLET_COUNT; i++) bullets[i].active = false;
    for (uint8_t i = 0; i < SPR_BOMB_COUNT; i++) bombs_out[i].active = false;
    for (uint8_t i = 0; i < SPR_EBULLET_COUNT; i++) ebullets[i].active = false;
    for (uint8_t i = 0; i < SPR_EXPLOSION_COUNT; i++) booms[i].active = false;
    for (uint8_t i = 0; i < SPR_SMALLEXP_COUNT; i++) pops[i].active = false;
}

static bool spawn(shot_t *pool, uint8_t n, int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    for (uint8_t i = 0; i < n; i++) {
        if (!pool[i].active) {
            pool[i].active = true;
            pool[i].x = TO_SUB(x);
            pool[i].y = TO_SUB(y);
            pool[i].vx = vx;
            pool[i].vy = vy;
            pool[i].age = 0;
            return true;
        }
    }
    return false;
}

bool bullet_spawn(int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    return spawn(bullets, SPR_BULLET_COUNT, x, y, vx, vy);
}

#define BOMB_SPEED TO_SUB(3)
#define BOMB_DEEP_Y (GROUND_LINE - 6)     /* where a deep bomb bursts: tank depth */
#define BOMB_SHALLOW_Y (GROUND_LINE - 22) /* where a low one does: 16 px short */

bool bomb_in_air(void)
{
    for (uint8_t i = 0; i < SPR_BOMB_COUNT; i++)
        if (bombs_out[i].active)
            return true;
    return false;
}

void bomb_spawn(int16_t x, int16_t y, bool deep)
{
    /* vx holds the row where it bursts. */
    spawn(bombs_out, 1, x, y, deep ? BOMB_DEEP_Y : BOMB_SHALLOW_Y, BOMB_SPEED);
}

static void ebullet_aged(int16_t x, int16_t y, int16_t vx, int16_t vy, uint8_t kind, uint8_t age)
{
    for (uint8_t i = 0; i < SPR_EBULLET_COUNT; i++) {
        if (!ebullets[i].active) {
            spawn(&ebullets[i], 1, x, y, vx, vy);
            ebullets[i].kind = kind;
            ebullets[i].age = age;
            return;
        }
    }
}

void ebullet_spawn(int16_t x, int16_t y, int16_t vx, int16_t vy, uint8_t kind)
{
    ebullet_aged(x, y, vx, vy, kind, 0);
}

void burst_spawn(int16_t x, int16_t y, int16_t vx, int16_t vy, uint8_t frames)
{
    ebullet_aged(x, y, vx, vy, EB_BURST, 255 - frames); /* it goes off at 255 */
}

uint8_t ebullets_of(uint8_t kind)
{
    uint8_t n = 0;
    for (uint8_t i = 0; i < SPR_EBULLET_COUNT; i++)
        n += ebullets[i].active && ebullets[i].kind == kind;
    return n;
}

static void boom(boom_t *pool, uint8_t n, int16_t x, int16_t y)
{
    uint8_t oldest = 0;
    for (uint8_t i = 0; i < n; i++) {
        if (!pool[i].active) {
            oldest = i;
            break;
        }
        if (pool[i].frame > pool[oldest].frame)
            oldest = i;
    }
    pool[oldest].active = true;
    pool[oldest].x = x;
    pool[oldest].y = y;
    pool[oldest].frame = 0;
    pool[oldest].timer = 0;
}

void explosion_spawn(int16_t cx, int16_t cy, bool big)
{
    if (big) {
        boom(booms, SPR_EXPLOSION_COUNT, cx - 16, cy - 20);
        sfx_enemy(SFX_BIG_EXPLODE, SFX_PRI_DESTROY);
    } else {
        small_explosion_spawn(cx, cy);
        sfx_enemy(SFX_EXPLODE, SFX_PRI_DESTROY);
    }
}

void small_explosion_spawn(int16_t cx, int16_t cy)
{
    boom(pops, SPR_SMALLEXP_COUNT, cx - 8, cy - 8);
}

/* A cannon shot can bring down a rocket. */
static bool rocket_shot(int16_t x, int16_t y)
{
    for (uint8_t i = 0; i < SPR_EBULLET_COUNT; i++) {
        shot_t *b = &ebullets[i];
        if (b->active && b->kind == EB_ROCKET && abs(FROM_SUB(b->x) - x) < 7 && abs(FROM_SUB(b->y) - y) < 7) {
            b->active = false;
            add_score(50);
            return true;
        }
    }
    return false;
}

static int16_t clamp_speed(int16_t v)
{
    return v > ROCKET_MAX ? ROCKET_MAX : (v < -ROCKET_MAX ? -ROCKET_MAX : v);
}

void projectiles_update(void)
{
    int16_t cam = FROM_SUB(camera_x);

    for (uint8_t i = 0; i < SPR_BULLET_COUNT; i++) {
        shot_t *b = &bullets[i];
        if (!b->active)
            continue;
        b->x += b->vx;
        b->y += b->vy;
        int16_t x = FROM_SUB(b->x) + 4, y = FROM_SUB(b->y) + 2;
        if (x < cam - 8 || x > cam + SCREEN_W + 8 || y < CEILING_Y || ++b->age > 70) {
            b->active = false;
            continue;
        }
        if (y >= GROUND_LINE) {
            b->active = false;
            small_explosion_spawn(x, GROUND_LINE - 2);
            continue;
        }
        /* The cannon passes over tanks: only bombs hurt them. */
        if (compounds_check_hit(x, y, false) || enemies_check_hit(x, y) || rocket_shot(x, y) ||
            hostages_check_hit(x, y)) {
            b->active = false;
            small_explosion_spawn(x, y);
        }
    }

    for (uint8_t i = 0; i < SPR_BOMB_COUNT; i++) {
        shot_t *b = &bombs_out[i];
        if (!b->active)
            continue;
        b->y += b->vy;
        int16_t x = FROM_SUB(b->x) + 4, y = FROM_SUB(b->y) + 7;
        if (enemies_bomb_falling(x, y)) {
            b->active = false;
            sfx_enemy(SFX_EXPLODE, SFX_PRI_DESTROY);
            continue;
        }
        if (y >= b->vx) {
            b->active = false;
            small_explosion_spawn(x, b->vx);
            sfx_enemy(SFX_EXPLODE, SFX_PRI_DESTROY);
            compounds_check_hit(x, b->vx, true);
            enemies_bomb(x, b->vx == BOMB_DEEP_Y);
        }
    }

    for (uint8_t i = 0; i < SPR_EBULLET_COUNT; i++) {
        shot_t *b = &ebullets[i];
        if (!b->active)
            continue;
        b->x += b->vx;
        b->y += b->vy;
        if (b->age < 255)
            b->age++;
        if (b->kind == EB_FLAK) {
            b->vy += FLAK_GRAVITY;
        } else if (b->kind == EB_BOMB) {
            b->vy += JET_BOMB_GRAVITY;
        } else if (b->kind == EB_MG && b->age > mg_life) {
            b->active = false;
            continue;
        } else if (b->kind == EB_BURST && b->age == 255) {
            int16_t x = FROM_SUB(b->x) + 4, y = FROM_SUB(b->y) + 2;
            b->active = false;
            explosion_spawn(x, y, false);
            if (player_alive() && abs(x - chopper_cx()) < BURST_X &&
                abs(y - (FROM_SUB(chopper_y) + CHOPPER_H / 2)) < BURST_Y)
                player_kill();
            continue;
        } else if (b->kind == EB_ROCKET) {
            /* x, y are its middle. It steers for the chopper's middle for
             * a moment, then flies on as it is pointing, and burns out. */
            if (b->age > ROCKET_LIFE) {
                b->active = false;
                small_explosion_spawn(FROM_SUB(b->x), FROM_SUB(b->y));
                continue;
            }
            if (b->age < ROCKET_HOME && player_alive()) {
                int16_t dx = chopper_cx() - FROM_SUB(b->x);
                int16_t dy = FROM_SUB(chopper_y) + CHOPPER_H / 2 - FROM_SUB(b->y);
                b->vx = clamp_speed(b->vx + (dx > 0 ? ROCKET_TURN : -ROCKET_TURN));
                b->vy = clamp_speed(b->vy + (dy > 0 ? ROCKET_TURN : -ROCKET_TURN));
            }
        }
        bool middle = b->kind == EB_ROCKET;
        int16_t x = FROM_SUB(b->x) + (middle ? 0 : 4);
        int16_t y = FROM_SUB(b->y) + (middle ? 0 : (b->kind == EB_BOMB ? 6 : 2));
        if (x < cam - 32 || x > cam + SCREEN_W + 32 || y < HUD_H - 8) {
            b->active = false;
            continue;
        }
        if (y >= GROUND_LINE) {
            b->active = false;
            small_explosion_spawn(x, GROUND_LINE - 4);
            if (b->kind == EB_BOMB) {
                /* A jet's bomb bursts: a chopper on or near the ground
                 * close by goes with it. */
                explosion_spawn(x, GROUND_LINE - 8, true);
                if (player_alive() && abs(x - chopper_cx()) < JET_BOMB_BLAST &&
                    chopper_y >= GROUND_Y_SUB - TO_SUB(12))
                    player_kill();
            }
            continue;
        }
        /* Hit boxes around the chopper's middle: a shell 12 across and 8 up
         * or down, the jet's bomb or shot 10 each way. */
        bool flak = b->kind == EB_FLAK;
        if (player_alive() && abs(x - chopper_cx()) < (flak ? 12 : 10) &&
            abs(y - (FROM_SUB(chopper_y) + CHOPPER_H / 2)) < (flak ? 8 : 10)) {
            b->active = false;
            explosion_spawn(x, y, b->kind == EB_BOMB || b->kind == EB_ROCKET);
            player_kill();
            continue;
        }
        /* A shell coming back down, near the ground, can land on a hostage. */
        if (b->kind == EB_FLAK && b->vy > 0 && y > GROUND_LINE - 20 && hostages_check_hit(x, HOSTAGE_Y + 8)) {
            b->active = false;
            continue;
        }
    }

    for (uint8_t i = 0; i < SPR_EXPLOSION_COUNT; i++) {
        boom_t *e = &booms[i];
        if (e->active && ++e->timer >= 4) {
            e->timer = 0;
            if (++e->frame >= EXPLOSION_FRAMES)
                e->active = false;
        }
    }
    for (uint8_t i = 0; i < SPR_SMALLEXP_COUNT; i++) {
        boom_t *e = &pops[i];
        if (e->active && ++e->timer >= 3) {
            e->timer = 0;
            if (++e->frame >= SMALLEXPLOSION_FRAMES)
                e->active = false;
        }
    }
}

void projectiles_render(void)
{
    int16_t cam = FROM_SUB(camera_x);
    for (uint8_t i = 0; i < SPR_BULLET_COUNT; i++) {
        shot_t *b = &bullets[i];
        if (b->active)
            spr_place(SPR_BULLET_START + i,
                      XRAM_IMG_BULLET + (b->vy > 0 ? 2 : (b->vy < 0 ? 3 : 0)) * BULLET_FRAME_BYTES, PAL_FX, WH(8, 4), b->vx < 0 ? OPT4_FLIP : OPT4,
                      FROM_SUB(b->x) - cam, FROM_SUB(b->y));
        else
            spr_hide(SPR_BULLET_START + i);
    }
    for (uint8_t i = 0; i < SPR_BOMB_COUNT; i++) {
        shot_t *b = &bombs_out[i];
        if (b->active)
            spr_place(SPR_BOMB_START + i, XRAM_IMG_BOMB + ((frame_count >> 2) & 1) * BOMB_FRAME_BYTES, PAL_FX,
                      WH(8, 8), OPT4, FROM_SUB(b->x) - cam, FROM_SUB(b->y));
        else
            spr_hide(SPR_BOMB_START + i);
    }
    for (uint8_t i = 0; i < SPR_EBULLET_COUNT; i++) {
        shot_t *b = &ebullets[i];
        if (b->active && b->kind == EB_ROCKET) {
            /* The sheet points left, then 22.5 degrees at a time up to
             * straight up; flipped for the rest. */
            int16_t ax = abs(b->vx), ay = abs(b->vy);
            uint8_t f = ay * 5 < ax ? 0 : (ay * 3 < ax * 2 ? 1 : (ay * 2 < ax * 3 ? 2 : (ay < ax * 5 ? 3 : 4)));
            uint8_t opt = OPT4 | (b->vx > 0 ? MODE5_HFLIP : 0) | (b->vy > 0 ? MODE5_VFLIP : 0);
            spr_place(SPR_EBULLET_START + i, (level_theme == THEME_RAIL ? XRAM_IMG_RAILROCKET : XRAM_IMG_ROCKET) + f * ROCKET_FRAME_BYTES, PAL_TURRET,
                      WH(ROCKET_W, ROCKET_H), opt, FROM_SUB(b->x) - ROCKET_W / 2 - cam,
                      FROM_SUB(b->y) - ROCKET_H / 2);
        } else if (b->active && b->kind == EB_BOMB)
            spr_place(SPR_EBULLET_START + i, XRAM_IMG_BOMB + ((frame_count >> 2) & 1) * BOMB_FRAME_BYTES, PAL_FX,
                      WH(8, 8), OPT4, FROM_SUB(b->x) - cam, FROM_SUB(b->y));
        else if (b->active)
            spr_place(SPR_EBULLET_START + i, XRAM_IMG_BULLET + BULLET_FRAME_BYTES, PAL_FX, WH(8, 4), OPT4,
                      FROM_SUB(b->x) - cam, FROM_SUB(b->y));
        else
            spr_hide(SPR_EBULLET_START + i);
    }
    for (uint8_t i = 0; i < SPR_EXPLOSION_COUNT; i++) {
        boom_t *e = &booms[i];
        if (e->active)
            spr_place(SPR_EXPLOSION_START + i, XRAM_IMG_EXPLOSION + (uint16_t)e->frame * EXPLOSION_FRAME_BYTES,
                      PAL_FX, WH(32, 32), OPT4, e->x - cam, e->y);
        else
            spr_hide(SPR_EXPLOSION_START + i);
    }
    for (uint8_t i = 0; i < SPR_SMALLEXP_COUNT; i++) {
        boom_t *e = &pops[i];
        if (e->active)
            spr_place(SPR_SMALLEXP_START + i, XRAM_IMG_SMALLEXPLOSION + (uint16_t)e->frame * SMALLEXPLOSION_FRAME_BYTES,
                      PAL_FX, WH(16, 16), OPT4, e->x - cam, e->y);
        else
            spr_hide(SPR_SMALLEXP_START + i);
    }
}
