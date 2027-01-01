/* Level 4, the railway: an armoured train that runs through the sector on
 * one track, and is its fourth prison; missile sites, searchlights, and level
 * 1's jets. */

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
#pragma clang section text=".ovl4.text" rodata=".ovl4.rodata"

#define JET_IMG XRAM_IMG_RAILJET
#include "jet.h"

/* --- The train --------------------------------------------------------------- */
/* It comes out of one tunnel, runs to the other, and after a while comes back.
 * It never leaves the track, and nothing destroys it. A bomb on the track
 * makes a crater it stops short of, one on the engine stops it where it is;
 * the crew mends that and it goes on. While it stands, the door of its prison
 * car can be blown open, and the hostages get off there, wherever that is. */
#define TRAIN_CAR 3           /* its number among the prisons */
#define TRAIN_TOP (GROUND_LINE - LOCO_H + 1)
#define TRAIN_SPEED 24        /* subpixels per frame: 1.5 px, 40 s from tunnel to tunnel */
#define TRAIN_SPEED_LAP 28    /* from the second time round */
#define TRAIN_CREEP 5         /* the last of its braking */
#define TRAIN_BRAKE 48        /* px short of a crater it starts to brake */
#define TRAIN_AWAY 900        /* frames in the tunnel */
#define TRAIN_FIRST 300       /* the first time */
#define TRAIN_MEND 1200       /* frames it stands: 20 s */
#define TRAIN_MEND_LAP 900
#define TRAIN_LEAVES 180      /* frames before it goes on that the whistle blows */
#define TRAIN_NEAR 360        /* px off when a chopper on the ground is told: 4 s */

#define MOUTH_WEST (TUNNEL_WEST_X + PORTAL_W)
#define MOUTH_EAST TUNNEL_EAST_X

enum
{
    TR_AWAY,
    TR_RUN,
    TR_STOP /* braking hard, or standing */
};

/* The cars, and where each is from the west end of the train: when it goes
 * west (the engine first), and when it goes east. The prison car is two, its
 * halves, west and east. */
enum
{
    CAR_LOCO,
    CAR_GUN,
    CAR_PRISON,
    CAR_PRISON2,
    CARS
};
#define TRAIN_LEN (LOCO_W + GUNCAR_W + 2 * PRISONCAR_W)
static const uint8_t car_w[CARS] = {LOCO_W, GUNCAR_W, PRISONCAR_W, PRISONCAR_W};
static const uint8_t car_at[2][CARS] = {
    {0, LOCO_W, LOCO_W + GUNCAR_W, LOCO_W + GUNCAR_W + PRISONCAR_W},
    {TRAIN_LEN - LOCO_W, 2 * PRISONCAR_W, 0, PRISONCAR_W}};

static struct
{
    uint8_t state;
    int8_t dir;
    int32_t x;     /* subpixels, its west end */
    uint8_t speed; /* subpixels per frame */
    uint16_t timer;
    uint16_t gun_out; /* frames until it is mended */
    bool warned;
} train;

volatile uint8_t debug_train; /* for tests: send it out of the west tunnel now */

static int16_t cam_px; /* the camera, px */
static int16_t train_px; /* the train's west end, px */
static uint8_t wheels; /* which phase their colors show */
static tank_t gun; /* its gun, for mg_aim() and mg_fire() */

static int16_t car_x(uint8_t c)
{
    return train_px + car_at[train.dir > 0][c];
}

/* Out of the tunnels, at least in part? */
static bool car_out(uint8_t c)
{
    int16_t x = car_x(c);
    return train.state != TR_AWAY && x + car_w[c] > MOUTH_WEST && x < MOUTH_EAST;
}

/* --- The crater ---------------------------------------------------------------- */
#define CRATER_W 32
static const uint8_t crater_tiles[2] = CRATER_TILES;
static struct
{
    bool there;
    uint8_t col;
    uint8_t whole[2]; /* the tiles it is in place of */
} crater;

static uint16_t crater_map(void)
{
    return XRAM_MAP_FG + ICE_ROW * FG_MAP_COLS + crater.col;
}

static void crater_mend(void)
{
    if (crater.there)
        xram0_write(crater_map(), crater.whole, 2);
    crater.there = false;
}

/* One at a time: a new one, and the last is mended. */
static void crater_make(int16_t x)
{
    if (x < MOUTH_WEST + CRATER_W / 2 || x > MOUTH_EAST - CRATER_W / 2)
        return;
    crater_mend();
    crater.col = (uint8_t)((x - CRATER_W / 2 + 8) >> 4);
    xram0_read(crater.whole, crater_map(), 2);
    xram0_write(crater_map(), crater_tiles, 2);
    crater.there = true;
}

/* How far the train can go before it is at the crater; far, if none is ahead. */
static int16_t clear_track(void)
{
    if (!crater.there)
        return 0x7FFF;
    int16_t c = crater.col * 16, x = train_px;
    int16_t gap = train.dir > 0 ? c - (x + TRAIN_LEN) : x - (c + CRATER_W);
    return gap < -8 ? 0x7FFF : gap; /* already under it, or behind */
}

/* --------------------------------------------------------------------------------- */

static void train_stop(void)
{
    if (train.state != TR_RUN)
        return;
    train.state = TR_STOP;
    train.timer = level_lap ? TRAIN_MEND_LAP : TRAIN_MEND;
}

static void train_start(int8_t dir)
{
    train.state = TR_RUN;
    train.dir = dir;
    train_px = dir > 0 ? MOUTH_WEST - TRAIN_LEN : MOUTH_EAST;
    train.x = (int32_t)train_px * ONE_PIXEL;
    train.speed = level_lap ? TRAIN_SPEED_LAP : TRAIN_SPEED;
    train.warned = false;
    sfx_enemy(SFX_WHISTLE, SFX_PRI_EVENT);
}

static void update_train(int16_t ccx)
{
    if (debug_train) {
        debug_train = 0;
        train_start(1);
    }
    if (train.state == TR_AWAY) {
        if (!--train.timer)
            train_start(-train.dir);
        return;
    }
    if (train.state == TR_RUN) {
        uint8_t full = level_lap ? TRAIN_SPEED_LAP : TRAIN_SPEED;
        int16_t gap = clear_track();
        if (gap < TRAIN_BRAKE) {
            uint8_t v = gap <= 0 ? 0 : (uint8_t)((uint16_t)gap * full / TRAIN_BRAKE) + TRAIN_CREEP;
            if (v < train.speed)
                train.speed = v;
            if (gap <= 1)
                train_stop();
        } else if (train.speed < full && !(frame_count & 3)) {
            train.speed++;
        }
    } else {
        if (train.speed)
            train.speed--;
        if (train.timer == TRAIN_LEAVES) {
            sfx_enemy(SFX_WHISTLE, SFX_PRI_EVENT);
            if (compounds[TRAIN_CAR].breached && compounds[TRAIN_CAR].hostages_remaining)
                msg_flash("THE TRAIN IS ABOUT TO LEAVE!", C_ORANGE, 120);
        }
        if (!--train.timer) {
            train.state = TR_RUN;
            train.warned = true; /* the whistle was the warning */
            crater_mend();
        }
    }
    train.x += train.dir * train.speed;
    int16_t x = train_px = FROM_SUB(train.x);
    if (train.dir > 0 ? x >= MOUTH_EAST : x + TRAIN_LEN <= MOUTH_WEST) {
        train.state = TR_AWAY;
        train.timer = TRAIN_AWAY;
        return;
    }

    /* Hostages on the track go under the engine. Those beside the train when
     * it sets off are behind that, and safe until it comes back. */
    bool moving = train.speed > TRAIN_CREEP;
    int16_t front = train.dir > 0 ? x + TRAIN_LEN : x;
    if (moving && front > MOUTH_WEST && front < MOUTH_EAST && hostages_eaten(front, 6))
        msg_flash("THE TRAIN RAN OVER A HOSTAGE!", C_RED, 90);

    /* A chopper on or near the ground in its way. */
    int16_t west = ccx + 14, east = ccx - 14; /* the chopper's body */
    if (moving && player_alive() && west > MOUTH_WEST && east < MOUTH_EAST) {
        if (west > x && east < x + TRAIN_LEN && FROM_SUB(chopper_y) + CHOPPER_H > TRAIN_TOP + 6) {
            player_kill();
            return;
        }
        int16_t ahead = train.dir > 0 ? ccx - (x + TRAIN_LEN) : x - ccx;
        if (!chopper_is_landed || ahead < 0) {
            train.warned = false;
        } else if (!train.warned && ahead < TRAIN_NEAR && clear_track() > ahead) {
            train.warned = true;
            sfx_enemy(SFX_WHISTLE, SFX_PRI_EVENT);
            if (train.dir > 0)
                msg_flash("TRAIN COMING FROM THE WEST!", C_RED, 120);
            else
                msg_flash("TRAIN COMING FROM THE EAST!", C_RED, 120);
        }
    }
}

/* Its gun. It reaches as high as the roofs' missiles start to matter more. */
#define GUN_X 20              /* the pivot, in the car */
#define GUN_RANGE 110         /* px across from the chopper */
#define GUN_REACH 80          /* px up from the car's roof to its middle */
#define GUN_ROUND_LIFE 29     /* frames: 116 px */
#define GUN_RELOAD 30         /* frames between bursts, up to 40 more, */
#define GUN_CHANCE 8          /* and then percent a frame */
#define GUN_MEND 600          /* frames it is out after a bomb */
#define GUN_WARN 180          /* the last of them: it blinks, and a player who can see it is told */

/* Out of the tunnel? */
static bool gun_clear(void)
{
    int16_t x = car_x(CAR_GUN) + GUN_X;
    return train.state != TR_AWAY && x > MOUTH_WEST + 12 && x < MOUTH_EAST - 12;
}

static void update_gun(int16_t ccx)
{
    int16_t x = car_x(CAR_GUN);
    gun.x = TO_SUB(x);
    int16_t to_chopper = ccx - x - GUN_X;
    bool view = gun_clear() && screen_x(x) > -GUNCAR_W / 2 && screen_x(x) < SCREEN_W - GUNCAR_W / 2;
    if (train.gun_out) {
        /* Time to lift off, or to bomb it again. */
        if (--train.gun_out == GUN_WARN && view) {
            msg_flash("THE TRAIN GUN IS NEARLY REPAIRED!", C_RED, 120);
            sfx_enemy(SFX_WARNING, SFX_PRI_EVENT);
        }
        view = false;
    }
    if (view && !gun.in_view)
        gun.cooldown = chopper_is_landed ? FIRST_SHOT_GROUND : FIRST_SHOT_AIR;
    gun.in_view = view;
    if (!view) {
        gun.burst = 0;
        return;
    }
    mg_aim(&gun, ccx);
    if (!gun.burst)
        lay_gun(&gun);
    mg_fire(&gun, view, player_alive(), to_chopper, ccx);
}

/* --------------------------------------------------------------------------------- */

/* --- Missile sites ----------------------------------------------------------------- */
/* One on each barracks' roof, as on level 2 but worse: manned from the start,
 * and it goes for a chopper in the air at any height, not only a high one. A
 * reticle sweeps onto the chopper and locks, and a rocket that homes for a while
 * follows. Landing breaks the lock, as does getting out of its sight. The
 * cannon or a bomb wrecks it, for a while. */
#define BATTERIES TRAIN_CAR
#define BATTERY_TOP (GROUND_LINE - 59 - BATTERY_H) /* on the roof */
#define BATTERY_RANGE 200
#define BATTERY_TOO_NEAR 48   /* px across: no shot, or the rocket hits before it is seen */
#define BATTERY_FIRST_SHOT 40 /* frames it holds fire after coming into view */
#define BATTERY_AIR_WAIT 10   /* frames in the air before it starts to lock on */
#define BATTERY_SCAN_SPEED 5  /* px a frame the reticle closes, each way */
#define BATTERY_LOCK 18       /* frames locked on before it fires */
#define BATTERY_LAUNCH 32     /* subpixels per frame, the longer way */
#define BATTERY_RELOAD 60
#define BATTERY_RELOAD_SPREAD 40
#define MEND_TICK 8           /* frames: what the sites' repairs are counted in */
#define BATTERY_REBUILD (600 / MEND_TICK)
#define ROCKETS 2             /* in the air at once */

static uint8_t site_out[BATTERIES]; /* until it is rebuilt, in MEND_TICKs; 0: standing */
/* They stand far apart: only one is ever in view. */
static struct
{
    uint8_t site; /* which, BATTERIES for none */
    uint8_t cooldown;
    uint8_t aim; /* frame: 0 low, 1 steep */
    int8_t dir;
    bool on;
    bool told;
    int16_t x, y; /* the reticle's middle */
    uint8_t lock;
} sight;
static uint8_t aloft; /* frames since it took off */


static void batteries_init(void)
{
    for (uint8_t i = 0; i < BATTERIES; i++)
        site_out[i] = 0;
    sight.site = BATTERIES;
    sight.on = false;
    sight.aim = 0;
    sight.dir = 1;
    aloft = 0;
}

static int16_t toward(int16_t from, int16_t to)
{
    int16_t d = to - from;
    return d > BATTERY_SCAN_SPEED ? from + BATTERY_SCAN_SPEED
                                  : (d < -BATTERY_SCAN_SPEED ? from - BATTERY_SCAN_SPEED : to);
}

static void update_batteries(int16_t ccx, int16_t ccy, bool safe)
{
    if (safe || !player_alive() || chopper_is_landed)
        aloft = 0;
    else if (aloft < 255)
        aloft++;

    uint8_t here = BATTERIES;
    int16_t dx = 0;
    for (uint8_t i = 0; i < BATTERIES; i++) {
        if (site_out[i]) {
            if (!(frame_count & (MEND_TICK - 1)))
                site_out[i]--;
            continue;
        }
        int16_t bx = base_x(i);
        if ((uint16_t)(bx - cam_px + BATTERY_W / 2) < SCREEN_W + BATTERY_W) {
            here = i;
            dx = ccx - bx;
        }
    }
    if (here != sight.site) {
        sight.site = here;
        sight.cooldown = BATTERY_FIRST_SHOT;
        sight.on = false;
        if (here < BATTERIES)
            sight.told = false;
    }
    if (here == BATTERIES)
        return;

    int16_t ax = abs(dx);
    sight.dir = dx > 0 ? 1 : -1;
    sight.aim = BATTERY_TOP - ccy < ax ? 0 : 1;
    if (sight.cooldown) {
        sight.cooldown--;
        return;
    }
    if (!aloft || ax >= BATTERY_RANGE) {
        sight.on = false;
        return;
    }
    if (!sight.on) {
        if (aloft <= BATTERY_AIR_WAIT || ebullets_of(EB_ROCKET) >= ROCKETS)
            return;
        sight.on = true;
        sight.lock = 0;
        sight.x = ccx - dx;
        sight.y = BATTERY_TOP + 8;
        if (!sight.told) {
            sight.told = true;
            msg_flash("MISSILE SITE TRACKING YOU!", C_ORANGE, 60);
        }
    }
    if (!sight.lock) {
        sight.x = toward(sight.x, ccx);
        sight.y = toward(sight.y, ccy);
        if (sight.x == ccx && sight.y == ccy) {
            sight.lock = BATTERY_LOCK;
            sfx_enemy(SFX_WARNING, SFX_PRI_EVENT);
        }
        return;
    }
    sight.x = ccx;
    sight.y = ccy;
    if (sight.lock > 1) {
        sight.lock--;
        return;
    }
    if (ax < BATTERY_TOO_NEAR)
        return;
    /* Straight at the chopper: at the angle of the tubes, as on level 2,
     * it sails over one that hovers. */
    int16_t mx = ccx - dx + 1 + sight.dir * mouth_dx[sight.aim], my = BATTERY_TOP + 13 + mouth_dy[sight.aim];
    int16_t rx = ccx - mx, ry = ccy - my;
    int16_t far = abs(rx) > abs(ry) ? abs(rx) : abs(ry);
    ebullet_spawn(mx, my, rx * BATTERY_LAUNCH / far, ry * BATTERY_LAUNCH / far, EB_ROCKET);
    sfx_enemy(SFX_TANK_FIRE, SFX_PRI_FIRE);
    sight.cooldown = BATTERY_RELOAD + rng_range8(0, BATTERY_RELOAD_SPREAD);
    sight.on = false;
}

static bool battery_hit(int16_t x, int16_t y, uint8_t reach)
{
    if (sight.site == BATTERIES || y < BATTERY_TOP + 4 || y >= BATTERY_TOP + BATTERY_H)
        return false;
    int16_t bx = base_x(sight.site);
    if (abs(x - bx) >= reach)
        return false;
    site_out[sight.site] = BATTERY_REBUILD;
    sight.site = BATTERIES;
    sight.on = false;
    add_score(250);
    explosion_spawn(bx, BATTERY_TOP + 8, true);
    return true;
}

static void batteries_render(int16_t cam)
{
    if (sight.site < BATTERIES) {
        spr_place(SPR_BALLOON_START + 2, XRAM_IMG_BATTERY + sight.aim * BATTERY_FRAME_BYTES, 0, WH(BATTERY_W, BATTERY_H),
                  MODE5_2BPP | (sight.dir > 0 ? MODE5_HFLIP : 0), base_x(sight.site) - BATTERY_W / 2 - cam, BATTERY_TOP);
        spr[SPR_BALLOON_START + 2].palette_ptr = TEXT_PAL_GUN;
    } else {
        spr_hide(SPR_BALLOON_START + 2);
    }
    if (sight.on && (!sight.lock || (frame_count & 4)))
        spr_place(SPR_JET_START + 1, XRAM_IMG_TARGET + ((frame_count >> 2) & 1) * TARGET_FRAME_BYTES, PAL_TARGET,
                  WH(16, 16), OPT4, sight.x - 8 - cam, sight.y - 8);
    else
        spr_hide(SPR_JET_START + 1);
}

/* --------------------------------------------------------------------------------- */

/* --- Searchlights and flak ----------------------------------------------------------- */
/* Lamps along the track, between the barracks. The one nearest the middle of the
 * screen sweeps the sky. A chopper in its light, too high for the train's gun, is
 * followed, and once it has been lit for a moment flak bursts round it until it gets
 * away: out of the beam's reach, or low. Nothing harms the lamps. */
#define LAMPS 6
#define LAMP_TOP (GROUND_LINE - LAMP_H)
#define BEAM_FOOT (LAMP_TOP + 2)
#define BEAM_STRIP 12         /* lines, as in rail_sprites.py */
#define BEAM_FLOOR (GROUND_LINE - 80) /* the chopper's middle below this row is not seen */
#define BEAM_REACH 110        /* px across from the lamp: beyond it, past the furthest lean */
#define BEAM_LEAN 154         /* the furthest: px across in 256 up */
#define BEAM_SWEEP 2          /* change of lean a frame, searching */
#define BEAM_TRACK 3          /* and following: 1.8 px at the top, so a fast chopper gets away */
#define LIT_TIME 30           /* frames in the light before the flak starts */
#define FLAK_AFTER 40         /* frames it goes on once out of the light */
#define FLAK_EVERY 20
#define FLAK_WIDE 48          /* px wide of it the first shell bursts, */
#define FLAK_CLOSER 16        /* and how much nearer each one after */
#define FLAK_FLIGHT 32        /* frames a shell takes to get there */

static const int16_t lamp_x[LAMPS] = {360, 900, 1380, 2200, 2700, 3400};
static const uint8_t strip_w[SPR_BEAM_COUNT] = {1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5}; /* bytes */
static struct
{
    uint8_t lamp;
    int16_t lean;
    int8_t sweep;
    uint8_t lit;    /* frames in the light, up to LIT_TIME */
    uint8_t flak;   /* frames the flak still fires */
    uint8_t reload;
    int8_t off;     /* px the next shell bursts to one side: they walk in on the chopper */
    uint8_t color;
} beam;

/* Two entries of the enemies' palette that nothing else here uses. */
#define BEAM_PAL (PAL_ADDR(PAL_BALLOON) + 8 * 2)

static void beam_init(void)
{
    beam.lamp = 0;
    beam.lean = 0;
    beam.sweep = BEAM_SWEEP;
    beam.lit = beam.flak = 0;
    beam.color = 255;
    /* What doesn't change about its sprites. */
    uint16_t img = XRAM_IMG_BEAM;
    for (uint8_t i = 0; i < SPR_BEAM_COUNT; i++) {
        mode5_csprite_t *s = &spr[SPR_BEAM_START + i];
        s->xram_sprite_ptr = img;
        s->palette_ptr = BEAM_PAL;
        s->width_height = WH(strip_w[i] * 8, BEAM_STRIP);
        s->options = MODE5_1BPP;
        img += strip_w[i] * BEAM_STRIP;
    }
}

static void update_beam(int16_t ccx, int16_t ccy, bool safe)
{
    int16_t mid = cam_px + SCREEN_W / 2, best = 0x7FFF;
    uint8_t near = 0;
    for (uint8_t i = 0; i < LAMPS; i++) {
        int16_t d = abs(lamp_x[i] - mid);
        if (d < best) {
            best = d;
            near = i;
        }
    }
    if (near != beam.lamp) {
        beam.lamp = near;
        beam.lit = 0;
    }

    int16_t dx = ccx - lamp_x[near], up = BEAM_FOOT - ccy;
    bool in = false;
    if (player_alive() && !safe && ccy < BEAM_FLOOR && abs(dx) < BEAM_REACH) {
        int16_t to = dx * 256 / up;
        if (abs(to) <= BEAM_LEAN && abs(dx - ((beam.lean * up) >> 8)) < up / 10 + 8) {
            in = true;
            int16_t d = to - beam.lean;
            beam.lean += d > BEAM_TRACK ? BEAM_TRACK : (d < -BEAM_TRACK ? -BEAM_TRACK : d);
        }
    }
    if (in) {
        if (beam.lit < LIT_TIME)
            beam.lit++;
        if (beam.lit == LIT_TIME) {
            if (!beam.flak) {
                msg_flash("SPOTTED! GET OUT OF THE LIGHT!", C_ORANGE, 90);
                sfx_enemy(SFX_WARNING, SFX_PRI_EVENT);
                beam.reload = 1;
                beam.off = (dx ^ beam.lean) & 1 ? FLAK_WIDE : -FLAK_WIDE;
            }
            beam.flak = FLAK_AFTER;
        }
    } else {
        if (beam.lit)
            beam.lit--;
        beam.lean += beam.sweep;
        if (beam.lean >= BEAM_LEAN)
            beam.sweep = -BEAM_SWEEP;
        else if (beam.lean <= -BEAM_LEAN)
            beam.sweep = BEAM_SWEEP;
    }

    if (!beam.flak)
        return;
    beam.flak--;
    if (--beam.reload)
        return;
    beam.reload = FLAK_EVERY;
    if (!player_alive())
        return;
    /* At where the chopper will be. FLAK_FLIGHT is 32 frames: as subpixels a
     * frame, half the px it has to go. */
    dx += beam.off + 2 * (chopper_vel_x + wind) + (int16_t)(rng_next() & 15) - 8;
    burst_spawn(lamp_x[near] - 4, BEAM_FOOT - 2, dx >> 1, -(up >> 1), FLAK_FLIGHT);
    if (beam.off)
        beam.off += beam.off > 0 ? -FLAK_CLOSER : FLAK_CLOSER;
    sfx_enemy(SFX_TANK_FIRE, SFX_PRI_FIRE);
}

static void beam_render(int16_t cam)
{
    int16_t x = lamp_x[beam.lamp] - cam;
    spr_place(SPR_BALLOON_START + 3, XRAM_IMG_LAMP, 0, WH(LAMP_W, LAMP_H), MODE5_2BPP | (beam.lean < 0 ? MODE5_HFLIP : 0),
              x - LAMP_W / 2, LAMP_TOP);
    spr[SPR_BALLOON_START + 3].palette_ptr = TEXT_PAL_GUN;
    /* Brighter when it has found something. */
    uint8_t color = beam.lit > 0;
    if (color != beam.color) {
        beam.color = color;
        uint16_t c[2] = {0, (color ? COLOR_FROM_RGB8(255, 244, 170) : COLOR_FROM_RGB8(150, 160, 190)) | COLOR_ALPHA_MASK};
        xram0_write(BEAM_PAL, c, sizeof(c));
    }
    int16_t across = beam.lean * (BEAM_STRIP / 2);
    mode5_csprite_t *s = &spr[SPR_BEAM_START];
    int16_t y = BEAM_FOOT;
    for (uint8_t i = 0; i < SPR_BEAM_COUNT; i++, s++) {
        y -= BEAM_STRIP;
        /* By even steps, so the strips' dots line up. */
        s->x_pos_px = x + ((across >> 8) & ~1) - strip_w[i] * 4;
        s->y_pos_px = y;
        across += beam.lean * BEAM_STRIP;
    }
}

/* --------------------------------------------------------------------------------- */

static void door_follow(void)
{
    /* DOOR_X is the left edge of a door DOOR_W tiles wide. In the tunnel, its mouth. */
    int16_t x = car_x(CAR_PRISON2);
    if (train.state == TR_AWAY)
        x = train.dir > 0 ? MOUTH_EAST : MOUTH_WEST;
    door_x[TRAIN_CAR] = x - DOOR_W * 8;
    train_hidden = !car_out(CAR_PRISON) && !car_out(CAR_PRISON2);
    train_stopped = train.state == TR_STOP && !train.speed && door_x[TRAIN_CAR] > MOUTH_WEST && door_x[TRAIN_CAR] + DOOR_W * 16 < MOUTH_EAST;
}

ENTRY void foes4_init(vehicle_t *v)
{
    static const vehicle_t none = {
        .w = 0, .y = TRAIN_TOP + 4, .range = GUN_RANGE, .reach = GUN_REACH,
        .pivot_l = GUN_X, .pivot_r = GUN_X, .pivot_y = TRAIN_TOP + 6,
    };
    *v = none;
    mg_life = GUN_ROUND_LIFE;
    mg_reload = GUN_RELOAD;
    mg_chance = GUN_CHANCE;
    batteries_init();
    jet_init();
    beam_init();
    wheels = 255;
    train.gun_out = 0;
    crater_mend();
    train.state = TR_AWAY;
    train.dir = -1; /* so it comes out of the west first */
    train.x = 0;
    train.timer = TRAIN_FIRST;
    train.speed = 0;
    gun.base = gun.slot = 0;
    gun.gun = gun.want = 0;
    gun.burst = 0;
    gun.in_view = false;
    door_follow();
}

ENTRY void foes4_aim(tank_t *t, int16_t ccx)
{
    (void)t, (void)ccx;
}

ENTRY void foes4_fire(tank_t *t, bool view, bool chasing, int16_t to_chopper, int16_t ccx)
{
    (void)t, (void)view, (void)chasing, (void)to_chopper, (void)ccx;
}

ENTRY void foes4_update(int16_t ccx, int16_t ccy, bool safe)
{
    cam_px = FROM_SUB(camera_x);
    update_batteries(ccx, ccy, safe);
    update_beam(ccx, ccy, safe);
    update_train(ccx);
    update_gun(ccx);
    update_jet(ccx, safe);
    door_follow();
}

ENTRY void foes4_bomb(int16_t x)
{
    crater_make(x);
}

/* Is x on car c, where it can be hit? */
static bool on_car(uint8_t c, int16_t x)
{
    int16_t dx = x - car_x(c);
    return car_out(c) && dx >= 0 && dx < car_w[c] && x > MOUTH_WEST && x < MOUTH_EAST;
}

static bool open_door(int16_t x, uint8_t reach)
{
    if (!train_stopped || compounds[TRAIN_CAR].breached || abs(x - DOOR_X(TRAIN_CAR) - DOOR_W * 8) >= reach)
        return false;
    compound_open(TRAIN_CAR);
    return true;
}

ENTRY bool foes4_bomb_falling(int16_t x, int16_t y)
{
    if (battery_hit(x, y, 16))
        return true;
    if (y < TRAIN_TOP + 2)
        return false;
    for (uint8_t c = 0; c < CARS; c++) {
        if (!on_car(c, x))
            continue;
        small_explosion_spawn(x, y);
        if (c == CAR_LOCO) {
            train_stop();
        } else if (c == CAR_GUN && train.gun_out <= GUN_WARN) {
            train.gun_out = GUN_MEND;
            add_score(250);
            explosion_spawn(car_x(CAR_GUN) + GUN_X, TRAIN_TOP + 6, true);
        } else if (c >= CAR_PRISON) {
            open_door(x, 20);
        }
        return true;
    }
    return false;
}

ENTRY bool foes4_hit(int16_t x, int16_t y)
{
    return jet_hit(x, y) || battery_hit(x, y, 14) || (y > TRAIN_TOP + 2 && y < GROUND_LINE && open_door(x, 12));
}

ENTRY bool foes4_seen(int16_t *x, int16_t *height)
{
    if (*height) /* the flyers' blip */
        return jet_seen(x, height);
    *x = car_x(CAR_LOCO) + LOCO_W / 2;
    return car_out(CAR_LOCO);
}

ENTRY void foes4_render(int16_t cam)
{
    uint8_t opt = train.dir > 0 ? OPT4_FLIP : OPT4;
    for (uint8_t c = 0; c < CARS; c++) {
        /* Behind the hostages: the vehicles' and their guns' sprites. */
        uint8_t s = SPR_TANK_START + c;
        if (!car_out(c)) {
            spr_hide(s);
            continue;
        }
        uint16_t img = XRAM_IMG_GUNCAR;
        if (c == CAR_LOCO) {
            img = XRAM_IMG_LOCO;
            /* Its wheels turn by swapping two colors. */
            uint8_t phase = (train_px >> 3) & 1;
            if (phase != wheels) {
                wheels = phase;
                uint16_t c[2];
                c[phase] = COLOR_FROM_RGB8(128, 138, 148) | COLOR_ALPHA_MASK;
                c[!phase] = COLOR_FROM_RGB8(18, 18, 24) | COLOR_ALPHA_MASK;
                xram0_write(PAL_ADDR(PAL_TANK) + 14 * 2, c, sizeof(c));
            }
        } else if (c >= CAR_PRISON) {
            img = XRAM_IMG_PRISONCAR + (compounds[TRAIN_CAR].breached ? PRISONCAR_FRAME_BYTES : 0);
            opt = c == CAR_PRISON ? OPT4 : OPT4_FLIP;
        }
        spr_place(s, img, PAL_TANK, WH(car_w[c], LOCO_H), opt, car_x(c) - cam, TRAIN_TOP);
    }
    /* In front of the hostages: the gun, then the side of a tunnel it is going into. */
    if (gun_clear() && (!train.gun_out || (train.gun_out <= GUN_WARN && (frame_count & 8)))) {
        spr_place(SPR_BALLOON_START, XRAM_IMG_TRAINGUN + (uint8_t)abs(gun.gun) * TRAINGUN_FRAME_BYTES, 0,
                  WH(TRAINGUN_W, TRAINGUN_H), MODE5_2BPP | (gun.gun > 0 ? MODE5_HFLIP : 0),
                  pivot_x(&gun) - cam - (gun.gun > 0 ? 2 : TRAINGUN_W - 3), veh.pivot_y - (TRAINGUN_H - 3));
        spr[SPR_BALLOON_START].palette_ptr = TEXT_PAL_GUN;
    } else {
        spr_hide(SPR_BALLOON_START);
    }
    batteries_render(cam);
    jet_render(cam);
    beam_render(cam);
    bool west = cam < TUNNEL_WEST_X + PORTAL_W;
    spr_place(SPR_BALLOON_START + 1, XRAM_IMG_PORTAL, PAL_BALLOON, WH(PORTAL_W, PORTAL_H),
              MODE5_2BPP | (west ? MODE5_HFLIP : 0), (west ? TUNNEL_WEST_X : TUNNEL_EAST_X) - cam,
              GROUND_LINE - PORTAL_H);
}
