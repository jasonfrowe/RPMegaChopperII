#include <rp6502.h>
#include <stdlib.h>
#include "compounds.h"
#include "foes.h"
#include "hud.h"
#include "level.h"
#include "player.h"
#include "projectiles.h"
#include "sfx.h"
#include "sprites.h"
#include "weather.h"
#include "xram.h"

/* What every level's enemies share: the vehicles, whatever they are, the
 * zones they keep to, and the flags. The rest is each level's own: foes.h.
 * Heights "above landed height" are measured up from GROUND_Y. */

/* Call this level's version, which must be the overlay loaded. */
#define FOES(call)                             \
    do {                                       \
        if (level_theme == THEME_TUNDRA)       \
            foes1_##call;                      \
        else if (level_theme == THEME_BOREAL)  \
            foes2_##call;                      \
        else if (level_theme == THEME_STRAIT)  \
            foes3_##call;                      \
        else                                   \
            foes4_##call;                      \
    } while (0)

#define FOES_RETURN(call)                      \
    do {                                       \
        if (level_theme == THEME_TUNDRA)       \
            return foes1_##call;               \
        if (level_theme == THEME_BOREAL)       \
            return foes2_##call;               \
        if (level_theme == THEME_STRAIT)       \
            return foes3_##call;               \
        return foes4_##call;                   \
    } while (0)

vehicle_t veh;
tank_t tanks[TANKS_ACTIVE];
zone_tank_t zone[NUM_COMPOUNDS][TANKS_PER_BASE];
bool opened[NUM_COMPOUNDS];
static uint16_t roll_timer[NUM_COMPOUNDS];
#define GLIDE_SLOW 24  /* subpixels a frame: slower than this it is lining up, not going by */
#define GLIDE_LEAD 6   /* px ahead of it for each one over that: 96 flat out */
#define GLIDE_RESUME 32 /* TANK_RESUME, for one that glides: it settles, and can be bombed */
int16_t hole_x;

void enemies_init(void)
{
    hole_x = 0;
    FOES(init(&veh));
    for (uint8_t i = 0; i < TANKS_ACTIVE; i++)
        tanks[i].active = false;
    for (uint8_t b = 0; b < NUM_COMPOUNDS; b++) {
        roll_timer[b] = 0;
        opened[b] = false;
        for (uint8_t k = 0; k < TANKS_PER_BASE; k++) {
            zone[b][k].state = T_GARAGE;
            zone[b][k].awake = false;
        }
    }
}

int16_t base_x(uint8_t b)
{
    return DOOR_X(b) + DOOR_W * 8;
}

/* Is world x (an object w wide) at least `margin` px off screen? */
static bool offscreen(int16_t x, int16_t w, int16_t margin)
{
    int16_t sx = screen_x(x);
    return sx < -w - margin || sx > SCREEN_W + margin;
}

int16_t pivot_x(const tank_t *t)
{
    return FROM_SUB(t->x) + (zone[t->base][t->slot].dir > 0 ? veh.pivot_r : veh.pivot_l);
}

/* Turn the gun a step toward where it should point. */
void lay_gun(tank_t *t)
{
    if (t->gun != t->want && frame_count % GUN_LAY == 0)
        t->gun += t->gun < t->want ? 1 : -1;
}

/* Tell a landed chopper of a tank or jeep about to come into view. */
static void warn_landed(tank_t *t, int16_t tx, bool view)
{
    if (view) {
        t->warned = true;
        return;
    }
    if (!chopper_is_landed) {
        t->warned = false;
        return;
    }
    int16_t sx = screen_x(tx);
    int16_t off = sx < 0 ? -sx - veh.w / 2 : sx - (SCREEN_W - veh.w / 2);
    if (t->warned || !player_alive() || !t->moving || off > (int16_t)(veh.speed * TANK_WARN / ONE_PIXEL))
        return;
    t->warned = true;
    if (sx < 0)
        msg_flash(veh.from_west, C_RED, TANK_WARN);
    else
        msg_flash(veh.from_east, C_RED, TANK_WARN);
    sfx_enemy(SFX_WARNING, SFX_PRI_EVENT);
}

static uint8_t nearest_base(int16_t x)
{
    uint8_t best = 0;
    for (uint8_t i = 1; i < NUM_COMPOUNDS; i++)
        if (abs(base_x(i) - x) < abs(base_x(best) - x))
            best = i;
    return best;
}

/* An active tank's zone tank goes back to waiting where it is. */
static void tank_sleep(tank_t *t)
{
    zone_tank_t *z = &zone[t->base][t->slot];
    z->x = FROM_SUB(t->x);
    z->awake = false;
    t->active = false;
}

/* Where prison b rolls a tank out, west or east of it, just out of sight. */
static int16_t spawn_x(uint8_t b, bool west)
{
    int16_t x = (west ? base_x(b) - TANK_SPAWN_DIST : base_x(b) + TANK_SPAWN_DIST) - veh.w / 2;
    if (x < 0)
        x = 0;
    if (x > SAFE_LINE - veh.w - 8)
        x = SAFE_LINE - veh.w - 8; /* never on the home side of the border */
    return x;
}

/* Prisons roll their tanks out of the garage once they have been opened,
 * on a schedule: the first tank comes into view level->first_vehicle[] after the
 * prison is opened, the second TANK_SPAWN_GAP later. They come from just
 * out of sight, on whichever side has none yet, and only from the prison
 * nearest the chopper. A rebuilt tank rolls out the same way. */
static void roll_out(int16_t ccx, bool safe)
{
    for (uint8_t b = 0; b < NUM_COMPOUNDS; b++) {
        if (!opened[b] && compounds[b].breached) {
            opened[b] = true;
            roll_timer[b] = level->first_vehicle[compounds_breached() - 1] - TANK_TRAVEL;
        }
        if (roll_timer[b])
            roll_timer[b]--;
        for (uint8_t k = 0; k < TANKS_PER_BASE; k++) {
            zone_tank_t *z = &zone[b][k];
            if (z->state == T_WRECK && !--z->rebuild)
                z->state = T_GARAGE;
        }
    }
    uint8_t b = nearest_base(ccx);
    if (safe || !opened[b] || roll_timer[b])
        return;
    bool west = false;
    zone_tank_t *z = 0;
    for (uint8_t k = 0; k < TANKS_PER_BASE; k++) {
        zone_tank_t *t = &zone[b][k];
        if (t->state == T_GARAGE) {
            if (!z)
                z = t;
        } else if (t->state == T_OUT && t->x + veh.w / 2 < base_x(b)) {
            west = true;
        }
    }
    if (!z)
        return;
    /* West of the prison if none of its tanks is there yet, else east;
     * and east if the spot in the west is in view. */
    int16_t x = spawn_x(b, !west);
    if (!offscreen(x, veh.w, TANK_OFFSCREEN)) {
        x = spawn_x(b, false);
        if (west || !offscreen(x, veh.w, TANK_OFFSCREEN))
            return;
    }
    z->state = T_OUT;
    z->mode = M_RETURN;
    z->awake = false;
    z->x = x;
    z->dir = x < base_x(b) ? 1 : -1;
    z->patrol = z->dir;
    z->lost = 0;
    roll_timer[b] = TANK_SPAWN_GAP;
}

/* Wake the nearest dormant tanks out in their zones, put far ones to
 * sleep; only ever out of sight, so none pops in or out of view. */
static void wake_and_sleep(int16_t ccx)
{
    for (uint8_t i = 0; i < TANKS_ACTIVE; i++) {
        tank_t *t = &tanks[i];
        int16_t tx = FROM_SUB(t->x);
        if (t->active && abs(tx + veh.w / 2 - ccx) > TANK_RANGE + 64 && offscreen(tx, veh.w, TANK_OFFSCREEN))
            tank_sleep(t);
    }
    for (uint8_t i = 0; i < TANKS_ACTIVE; i++) {
        tank_t *t = &tanks[i];
        if (t->active)
            continue;
        zone_tank_t *best = 0;
        uint8_t bb = 0, bk = 0;
        int16_t bd = TANK_RANGE;
        for (uint8_t b = 0; b < NUM_COMPOUNDS; b++)
            for (uint8_t k = 0; k < TANKS_PER_BASE; k++) {
                zone_tank_t *z = &zone[b][k];
                if (z->state != T_OUT || z->awake)
                    continue;
                int16_t d = abs(z->x + veh.w / 2 - ccx);
                if (d < bd && offscreen(z->x, veh.w, TANK_OFFSCREEN)) {
                    best = z;
                    bd = d;
                    bb = b;
                    bk = k;
                }
            }
        if (!best)
            return;
        best->awake = true;
        t->active = true;
        t->base = bb;
        t->slot = bk;
        t->x = TO_SUB(best->x);
        t->moving = true;
        t->in_view = false;
        t->cooldown = FIRST_SHOT_GROUND; /* set as it comes into view */
        t->anim = 0;
        t->gun = t->want = best->dir * 6;
        t->try_aim = 0;
        t->warned = false;
        t->burst = 0;
        t->vel = 0;
    }
}

/* --- The machine gun of the jeeps and the hovercraft ----------------------- */
#define MG_BURST 3            /* rounds a burst */
#define MG_BURST_GAP 5        /* frames between them */
#define MG_SPEED 64           /* subpixels per frame */
uint8_t mg_reload, mg_chance;

const int8_t launch_vx[2] = {33, 17}, launch_vy[2] = {-23, -36};
const int8_t mouth_dx[2] = {14, 7}, mouth_dy[2] = {-9, -14};
#define MG_RELOAD_SPREAD 40

/* From the pivot to the mouth, px, by step. */
static const uint8_t mg_mouth_x[AIMS] = {0, 3, 5, 7, 9, 11, 12, 12};
static const uint8_t mg_mouth_y[AIMS] = {12, 12, 11, 9, 7, 5, 3, 0};

/* How far the chopper gets, in px, before a round flies `len` px. */
static int16_t mg_lead(int16_t len)
{
    int16_t v = chopper_is_landed ? 0 : chopper_vel_x + wind;
    return v * len / MG_SPEED;
}

/* The gun points where the chopper will be, as near as its 8 angles go. */
void mg_aim(tank_t *t, int16_t ccx)
{
    static const uint8_t slope[AIMS - 1] = {2, 6, 10, 16, 25, 46, 142}; /* sixteenths, between one angle and the next */
    int16_t dx = ccx - pivot_x(t);
    dx += mg_lead(abs(dx));
    int16_t up = veh.pivot_y - (FROM_SUB(chopper_y) + CHOPPER_H / 2);
    uint16_t ax = (uint16_t)abs(dx);
    uint16_t ay = up > 0 ? (uint16_t)up << 4 : 0;
    uint8_t a = AIMS - 1; /* level */
    while (a && ay > ax * slope[AIMS - 1 - a])
        a--;
    t->want = dx < 0 ? -(int8_t)a : (int8_t)a;
}

/* Bursts, at where the chopper
 * will be, but the rounds don't carry far: a chopper well up is out of reach. */
void mg_fire(tank_t *t, bool view, bool chasing, int16_t to_chopper, int16_t ccx)
{
    if (t->burst) {
        if (--t->cooldown)
            return;
        uint8_t a = (uint8_t)abs(t->gun);
        int16_t ox = pivot_x(t) + (t->gun < 0 ? -mg_mouth_x[a] : mg_mouth_x[a]);
        int16_t oy = veh.pivot_y - mg_mouth_y[a];
        int16_t dx = ccx + (int16_t)(rng_next() % 9) - 4 - ox;
        int16_t dy = FROM_SUB(chopper_y) + CHOPPER_H / 2 - oy;
        int16_t ax = abs(dx), ay = abs(dy);
        int16_t len = (ax > ay ? ax + ay / 2 : ay + ax / 2) + 1; /* about the distance */
        dx += mg_lead(len);
        ax = abs(dx);
        len = (ax > ay ? ax + ay / 2 : ay + ax / 2) + 1;
        ebullet_spawn(ox - 4, oy - 2, dx * MG_SPEED / len, dy * MG_SPEED / len, EB_MG);
        sfx_enemy(SFX_VULCAN, SFX_PRI_FIRE);
        if (--t->burst)
            t->cooldown = MG_BURST_GAP;
        else
            t->cooldown = mg_reload + rng_range8(0, MG_RELOAD_SPREAD);
        return;
    }
    if (t->cooldown) {
        t->cooldown--;
        return;
    }
    int16_t dy = veh.y - (FROM_SUB(chopper_y) + CHOPPER_H / 2);
    if (chasing && view && t->gun == t->want && abs(to_chopper) < veh.range && dy < veh.reach &&
        rng_range8(0, 99) < mg_chance) {
        t->burst = MG_BURST;
        t->cooldown = 1;
    }
}

/* --------------------------------------------------------------------------- */

static void update_tanks(int16_t ccx, bool safe)
{
    /* Nothing to do until a prison has been opened. */
    if (!veh.w || !compounds_breached())
        return;
    roll_out(ccx, safe);
    wake_and_sleep(ccx);

    for (uint8_t i = 0; i < TANKS_ACTIVE; i++) {
        tank_t *t = &tanks[i];
        if (!t->active)
            continue;
        zone_tank_t *z = &zone[t->base][t->slot];
        int16_t tx = FROM_SUB(t->x);
        int16_t tcx = tx + veh.w / 2;
        int16_t home = base_x(t->base);
        int16_t from_base = tcx - home;
        int16_t to_chopper = ccx - tcx;

        /* What it is doing: back into its zone, chasing, or patrolling. */
        bool sees = player_alive() && !safe && abs(to_chopper) < TANK_SPOT && abs(ccx - home) < TANK_ZONE + TANK_SPOT;
        if (z->mode == M_RETURN) {
            if (abs(from_base) <= TANK_ZONE)
                z->mode = sees ? M_CHASE : M_PATROL;
        } else if (sees) {
            z->mode = M_CHASE;
            z->lost = 0;
        } else if (z->mode == M_CHASE && ++z->lost > TANK_LOSE) {
            z->mode = M_PATROL; /* lost it: back to patrolling */
        }

        int16_t target;
        int8_t speed = veh.speed;
        if (z->mode == M_RETURN) {
            target = home;
        } else if (z->mode == M_CHASE) {
            /* Under the chopper, but no further than the edge of its zone. */
            target = ccx;
            /* One that glides heads for where a chopper going by fast will
             * be, and is fooled when that turns back. One that hovers or
             * drifts, as to drop a bomb, it just gets under. */
            if (veh.glides && !chopper_is_landed && abs(chopper_vel_x) > GLIDE_SLOW)
                target += (chopper_vel_x > 0 ? chopper_vel_x - GLIDE_SLOW : chopper_vel_x + GLIDE_SLOW) * GLIDE_LEAD;
            if (target > home + TANK_ZONE)
                target = home + TANK_ZONE;
            if (target < home - TANK_ZONE)
                target = home - TANK_ZONE;
        } else if (veh.post) {
            /* It waits parked at its post, on its side of the prison,
             * until it sees the chopper. */
            speed = veh.patrol;
            target = home + (from_base < 0 ? -veh.post : veh.post);
        } else {
            /* Back and forth across the middle of its zone, slowly. */
            speed = veh.patrol;
            if (from_base >= TANK_PATROL)
                z->patrol = -1;
            else if (from_base <= -TANK_PATROL)
                z->patrol = 1;
            target = home + z->patrol * (TANK_PATROL + 8);
        }
        int16_t to_target = target - tcx;
        /* Parked under the chopper until it is a good way off again. */
        int8_t want = to_target > 0 ? 1 : -1;
        if (abs(to_target) < (t->moving ? 4 : (z->mode == M_CHASE ? (veh.glides ? GLIDE_RESUME : TANK_RESUME) : 4)))
            want = 0;
        /* It brakes in time to stop there, rather than swing back and forth. */
        if (veh.glides && t->vel * want > 0 && (t->vel * t->vel >> 5) >= abs(to_target))
            want = 0;
        for (uint8_t j = 0; j < TANKS_ACTIVE && want; j++) {
            if (j == i || !tanks[j].active)
                continue;
            int16_t sep = FROM_SUB(tanks[j].x) - tx;
            if ((want > 0 && sep > 0 && sep < TANK_SPACING) || (want < 0 && sep < 0 && sep > -TANK_SPACING))
                want = 0;
        }
        t->moving = want != 0;
        if (want) {
            z->dir = want;
            t->anim++;
        }
        if (veh.glides) {
            /* It slides: it speeds up and slows down a little each frame,
             * and goes past what it is after. */
            int8_t go = want * speed;
            if (t->vel != go)
                t->vel += t->vel < go ? 1 : -1;
            t->x += t->vel;
            t->anim++; /* its fan never stops */
        } else {
            t->x += want * speed;
        }
        /* Its gun follows the chopper while it chases, and otherwise
         * points the way it is going. */
        if (z->mode != M_CHASE) {
            t->want = z->dir * 6;
            t->try_aim = 0;
        } else {
            FOES(aim(t, ccx));
        }
        if (!t->burst)
            lay_gun(t);

        /* It holds fire for a while each time it comes into view, so the
         * player sees it coming, and then only fires when it is close. */
        bool view = screen_x(tx) > -veh.w / 2 && screen_x(tx) < SCREEN_W - veh.w / 2;
        if (view && !t->in_view)
            t->cooldown = chopper_is_landed ? FIRST_SHOT_GROUND : FIRST_SHOT_AIR;
        t->in_view = view;
        warn_landed(t, tx, view);
        FOES(fire(t, view, z->mode == M_CHASE, to_chopper, ccx));
    }
}

/* A tank or jeep at world x (within `reach`) is wrecked. */
bool vehicles_hit(int16_t x, uint8_t reach)
{
    for (uint8_t i = 0; i < TANKS_ACTIVE; i++) {
        tank_t *t = &tanks[i];
        if (!t->active || abs(x - (FROM_SUB(t->x) + veh.w / 2)) >= reach)
            continue;
        /* A wreck; its prison rebuilds it in a while, and rolls it out
         * again when it is the nearest. */
        zone_tank_t *z = &zone[t->base][t->slot];
        z->state = T_WRECK;
        z->awake = false;
        z->rebuild = TANK_REBUILD;
        t->active = false;
        add_score(veh.points);
        explosion_spawn(FROM_SUB(t->x) + veh.w / 2, veh.y + 8, true);
        return true;
    }
    return false;
}

/* --------------------------------------------------------------------------- */

void enemies_update(void)
{
    int16_t ccx = chopper_cx();
    int16_t ccy = FROM_SUB(chopper_y) + CHOPPER_H / 2;
    bool safe = ccx > SAFE_LINE;
    update_tanks(ccx, safe);
    FOES(update(ccx, ccy, safe));
}

void enemies_bomb(int16_t x, bool deep)
{
    if (deep && vehicles_hit(x, 20))
        return;
    FOES(bomb(x));
}

bool enemies_bomb_falling(int16_t x, int16_t y)
{
    FOES_RETURN(bomb_falling(x, y));
}

bool enemies_check_hit(int16_t x, int16_t y)
{
    FOES_RETURN(hit(x, y));
}

bool enemies_seen(uint8_t i, int16_t *x, int16_t *height)
{
    *height = 0;
    if (!veh.w) {
        if (i == 1)
            return false;
        *height = i; /* tells it which: the first is on the ground, the last flies */
    }
    if (veh.w && i < TANKS_ACTIVE) {
        *x = FROM_SUB(tanks[i].x) + veh.w / 2;
        return tanks[i].active;
    }
    FOES_RETURN(seen(x, height));
}

void enemies_render(void)
{
    int16_t cam = FROM_SUB(camera_x);
    uint16_t flag = XRAM_IMG_FLAGS + ((frame_count >> 3) & 3) * FLAGS_FRAME_BYTES;
    spr_place(SPR_FLAG, flag, PAL_FLAG, WH(24, 16), OPT4, FLAG_X - cam, FLAG_Y);
    /* The border flag ripples a beat behind the one at home. */
    flag = XRAM_IMG_FLAGS + (((frame_count >> 3) + 2) & 3) * FLAGS_FRAME_BYTES;
    spr_place(SPR_BORDER_FLAG, flag, PAL_FLAG, WH(24, 16), OPT4, BORDER_FLAG_X - cam, FLAG_Y);

    for (uint8_t i = 0; i < SPR_TANK_COUNT; i++) {
        tank_t *t = &tanks[i];
        if (!t->active) {
            spr_hide(SPR_TANK_START + i);
            spr_hide(SPR_GUN_START + i);
            continue;
        }
        /* The hull faces the way it goes; the gun has its own mind. */
        spr_place(SPR_TANK_START + i, veh.img + ((t->anim >> veh.anim) & 1) * veh.frame_bytes, veh.pal,
                  WH(veh.w, veh.h), zone[t->base][t->slot].dir > 0 ? OPT4_FLIP : OPT4, FROM_SUB(t->x) - cam, veh.y);
        /* The pivot is 2 px in from the frame's bottom, and from its right
         * edge, or its left one flipped. */
        uint8_t g = veh.gun_w;
        spr_place(SPR_GUN_START + i, veh.gun_img + (uint8_t)abs(t->gun) * veh.gun_bytes, 0, WH(g, g),
                  MODE5_2BPP | (t->gun > 0 ? MODE5_HFLIP : 0), pivot_x(t) - cam - (t->gun > 0 ? 2 : g - 3),
                  veh.pivot_y - (g - 3));
        spr[SPR_GUN_START + i].palette_ptr = TEXT_PAL_GUN;
    }
    FOES(render(cam));
}
