/* Level 2, the lakes: jeeps, which chase faster, fire machine-gun bursts
 * and fall to the cannon; rocket launchers on the roofs; worms. */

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
#pragma clang section text=".ovl2.text" rodata=".ovl2.rodata"

/* --- Jeeps (level 2), where they differ from tanks ------------------------ */
#define JEEP_Y (GROUND_LINE - JEEP_H + 2)
#define JEEP_SPEED 24         /* subpixels per frame, chasing: 1.5 px */
#define JEEP_PATROL_SPEED 16  /* driving to its post */
#define JEEP_POST 140         /* px either side of its prison it waits, parked */

#define JEEP_RANGE 100        /* px across from the chopper */
#define JEEP_REACH 100        /* px up to its middle */
#define JEEP_ROUND_LIFE 25    /* frames: 100 px */
#define JEEP_PIVOT_Y (JEEP_Y + 5)
#define JEEP_PIVOT_X 13 /* from the back of a jeep facing right, or the front of one facing left */

static uint16_t loiter_ground;

ENTRY void foes2_aim(tank_t *t, int16_t ccx)
{
    mg_aim(t, ccx);
}

ENTRY void foes2_fire(tank_t *t, bool view, bool chasing, int16_t to_chopper, int16_t ccx)
{
    mg_fire(t, view, chasing, to_chopper, ccx);
}

/* --- Rocket turrets (level 2) --------------------------------------------- */
/* One stands on the roof of each prison, over the door, and is manned once
 * that prison is opened. It turns its launcher to the chopper and holds
 * fire for a while each time it comes into view. It only goes for a
 * chopper flying high, at the top of the jeeps' reach or above, as level
 * 1's jets do: after a moment up there a reticle leaves the launcher and
 * sweeps onto the chopper, locks on and blinks, and the launcher fires a
 * slow rocket that homes on the chopper for a while. Getting low before
 * it fires breaks the lock. The cannon or a bomb wrecks a launcher, and
 * it is rebuilt after a while. */
#define TURRET_Y (GROUND_LINE - 59 - TURRET_H) /* on the barracks roof */
#define TURRET_WRECK 2        /* frame */
#define TURRET_RANGE 200      /* px across to the chopper */
#define TURRET_FIRST_SHOT 60  /* frames it holds fire after coming into view */
#define TURRET_AIR_WAIT 30    /* frames up high before a launcher starts to lock on */
#define TURRET_SCAN_SPEED 4   /* px a frame the reticle closes on the chopper, each way */
#define TURRET_LOCK 24        /* frames locked on before it fires */
#define TURRET_RELOAD 90
#define TURRET_RELOAD_SPREAD 60
#define TURRET_REBUILD (15 * 60)
#define ROCKETS 2             /* in the air at once, from all of them */
#define TURRET_OVERLAP 24     /* px of the jeeps' reach the launchers cover too */
#define TURRET_HIGH (JEEP_Y - JEEP_REACH + TURRET_OVERLAP) /* "up high": the chopper's middle above this row */

typedef struct
{
    bool wreck;
    bool in_view;
    uint8_t aim;      /* frame: 0 low, 1 steep */
    int8_t dir;       /* which way it faces */
    uint8_t cooldown;
    uint16_t rebuild;
} turret_t;

/* The lock: one launcher at a time sweeps its reticle (world x, y, the
 * reticle's middle) onto the chopper, then holds it there and fires. */
static struct
{
    int8_t turret; /* which, or -1 */
    int16_t x, y;
    uint8_t lock;  /* frames left locked on, 0 while it sweeps */
} scan;

static turret_t turrets[NUM_COMPOUNDS];
static bool light_on = true;
static uint16_t loiter_high; /* frames the chopper has been up high */

static int16_t turret_x(uint8_t i) /* left edge */
{
    return base_x(i) - TURRET_W / 2;
}

static void turrets_init(void)
{
    loiter_high = 0;
    for (uint8_t i = 0; i < NUM_COMPOUNDS; i++) {
        turrets[i].wreck = false;
        turrets[i].in_view = false;
        turrets[i].aim = 0;
        turrets[i].dir = -1;
    }
    scan.turret = -1;
    light_on = true; /* as the bank's palette has it */
}

/* Each aim (35 and 65 degrees): launch speeds, and where the tubes' mouths
 * are from the launcher's pivot, at (TURRET_W / 2 + 1, 13) in the sprite. */
static const int8_t launch_vx[2] = {33, 17};
static const int8_t launch_vy[2] = {-23, -36};
static const int8_t mouth_dx[2] = {14, 7};
static const int8_t mouth_dy[2] = {-9, -14};

/* Is turret i on screen? */
static bool turret_in_view(uint8_t i)
{
    int16_t sx = screen_x(turret_x(i));
    return sx > -TURRET_W / 2 && sx < SCREEN_W - TURRET_W / 2;
}

static void turret_fire(uint8_t i)
{
    turret_t *t = &turrets[i];
    int16_t mx = turret_x(i) + TURRET_W / 2 + 1 + t->dir * mouth_dx[t->aim];
    ebullet_spawn(mx, TURRET_Y + 13 + mouth_dy[t->aim], t->dir * launch_vx[t->aim], launch_vy[t->aim], EB_ROCKET);
    sfx_enemy(SFX_TANK_FIRE, SFX_PRI_FIRE);
    t->cooldown = TURRET_RELOAD + rng_range8(0, TURRET_RELOAD_SPREAD);
}

static int16_t toward(int16_t from, int16_t to)
{
    int16_t d = to - from;
    return d > TURRET_SCAN_SPEED ? from + TURRET_SCAN_SPEED : (d < -TURRET_SCAN_SPEED ? from - TURRET_SCAN_SPEED : to);
}

static void update_turrets(int16_t ccx, int16_t ccy, bool safe)
{
    bool high = !safe && player_alive() && !chopper_is_landed && ccy < TURRET_HIGH;
    if (!high)
        loiter_high = 0;
    else if (loiter_high < 0xFFFF)
        loiter_high++;

    int8_t pick = -1;
    int16_t pick_d = TURRET_RANGE;
    for (uint8_t i = 0; i < NUM_COMPOUNDS; i++) {
        turret_t *t = &turrets[i];
        if (t->wreck) {
            if (!--t->rebuild)
                t->wreck = false;
            continue;
        }
        bool view = turret_in_view(i);
        if (view && !t->in_view)
            t->cooldown = TURRET_FIRST_SHOT;
        t->in_view = view;
        if (!opened[i] || !view)
            continue;
        /* Point at the chopper. */
        int16_t dx = ccx - (turret_x(i) + TURRET_W / 2), up = TURRET_Y - ccy;
        int16_t ax = abs(dx);
        t->dir = dx > 0 ? 1 : -1;
        t->aim = up < ax ? 0 : 1;
        if (t->cooldown) {
            t->cooldown--;
        } else if (ax < pick_d && up > 0) {
            pick = (int8_t)i;
            pick_d = ax;
        }
    }

    if (scan.turret >= 0) {
        turret_t *t = &turrets[scan.turret];
        if (!high || t->wreck || !t->in_view) {
            scan.turret = -1; /* lost it */
        } else if (!scan.lock) {
            scan.x = toward(scan.x, ccx);
            scan.y = toward(scan.y, ccy);
            if (scan.x == ccx && scan.y == ccy) {
                scan.lock = TURRET_LOCK;
                sfx_enemy(SFX_WARNING, SFX_PRI_EVENT);
            }
        } else {
            scan.x = ccx;
            scan.y = ccy;
            if (!--scan.lock) {
                turret_fire((uint8_t)scan.turret);
                scan.turret = -1;
            }
        }
    } else if (pick >= 0 && loiter_high > TURRET_AIR_WAIT && ebullets_of(EB_ROCKET) < ROCKETS) {
        scan.turret = pick;
        scan.lock = 0;
        scan.x = turret_x((uint8_t)pick) + TURRET_W / 2;
        scan.y = TURRET_Y + 8;
        msg_flash("MISSILE SITE TRACKING YOU - GET LOW!", C_ORANGE, 60);
    }
}

static bool turret_hit(int16_t x, int16_t y, bool bomb)
{
    for (uint8_t i = 0; i < NUM_COMPOUNDS; i++) {
        turret_t *t = &turrets[i];
        int16_t tcx = turret_x(i) + TURRET_W / 2;
        if (t->wreck || abs(x - tcx) >= (bomb ? 16 : 14) || y < TURRET_Y + 4 || y >= TURRET_Y + TURRET_H)
            continue;
        t->wreck = true;
        t->rebuild = TURRET_REBUILD;
        add_score(250);
        explosion_spawn(tcx, TURRET_Y + 8, true);
        return true;
    }
    return false;
}

/* --- Worms (level 2) ------------------------------------------------------ */
/* Sit on the ground too long, away from home, once enough prisons are
 * open, and a worm comes for the chopper: a ridge of earth tunnels toward
 * it, and when it gets there the worm bursts up and swallows whatever is
 * there. Lifting off in time is the answer; a bomb on the ridge kills it,
 * and so does the cannon while it is out of the ground. */
#define WORM_GROUND_WAIT 90  /* frames landed before one may come */
#define WORM_START 150       /* px from the chopper it starts tunnelling */
#define WORM_SPEED 20        /* subpixels per frame */
#define WORM_GIVE_UP 240     /* frames it hunts before going deep again */
#define WORM_BITE 16         /* px either side of its middle */
#define WORM_TOP (GROUND_LINE - WORM_H + 4)

enum
{
    WORM_OFF,
    WORM_TUNNEL,
    WORM_LUNGE
};

static struct
{
    uint8_t state;
    int32_t x;  /* subpixels, its middle */
    uint16_t timer;
} worm;

/* The lunge, by frames since it began: which frame shows, and whether it
 * is up high enough to bite. */
#define LUNGE_TIME 56
static uint8_t lunge_frame(uint16_t t)
{
    return t < 6 ? 0 : (t < 12 ? 1 : (t < 40 ? 2 : (t < 48 ? 1 : 0)));
}

static void worm_init(void)
{
    worm.state = WORM_OFF;
}

static void update_worm(int16_t ccx, bool safe)
{
    if (worm.state == WORM_OFF) {
        if (compounds_breached() < level->air_trigger || safe || !chopper_is_landed || !player_alive()) {
            loiter_ground = 0;
            return;
        }
        if (++loiter_ground <= WORM_GROUND_WAIT || rng_range8(0, 99) >= 2)
            return;
        loiter_ground = 0;
        int16_t x = ccx + (rng_coin() ? WORM_START : -WORM_START);
        if (x < 16 || x > SAFE_LINE)
            x = 2 * ccx - x; /* the other side */
        worm.state = WORM_TUNNEL;
        worm.x = TO_SUB(x);
        worm.timer = 0;
        msg_flash("SOMETHING IS TUNNELLING TOWARD YOU!", C_ORANGE, 120);
        sfx_enemy(SFX_WARNING, SFX_PRI_EVENT);
        return;
    }
    int16_t wx = FROM_SUB(worm.x);
    if (worm.state == WORM_TUNNEL) {
        if (++worm.timer > WORM_GIVE_UP) {
            worm.state = WORM_OFF;
            return;
        }
        int16_t d = ccx - wx;
        if (abs(d) <= 2) {
            worm.state = WORM_LUNGE;
            worm.timer = 0;
            sfx_enemy(SFX_BIG_EXPLODE, SFX_PRI_EVENT);
            return;
        }
        worm.x += d > 0 ? WORM_SPEED : -WORM_SPEED;
        return;
    }
    /* Out of the ground: what is over it, low enough, is swallowed. */
    uint16_t t = worm.timer++;
    if (t >= LUNGE_TIME) {
        worm.state = WORM_OFF;
        return;
    }
    if (lunge_frame(t) == 2 && hostages_eaten(wx, WORM_BITE))
        msg_flash("A WORM GOT A HOSTAGE!", C_RED, 90);
    if (lunge_frame(t) == 2 && player_alive() && abs(ccx - wx) < WORM_BITE &&
        FROM_SUB(chopper_y) + CHOPPER_H > WORM_TOP + 6) {
        explosion_spawn(ccx, FROM_SUB(chopper_y) + CHOPPER_H / 2, true);
        player_kill();
    }
}

static bool worm_hit(int16_t x, int16_t y, bool bomb)
{
    int16_t wx = FROM_SUB(worm.x);
    bool hit;
    if (worm.state == WORM_TUNNEL)
        hit = bomb && abs(x - wx) < 18;
    else if (worm.state == WORM_LUNGE)
        hit = lunge_frame(worm.timer) == 2 && abs(x - wx) < 10 && (bomb || y > WORM_TOP);
    else
        hit = false;
    if (!hit)
        return false;
    worm.state = WORM_OFF;
    add_score(300);
    explosion_spawn(wx, GROUND_LINE - 10, true);
    return true;
}

ENTRY void foes2_init(vehicle_t *v)
{
    static const vehicle_t jeep = {
        .w = JEEP_W, .h = JEEP_H, .y = JEEP_Y,
        .speed = JEEP_SPEED, .patrol = JEEP_PATROL_SPEED, .post = JEEP_POST, .points = 150,
        .range = JEEP_RANGE, .reach = JEEP_REACH,
        .pivot_l = JEEP_PIVOT_X, .pivot_r = JEEP_W - 1 - JEEP_PIVOT_X, .pivot_y = JEEP_PIVOT_Y,
        .anim = 2, .pal = PAL_JEEP, .img = XRAM_IMG_JEEP, .frame_bytes = JEEP_FRAME_BYTES,
        .gun_w = JEEPGUN_W, .gun_img = XRAM_IMG_JEEPGUN, .gun_bytes = JEEPGUN_FRAME_BYTES,
        .from_west = "JEEP COMING FROM THE WEST!", .from_east = "JEEP COMING FROM THE EAST!",
    };
    *v = jeep;
    mg_life = JEEP_ROUND_LIFE;
    turrets_init();
    worm_init();
    loiter_ground = 0;
}

ENTRY void foes2_update(int16_t ccx, int16_t ccy, bool safe)
{
    update_turrets(ccx, ccy, safe);
    update_worm(ccx, safe);
}

ENTRY void foes2_bomb(int16_t x)
{
    worm_hit(x, 0, true);
}

ENTRY bool foes2_bomb_falling(int16_t x, int16_t y)
{
    return turret_hit(x, y, true);
}

ENTRY bool foes2_hit(int16_t x, int16_t y)
{
    /* The cannon kills a jeep, low over the ground. */
    if (y >= JEEP_Y + 2 && y < GROUND_LINE && vehicles_hit(x, JEEP_W / 2))
        return true;
    return turret_hit(x, y, false) || worm_hit(x, y, false);
}

ENTRY bool foes2_seen(int16_t *x, int16_t *height)
{
    *height = 0;
    *x = FROM_SUB(worm.x);
    return worm.state != WORM_OFF;
}

/* The turrets and the worm. The turrets' warning light is a palette
 * entry: it blinks while any of them is about to fire. */
#define TURRET_LIGHT 10
ENTRY void foes2_render(int16_t cam)
{
    bool warn = scan.turret >= 0;
    for (uint8_t i = 0; i < NUM_COMPOUNDS; i++) {
        turret_t *t = &turrets[i];
        uint8_t f = t->wreck ? TURRET_WRECK : t->aim;
        spr_place(SPR_BALLOON_START + i, XRAM_IMG_TURRET + f * TURRET_FRAME_BYTES, PAL_TURRET,
                  WH(TURRET_W, TURRET_H), t->dir > 0 ? OPT4_FLIP : OPT4, turret_x(i) - cam, TURRET_Y);
    }
    /* A slow blink to catch the eye; fast just before it fires. */
    bool on = warn ? (frame_count & 4) != 0 : (frame_count & 31) < 10;
    if (on != light_on) {
        light_on = on;
        uint16_t c = (on ? COLOR_FROM_RGB8(255, 60, 50) : COLOR_FROM_RGB8(90, 12, 14)) | COLOR_ALPHA_MASK;
        xram0_write(PAL_ADDR(PAL_TURRET) + TURRET_LIGHT * 2, &c, 2);
    }

    /* The lock's reticle: turning while it sweeps, blinking once locked. */
    if (scan.turret >= 0 && (!scan.lock || (frame_count & 4)))
        spr_place(SPR_JET_START + 1, XRAM_IMG_TARGET + ((frame_count >> 2) & 1) * TARGET_FRAME_BYTES, PAL_TARGET,
                  WH(16, 16), OPT4, scan.x - 8 - cam, scan.y - 8);
    else
        spr_hide(SPR_JET_START + 1);
    int16_t wx = FROM_SUB(worm.x);
    if (worm.state == WORM_TUNNEL)
        spr_place(SPR_JET_START, XRAM_IMG_MOUND + ((frame_count >> 3) & 1) * MOUND_FRAME_BYTES, PAL_WORM,
                  WH(MOUND_W, MOUND_H), (wx & 8) ? OPT4_FLIP : OPT4, wx - MOUND_W / 2 - cam, GROUND_LINE - MOUND_H + 3);
    else if (worm.state == WORM_LUNGE)
        spr_place(SPR_JET_START, XRAM_IMG_WORM + lunge_frame(worm.timer) * WORM_FRAME_BYTES, PAL_WORM,
                  WH(WORM_W, WORM_H), OPT4, wx - WORM_W / 2 - cam, WORM_TOP);
    else
        spr_hide(SPR_JET_START);
}
