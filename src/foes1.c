/* Level 1, the tundra: tanks, the mine balloon and jets. The rules are the
 * original game's: see docs/ORIGINAL_GAMEPLAY.md. */

#include <rp6502.h>
#include <stdlib.h>
#include "compounds.h"
#include "foes.h"
#include "hostages.h"
#include "hud.h"
#include "level.h"
#include "player.h"
#include "projectiles.h"
#include "sfx.h"
#include "sprites.h"
#include "weather.h"
#include "xram.h"

/* An overlay: see overlay.ld and foes.h. */
#pragma clang section text=".ovl1.text" rodata=".ovl1.rodata"

/* --- Tanks ---------------------------------------------------------------- */
#define TANK_SPEED ONE_PIXEL  /* chasing, or driving back into its zone */
#define TANK_PATROL_SPEED 8   /* subpixels per frame */
#define TANK_FIRE_RANGE 120   /* px: it only fires at a chopper this close */
#define TANK_SHELLS 3         /* in the air at once (2 in the original) */
#define TANK_RELOAD_MIN 24    /* frames (30-59 in the original) */
#define TANK_RELOAD_SPREAD 24

/* Shell launches in subpixels, from straight up down to 20 degrees, all at
 * the same speed: the steepest climbs about 110 px (v * v / (2 *
 * FLAK_GRAVITY) subpixels). (The original's five were faster and climbed
 * 144 px, too high for this game's sky.) */
static const int8_t aim_vx[AIMS] = {0, 15, 29, 42, 54, 64, 73, 79};
static const int8_t aim_vy[AIMS] = {-84, -83, -79, -73, -64, -54, -42, -29};

/* From the pivot to the mouth, px, by step. */
static const uint8_t tank_mouth_x[AIMS] = {0, 2, 5, 7, 9, 11, 12, 13};
static const uint8_t tank_mouth_y[AIMS] = {14, 14, 13, 12, 11, 9, 7, 5};
/* Where a shell from each launch comes back down to a landed chopper's
 * middle: px from the pivot, and frames. From aim_vx, aim_vy, tank_mouth_*
 * and FLAK_GRAVITY: change them together. */
static const uint8_t tank_lands[AIMS] = {0, 84, 155, 209, 238, 243, 222, 176};
static const uint8_t tank_flight[AIMS] = {88, 87, 83, 77, 68, 58, 46, 33};

#define TANK_PIVOT_Y (TANK_Y + 8)

/* --- Balloon -------------------------------------------------------------- */
#define BALLOON_TRIGGER 24    /* hostages out of the prisons (16 in the original) */
#define BALLOON_OFFSCREEN 128 /* px off screen it appears (64 in the original) */
#define BALLOON_BACKOFF 80    /* px it backs off west from the border before coming back */
#define BALLOON_RESPAWN 300
#define BALLOON_START 60      /* px above landed height, its middle */
#define BALLOON_FLOOR 32      /* lowest it comes, px above landed height */
#define BALLOON_SPEED_X ONE_PIXEL
#define BALLOON_SPEED_Y 8

typedef struct
{
    bool active, falling;
    int32_t x, y; /* subpixels: left edge, and its middle */
    int16_t vy;
    int8_t dir;   /* which way it is pushing: the sprite faces that way */
    bool retreat; /* backing off from the border */
    uint16_t respawn;
} balloon_t;

static balloon_t balloon;

#include "jet.h"

ENTRY void foes1_init(vehicle_t *v)
{
    static const vehicle_t tank = {
        .w = TANK_W, .h = TANK_H, .y = TANK_Y,
        .speed = TANK_SPEED, .patrol = TANK_PATROL_SPEED, .post = 0, .points = 200,
        .pivot_l = TANK_W / 2, .pivot_r = TANK_W / 2, .pivot_y = TANK_PIVOT_Y,
        .anim = 3, .pal = PAL_TANK, .img = XRAM_IMG_TANK, .frame_bytes = TANK_FRAME_BYTES,
        .gun_w = TANKGUN_W, .gun_img = XRAM_IMG_TANKGUN, .gun_bytes = TANKGUN_FRAME_BYTES,
        .from_west = "TANK COMING FROM THE WEST!", .from_east = "TANK COMING FROM THE EAST!",
    };
    *v = tank;
    balloon.active = false;
    balloon.respawn = 0;
    jet_init();
}

#define AIM_TURN 6 /* frames the gun usually takes to get there, and to fire */

/* Work out where a tank should point: fly a shell from each launch until
 * it climbs to the chopper's height, and take the one that gets there
 * closest to where the chopper will be by then (going the way it is going,
 * wind and all). One launch a frame, or it would be too slow. If none can
 * climb that high, the steepest; it falls short. A chopper on the ground
 * gets one lobbed onto it, which takes over a second to come down. */
ENTRY void foes1_aim(tank_t *t, int16_t ccx)
{
    uint8_t a = t->try_aim;
    int16_t ox = pivot_x(t);
    int8_t side = ccx >= ox ? 1 : -1;
    /* Everything in subpixels from the pivot, small enough for 16 bits:
     * the target starts where the chopper's middle is and moves as it does. */
    int16_t tx = (ccx - ox) * ONE_PIXEL;
    int16_t ty = (int16_t)(chopper_y - TO_SUB(TANK_PIVOT_Y)) + TO_SUB(CHOPPER_H / 2);
    int8_t cvx = (int8_t)(chopper_vel_x + (chopper_is_landed ? 0 : wind));
    int8_t cvy = (int8_t)(chopper_vel_y + (chopper_is_landed ? 0 : lift));
    int16_t x = side * tank_mouth_x[a] * ONE_PIXEL, y = -(int16_t)tank_mouth_y[a] * ONE_PIXEL;
    int16_t vx = side * aim_vx[a], vy = aim_vy[a];
    /* The shot is some frames off: the rest of the launches to try, and the
     * gun to turn. By then both will have moved. */
    int8_t closing = cvx;
    if (t->moving)
        closing -= zone[t->base][t->slot].dir * TANK_SPEED;
    tx += closing * (AIMS - a + AIM_TURN);
    if (a == 0) {
        t->try_best = side;
        t->try_err = 0x7FFF;
    }
    if (y <= ty) {
        /* The chopper is down lower than the gun's mouth: drop one on it. */
        int16_t err = abs(side * tank_lands[a] * ONE_PIXEL - (tx + cvx * tank_flight[a]));
        if (err < t->try_err) {
            t->try_err = err;
            t->try_best = side * (int8_t)a;
        }
        vy = 0;
    }
    while (vy < 0) { /* until it tops out */
        x += vx;
        y += vy;
        vy += FLAK_GRAVITY;
        tx += cvx;
        ty += cvy;
        if (y <= ty) {
            int16_t err = abs(x - tx);
            if (err < t->try_err) {
                t->try_err = err;
                t->try_best = side * (int8_t)a;
            }
            break;
        }
    }
    if (++t->try_aim == AIMS) {
        t->try_aim = 0;
        t->want = t->try_best;
    }
}

static void tank_fire(tank_t *t)
{
    int8_t side = t->gun < 0 ? -1 : 1;
    uint8_t a = (uint8_t)abs(t->gun);
    ebullet_spawn(pivot_x(t) + side * tank_mouth_x[a] - 4, TANK_PIVOT_Y - tank_mouth_y[a] - 2,
                  side * aim_vx[a] + (int16_t)(rng_next() % 3) - 1 /* not quite dead on */, aim_vy[a], EB_FLAK);
    sfx_enemy(SFX_TANK_FIRE, SFX_PRI_FIRE);
}

ENTRY void foes1_fire(tank_t *t, bool view, bool chasing, int16_t to_chopper, int16_t ccx)
{
    (void)ccx;
    if (t->cooldown) {
        t->cooldown--;
    } else if (chasing && view && t->gun == t->want && abs(to_chopper) < TANK_FIRE_RANGE &&
               rng_range8(0, 99) < TANK_FIRE_CHANCE && ebullets_of(EB_FLAK) < TANK_SHELLS) {
        tank_fire(t);
        t->cooldown = TANK_RELOAD_MIN + rng_range8(0, TANK_RELOAD_SPREAD);
    }
}

/* --- The balloon ---------------------------------------------------------- */

static void update_balloon(int16_t ccx, int16_t ccy)
{
    balloon_t *b = &balloon;
    int32_t floor_y = GROUND_Y_SUB - TO_SUB(BALLOON_FLOOR);
    if (!b->active) {
        if (b->respawn) {
            b->respawn--;
            return;
        }
        if (compounds_freed() < BALLOON_TRIGGER)
            return;
        /* 64 px off screen, left or right, never east of the safety line. */
        int16_t cam = FROM_SUB(camera_x);
        int16_t left = cam - BALLOON_OFFSCREEN - BALLOON_W, right = cam + SCREEN_W + BALLOON_OFFSCREEN;
        int16_t x;
        if (rng_coin())
            x = right < SAFE_LINE ? right : left;
        else
            x = left > 0 ? left : right;
        if (x < 0 || x >= SAFE_LINE)
            return;
        b->active = true;
        b->falling = false;
        b->x = TO_SUB(x);
        b->y = GROUND_Y_SUB - TO_SUB(BALLOON_START);
        b->dir = x < ccx ? 1 : -1;
        b->retreat = false;
        return;
    }

    int16_t bx = FROM_SUB(b->x) + BALLOON_W / 2;
    if (b->falling) {
        b->vy += 2;
        b->y += b->vy;
        if (FROM_SUB(b->y) + BALLOON_H / 2 >= GROUND_LINE) {
            explosion_spawn(bx, GROUND_LINE - 12, true);
            b->active = false;
            b->respawn = BALLOON_RESPAWN;
        }
        return;
    }

    /* After the chopper's middle, but back west of the safety line, and
     * never below its floor. */
    /* At the border it backs well off before coming back, so it patrols
     * along it instead of hanging there. */
    if (bx >= SAFE_LINE - BALLOON_W / 2)
        b->retreat = true;
    else if (bx < SAFE_LINE - BALLOON_BACKOFF)
        b->retreat = false;
    if (b->retreat)
        b->dir = -1;
    else if (abs(bx - ccx) > 2)
        b->dir = bx < ccx ? 1 : -1;
    b->x += b->dir * BALLOON_SPEED_X;
    b->y += FROM_SUB(b->y) < ccy ? BALLOON_SPEED_Y : -BALLOON_SPEED_Y;
    if (b->y > floor_y)
        b->y = floor_y;

    int16_t by = FROM_SUB(b->y);
    if (player_alive() && abs(bx - ccx) < 22 && abs(by - ccy) < 18) {
        explosion_spawn(bx, by, true);
        b->active = false;
        b->respawn = BALLOON_RESPAWN;
        player_kill();
    }
}

static bool balloon_hit(int16_t x, int16_t y)
{
    balloon_t *b = &balloon;
    if (!b->active || b->falling)
        return false;
    if (abs(x - (FROM_SUB(b->x) + BALLOON_W / 2)) >= 14 || abs(y - FROM_SUB(b->y)) >= 18)
        return false;
    b->falling = true;
    b->vy = ONE_PIXEL;
    add_score(150);
    small_explosion_spawn(x, y);
    sfx_enemy(SFX_EXPLODE, SFX_PRI_DESTROY);
    return true;
}

/* --------------------------------------------------------------------------- */

ENTRY void foes1_update(int16_t ccx, int16_t ccy, bool safe)
{
    update_balloon(ccx, ccy);
    update_jet(ccx, safe);
}

ENTRY void foes1_bomb(int16_t x)
{
    (void)x;
}

ENTRY bool foes1_bomb_falling(int16_t x, int16_t y)
{
    (void)x;
    (void)y;
    return false;
}

ENTRY bool foes1_hit(int16_t x, int16_t y)
{
    return balloon_hit(x, y) || jet_hit(x, y);
}

ENTRY bool foes1_seen(int16_t *x, int16_t *height)
{
    if (jet_seen(x, height))
        return true;
    *x = FROM_SUB(balloon.x) + BALLOON_W / 2;
    *height = GROUND_Y - FROM_SUB(balloon.y);
    return balloon.active;
}

ENTRY void foes1_render(int16_t cam)
{
    for (uint8_t i = 0; i < SPR_BALLOON_COUNT; i++) {
        if (i || !balloon.active) {
            spr_hide(SPR_BALLOON_START + i);
            continue;
        }
        uint8_t f = balloon.falling ? 1 : (frame_count >> 2) % 3; /* a dead one's engine stops */
        spr_place(SPR_BALLOON_START, XRAM_IMG_BALLOON + f * BALLOON_FRAME_BYTES, PAL_BALLOON,
                  WH(BALLOON_W, BALLOON_H), balloon.dir > 0 ? OPT4_FLIP : OPT4, FROM_SUB(balloon.x) - cam,
                  FROM_SUB(balloon.y) - BALLOON_H / 2);
    }

    jet_render(cam);
    spr_hide(SPR_JET_START + 1);
}
