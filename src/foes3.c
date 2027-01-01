/* Level 3, the strait: hovercraft, fast but slow to turn; a gunship that
 * comes for a chopper flying high; and ice too thin to sit on for long. */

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
#include "xram.h"

/* An overlay: see overlay.ld and foes.h. */
#pragma clang section text=".ovl3.text" rodata=".ovl3.rodata"

/* --- Hovercraft ------------------------------------------------------------ */
#define HOVER_Y (GROUND_LINE - HOVER_H + 1)
#define HOVER_SPEED 28        /* subpixels per frame, flat out: 1.75 px (a jeep 1.5, the chopper 2.5) */
#define HOVER_PATROL_SPEED 16
#define HOVER_POST 140
/* Its gun is only for a low chopper: 60 px up it is out of reach. */
#define HOVER_RANGE 64        /* px across from the chopper */
#define HOVER_REACH 50        /* px up to its middle */
#define HOVER_ROUND_LIFE 13   /* frames: 52 px */
#define HOVER_PIVOT_X 23      /* from the front, on the deck behind the cabin */

ENTRY void foes3_aim(tank_t *t, int16_t ccx)
{
    mg_aim(t, ccx);
}

ENTRY void foes3_fire(tank_t *t, bool view, bool chasing, int16_t to_chopper, int16_t ccx)
{
    mg_fire(t, view, chasing, to_chopper, ccx);
}

/* --- The gunship ------------------------------------------------------------ */
/* It comes for a chopper that stays up high, as level 1's jets do, but it
 * stays: it keeps off to one side, matches the chopper's height, and fires
 * straight ahead when it has it. It climbs and dives slower than the
 * chopper, and gives up on one that stays low. Three hits bring it down. */
#define GS_AIR_ZONE GS_FLOOR  /* the chopper's top above this row is "up high": just out of the hovercraft's reach */
#define GS_AIR_WAIT 90        /* frames up there before it is sent */
#define GS_WARN_TIME 60
#define GS_AGAIN 900          /* frames after one leaves or is shot down before the next */
#define GS_AGAIN_LAP 540      /* from the second time round */
#define GS_STANDOFF 112       /* px from the chopper, middle to middle */
#define GS_SPEED 38           /* subpixels per frame, across */
#define GS_CLIMB 13           /* and up or down */
#define GS_FLOOR 128          /* its top never goes below this row */
#define GS_LOW_WAIT 100       /* frames the chopper stays low before it gives up */
#define GS_HITS 3
#define GS_SHOT_SPEED 72
#define GS_BURST 3
#define GS_BURST_GAP 8
#define GS_RELOAD 70
#define GS_SIGHTS 7           /* px off the chopper's height it will fire at */
#define GS_TURN 10            /* frames */

enum
{
    GSHIP_OFF,
    GSHIP_WARN,
    GSHIP_HUNT,
    GSHIP_LEAVE
};

/* Frame pairs in gunship.png; +1 is the other rotor phase. */
enum
{
    GF_LEVEL = 0,
    GF_NOSE_DOWN = 2,
    GF_TURN = 4
};

static struct
{
    uint8_t state;
    int32_t x; /* subpixels, its middle */
    int16_t y; /* subpixels, its top */
    int8_t vx;
    int8_t dir; /* the way it faces */
    uint8_t turn;
    uint8_t hits;
    uint8_t low;
    uint8_t burst, cooldown;
    uint8_t timer;
    uint16_t again;
} gs;
static uint8_t loiter_high;

static void gunship_gone(void)
{
    gs.state = GSHIP_OFF;
    gs.again = level_lap ? GS_AGAIN_LAP : GS_AGAIN;
    loiter_high = 0;
}

static void gunship_fire(void)
{
    if (gs.burst)
        gs.burst--;
    else
        gs.burst = GS_BURST - 1;
    gs.cooldown = gs.burst ? GS_BURST_GAP : GS_RELOAD;
    ebullet_spawn(FROM_SUB(gs.x) + gs.dir * 18 - 4, FROM_SUB(gs.y) + 13, gs.dir * GS_SHOT_SPEED, 0, EB_SHOT);
    sfx_enemy(SFX_VULCAN, SFX_PRI_FIRE);
}

static void update_gunship(int16_t ccx, int16_t ccy, bool safe)
{
    int16_t top = FROM_SUB(chopper_y);
    bool prey = player_alive() && !safe;
    if (gs.state == GSHIP_OFF) {
        if (gs.again) {
            gs.again--;
            return;
        }
        if (compounds_breached() < level->air_trigger || !prey || top >= GS_AIR_ZONE) {
            loiter_high = 0;
            return;
        }
        if (++loiter_high < GS_AIR_WAIT)
            return;
        gs.state = GSHIP_WARN;
        gs.timer = GS_WARN_TIME;
        gs.dir = rng_coin() ? 1 : -1; /* the way it will be facing: right if it comes from the west */
        msg_flash(gs.dir > 0 ? "GUNSHIP FROM THE WEST!" : "GUNSHIP FROM THE EAST!", C_RED, GS_WARN_TIME + 30);
        sfx_enemy(SFX_WARNING, SFX_PRI_EVENT);
        return;
    }
    if (gs.state == GSHIP_WARN) {
        if (--gs.timer)
            return;
        gs.state = GSHIP_HUNT;
        gs.x = camera_x + (gs.dir > 0 ? -TO_SUB(GUNSHIP_W) : TO_SUB(SCREEN_W + GUNSHIP_W));
        gs.y = (int16_t)chopper_y;
        gs.vx = 0;
        gs.hits = 0;
        gs.low = 0;
        gs.turn = 0;
        gs.burst = 0;
        gs.cooldown = GS_RELOAD;
        return;
    }

    int16_t x = FROM_SUB(gs.x);
    int16_t dx = ccx - x;
    int8_t want = 0;
    if (gs.state == GSHIP_HUNT) {
        gs.low = top > GS_FLOOR ? gs.low + 1 : 0;
        if (!prey || gs.low > GS_LOW_WAIT) {
            gs.state = GSHIP_LEAVE;
            gs.dir = dx > 0 ? -1 : 1;
            return;
        }
        /* Face it; and hold off to the side it is on. */
        int8_t face = dx > 0 ? 1 : -1;
        if (gs.turn) {
            gs.turn--;
        } else if (face != gs.dir && abs(dx) > 8) {
            gs.dir = face;
            gs.turn = GS_TURN;
        }
        int16_t off = dx - gs.dir * GS_STANDOFF;
        want = off > 8 ? 1 : (off < -8 ? -1 : 0);
        if (x > SAFE_LINE - 40)
            want = -1; /* it doesn't cross the border */
        int16_t dy = (int16_t)chopper_y - gs.y;
        int8_t climb = dy > GS_CLIMB ? GS_CLIMB : (dy < -GS_CLIMB ? -GS_CLIMB : (int8_t)dy);
        gs.y += climb;
        if (gs.y > TO_SUB(GS_FLOOR))
            gs.y = TO_SUB(GS_FLOOR);

        if (gs.cooldown) {
            gs.cooldown--;
        } else if (gs.burst || (!gs.turn && abs(dy) < TO_SUB(GS_SIGHTS) && abs(dx) < 150)) {
            gunship_fire();
        }
        if (player_alive() && abs(dx) < 26 && abs(FROM_SUB(gs.y) + GUNSHIP_H / 2 - ccy) < 13) {
            /* They fly into each other. */
            explosion_spawn(x, FROM_SUB(gs.y) + 8, true);
            gunship_gone();
            player_kill();
            return;
        }
    } else {
        /* Away from the chopper, and up. */
        want = gs.dir;
        gs.y -= GS_CLIMB;
        int16_t sx = screen_x(x);
        if (sx < -GUNSHIP_W || sx > SCREEN_W + GUNSHIP_W || gs.y < TO_SUB(HUD_H - GUNSHIP_H)) {
            gunship_gone();
            return;
        }
    }
    int8_t go = want * GS_SPEED;
    if (gs.vx != go)
        gs.vx += gs.vx < go ? 1 : -1;
    gs.x += gs.vx;
}

static bool gunship_hit(int16_t x, int16_t y, uint8_t hits)
{
    if (gs.state < GSHIP_HUNT || abs(x - FROM_SUB(gs.x)) >= 18)
        return false;
    int16_t dy = y - FROM_SUB(gs.y);
    if (dy < 3 || dy > GUNSHIP_H)
        return false;
    gs.hits += hits;
    if (gs.hits < GS_HITS) {
        add_score(50);
        sfx_enemy(SFX_EXPLODE, SFX_PRI_DESTROY);
        return true;
    }
    add_score(400);
    explosion_spawn(FROM_SUB(gs.x), FROM_SUB(gs.y) + GUNSHIP_H / 2, true);
    gunship_gone();
    return true;
}

/* --- Thin ice ---------------------------------------------------------------- */
/* All of the strait west of the border is ice that holds a landed chopper
 * only for a while. The stretch under it cracks, cracks more, and breaks:
 * the chopper is lost, and so is every hostage on that stretch. Lifting off
 * in time and landing a little way along is the answer. Cracks heal slowly
 * once the chopper is off, and a hole freezes over; until it does, nobody can
 * walk there, and landing in it is a crash. */
#define ICE_STRETCHES 3
#define ICE_LOAD 3            /* weight added a frame; healing takes 1 off */
#define ICE_LOAD_LAP 4        /* from the second time round */
#define ICE_CRACK1 (150 * ICE_LOAD) /* 2.5 s */
#define ICE_CRACK2 (270 * ICE_LOAD) /* 4.5 s */
#define ICE_BREAK (390 * ICE_LOAD)  /* 6.5 s */
#define ICE_HOLE_TIME 480     /* frames until a hole freezes over */
#define ICE_REACH (ICE_COLS * 8) /* px either side of a stretch's middle */
#define ICE_EAST (SAFE_LINE - 80) /* solid ground from here */

static const uint8_t ice_tiles[4][ICE_COLS] = ICE_TILES;

/* Stretches the chopper has been on. */
static struct
{
    uint8_t stage;  /* 0 sound and not in use, 1 taken, 2 and 3 cracked, 4 a hole */
    uint8_t col;
    uint16_t load;  /* or, a hole: frames left */
    uint8_t whole[2][ICE_COLS]; /* its own tiles */
} ice[ICE_STRETCHES];

static uint16_t ice_map(uint8_t i, uint8_t row)
{
    return XRAM_MAP_FG + (ICE_ROW + row) * FG_MAP_COLS + ice[i].col;
}

static int16_t ice_middle(uint8_t i)
{
    return ice[i].col * 16 + ICE_REACH;
}

static void ice_draw(uint8_t i, uint8_t stage)
{
    if (ice[i].stage == stage)
        return;
    ice[i].stage = stage;
    xram0_write(ice_map(i, 0), stage > 1 ? ice_tiles[stage - 2] : ice[i].whole[0], ICE_COLS);
    xram0_write(ice_map(i, 1), stage == 4 ? ice_tiles[3] : ice[i].whole[1], ICE_COLS);
}

static void ice_init(void)
{
    /* Any still cracked are from this level: its tiles, wherever they are, go back. */
    for (uint8_t i = 0; i < ICE_STRETCHES; i++)
        if (ice[i].stage)
            ice_draw(i, 0);
}

/* The stretch the chopper is standing on. */
static uint8_t ice_under(int16_t ccx)
{
    uint8_t slot = 0;
    for (uint8_t i = 0; i < ICE_STRETCHES; i++) {
        if (ice[i].stage && abs(ice_middle(i) - ccx) <= ICE_REACH)
            return i;
        if (ice[slot].stage && (!ice[i].stage || ice[i].load < ice[slot].load))
            slot = i;
    }
    /* A new one, in the place of the one that is cracked least, clear of the
     * rest: past the edge of what is cracked is always sound ice. */
    if (ice[slot].stage)
        ice_draw(slot, 0);
    int16_t left = ccx - ICE_REACH + 8;
    uint8_t col = left < 0 ? 0 : (uint8_t)(left >> 4);
    for (uint8_t i = 0; i < ICE_STRETCHES; i++) {
        int16_t d = (int16_t)col - ice[i].col;
        if (ice[i].stage && abs(d) < ICE_COLS) {
            if (d < 0 && ice[i].col < ICE_COLS)
                return i;
            col = d < 0 ? ice[i].col - ICE_COLS : ice[i].col + ICE_COLS;
        }
    }
    for (uint8_t i = 0; i < ICE_STRETCHES; i++)
        if (ice[i].stage && abs((int16_t)col - ice[i].col) < ICE_COLS)
            return i; /* wedged between two: it leans on one of them */
    ice[slot].col = col;
    ice[slot].load = 0;
    ice[slot].stage = 1;
    xram0_read(ice[slot].whole[0], ice_map(slot, 0), ICE_COLS);
    xram0_read(ice[slot].whole[1], ice_map(slot, 1), ICE_COLS);
    return slot;
}

static void ice_break(uint8_t i)
{
    int16_t mid = ice_middle(i);
    for (uint8_t k = 0; k < ICE_STRETCHES; k++)
        if (ice[k].stage == 4) { /* one hole at a time: the last one has frozen */
            ice_draw(k, 0);
        }
    ice_draw(i, 4);
    ice[i].load = ICE_HOLE_TIME;
    hole_x = mid;
    small_explosion_spawn(mid - 16, GROUND_LINE - 2);
    small_explosion_spawn(mid + 14, GROUND_LINE - 4);
    sfx_enemy(SFX_ICE_BREAK, SFX_PRI_TOP);
    if (hostages_eaten(mid, ICE_REACH))
        msg_flash("THE ICE BROKE UNDER THE HOSTAGES!", C_RED, 120);
    else
        msg_flash("THE ICE BROKE!", C_RED, 90);
}

static void update_ice(int16_t ccx)
{
    uint8_t on = 0xFF;
    if (player_alive() && chopper_is_landed && ccx < ICE_EAST)
        on = ice_under(ccx);
    for (uint8_t i = 0; i < ICE_STRETCHES; i++) {
        uint8_t stage = ice[i].stage;
        if (!stage)
            continue;
        if (stage == 4) {
            if (i == on)
                player_kill();
            if (!--ice[i].load) {
                hole_x = 0;
                ice[i].load = ICE_CRACK2 - 1;
                ice_draw(i, 2);
            }
            continue;
        }
        if (i == on)
            ice[i].load += level_lap ? ICE_LOAD_LAP : ICE_LOAD;
        else if (ice[i].load)
            ice[i].load--;
        if (ice[i].load >= ICE_BREAK) {
            ice_break(i);
            player_kill();
            continue;
        }
        uint8_t now = ice[i].load >= ICE_CRACK2 ? 3 : (ice[i].load >= ICE_CRACK1 ? 2 : (ice[i].load ? 1 : 0));
        if (now > stage && now > 1) {
            sfx_enemy(SFX_ICE_CRACK, SFX_PRI_EVENT);
            if (now == 2)
                msg_flash("THE ICE IS CRACKING!", C_ORANGE, 100);
            else
                msg_flash("IT'S GIVING WAY - LIFT OFF!", C_RED, 120);
        }
        ice_draw(i, now);
    }
}

/* --------------------------------------------------------------------------- */

ENTRY void foes3_init(vehicle_t *v)
{
    static const vehicle_t hover = {
        .w = HOVER_W, .h = HOVER_H, .y = HOVER_Y,
        .speed = HOVER_SPEED, .patrol = HOVER_PATROL_SPEED, .post = HOVER_POST, .glides = true, .points = 200,
        .range = HOVER_RANGE, .reach = HOVER_REACH,
        .pivot_l = HOVER_PIVOT_X, .pivot_r = HOVER_W - 1 - HOVER_PIVOT_X, .pivot_y = HOVER_Y + 6,
        .anim = 2, .pal = PAL_HOVER, .img = XRAM_IMG_HOVER, .frame_bytes = HOVER_FRAME_BYTES,
        .gun_w = HOVERGUN_W, .gun_img = XRAM_IMG_HOVERGUN, .gun_bytes = HOVERGUN_FRAME_BYTES,
        .from_west = "HOVERCRAFT FROM THE WEST!", .from_east = "HOVERCRAFT FROM THE EAST!",
    };
    *v = hover;
    mg_life = HOVER_ROUND_LIFE;
    mg_reload = MG_RELOAD;
    mg_chance = TANK_FIRE_CHANCE;
    gs.state = GSHIP_OFF;
    gs.again = 0;
    loiter_high = 0;
    ice_init();
}

ENTRY void foes3_update(int16_t ccx, int16_t ccy, bool safe)
{
    update_gunship(ccx, ccy, safe);
    update_ice(ccx);
}

ENTRY void foes3_bomb(int16_t x)
{
    (void)x;
}

ENTRY bool foes3_bomb_falling(int16_t x, int16_t y)
{
    return gunship_hit(x, y, GS_HITS);
}

ENTRY bool foes3_hit(int16_t x, int16_t y)
{
    if (y >= HOVER_Y + 2 && y < GROUND_LINE && vehicles_hit(x, HOVER_W / 2))
        return true;
    return gunship_hit(x, y, 1);
}

ENTRY bool foes3_seen(int16_t *x, int16_t *height)
{
    *x = FROM_SUB(gs.x);
    *height = GROUND_Y - FROM_SUB(gs.y);
    return gs.state >= GSHIP_HUNT;
}

ENTRY void foes3_render(int16_t cam)
{
    if (gs.state < GSHIP_HUNT) {
        spr_hide(SPR_JET_START);
        return;
    }
    uint8_t f = ((frame_count >> 1) & 1);
    if (gs.state == GSHIP_HUNT && gs.turn)
        f += GF_TURN;
    else if (gs.vx * gs.dir > GS_SPEED / 2)
        f += GF_NOSE_DOWN;
    spr_place(SPR_JET_START, XRAM_IMG_GUNSHIP + f * GUNSHIP_FRAME_BYTES, PAL_GUNSHIP, WH(GUNSHIP_W, GUNSHIP_H),
              gs.dir > 0 ? OPT4_FLIP : OPT4, FROM_SUB(gs.x) - GUNSHIP_W / 2 - cam, FROM_SUB(gs.y));
}
