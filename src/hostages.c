#include <rp6502.h>
#include <stdlib.h>
#include "compounds.h"
#include "game.h"
#include "enemies.h"
#include "level.h"
#include "hostages.h"
#include "hud.h"
#include "input.h"
#include "player.h"
#include "projectiles.h"
#include "sfx.h"
#include "sprites.h"
#include "xram.h"

/* The rules are the original game's: see docs/ORIGINAL_GAMEPLAY.md. */

hostage_t hostages[MAX_ACTIVE_HOSTAGES];

#define RUN_SPEED 8          /* subpixels per frame: half a pixel */
#define SIGHT_RANGE 150      /* px: how far off they see a low chopper */
#define SIGHT_HEIGHT 64      /* px above landed height: "low" */
#define ARRIVE 8             /* px: close enough to where it was going */
#define BOARD_RANGE 12       /* px from the chopper's middle */
#define SPACING 12           /* px: never closer than this behind the one ahead */
#define DOOR_CLEAR 8         /* px: the next one waits until the doorway is this clear */
#define CRUSH_HEIGHT 14      /* px above landed height */
#define CRUSH_FRONT 8        /* px either side of the middle, facing the screen */
#define CRUSH_SIDE 15        /* px, facing sideways */
#define UNLOAD_EVERY 30      /* frames */
#define WAVE_TIME 120        /* frames the last one waves at the door */

/* Frames in hostages.png (gtools/chop/people.py) */
#define HF_RUN 0 /* 0-5 */
#define HF_ARMS_UP 6
#define HF_SWEEP 7 /* both arms to the left */
#define HF_HOP 8
#define HF_STAND 9
#define HF_COLD 10
#define HF_CLIMB 11
#define HF_FALL 12
#define HF_DOWN 13
#define HP_FLIP 0x80

enum
{
    DO_RUN,
    DO_WAVE,
    DO_WAIT
};

#define RUN_FRAME 6     /* frames a picture of the run shows: 3 px, what the feet cover */
#define RUN_SETTLE 6    /* frames standing before the run stops, so a short stop doesn't flicker */
#define CLIMB_TIME 12   /* frames */
#define FALL_TIME 10    /* frames falling, */
#define DOWN_TIME 80    /* and until it is gone */

/* Waving: the arms swing from side to side, then a hop or two. */
static const uint8_t wave_poses[8] = {HF_ARMS_UP, HF_SWEEP, HF_ARMS_UP, HF_SWEEP | HP_FLIP,
                                      HF_ARMS_UP, HF_HOP,   HF_ARMS_UP, HF_HOP};
/* Waiting in the cold: looking about, and hugging themselves. */
static const uint8_t wait_poses[8] = {HF_STAND, HF_COLD,           HF_COLD, HF_STAND | HP_FLIP,
                                      HF_STAND, HF_STAND | HP_FLIP, HF_COLD, HF_STAND};

static uint8_t unload_timer;

void hostages_init(void)
{
    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++)
        hostages[i].state = H_INACTIVE;
    unload_timer = 0;
}

static hostage_t *free_slot(void)
{
    uint8_t out = 0;
    hostage_t *slot = 0;
    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++) {
        if (hostages[i].state == H_INACTIVE) {
            if (!slot)
                slot = &hostages[i];
        } else if (hostage_on_foot(&hostages[i])) {
            out++;
        }
    }
    return out + cargo_count < MAX_ACTIVE_HOSTAGES ? slot : 0;
}

/* Where each one waits outside the prison, by the order it came out
 * (0-15): alternately either side of the door, SPACING apart, the first
 * ones furthest out. Each newcomer stops short of those already standing,
 * so nobody has to get past anybody, and the doorway stays clear. (The
 * original had four spots, and its hostages bunched at the door.) */
static int16_t wait_spot(uint8_t home, uint8_t n)
{
    int16_t off = 20 + SPACING * (7 - (n >> 1));
    return DOOR_X(home) + DOOR_W * 8 + ((n & 1) ? off : -off);
}

/* Is world x in the hole in the ice? Nobody walks there. */
static bool in_water(int16_t x)
{
    return hole_x && abs(x - hole_x) < HOLE_REACH;
}

/* On its feet and off, in H_OUT or H_TO_BASE. */
static void set_out(hostage_t *h)
{
    h->pose = HF_RUN;
    h->timer = 0;
    h->doing = DO_RUN;
    h->still = 0;
    h->move = 0;
    h->left = false;
}

bool hostages_spawn(uint8_t home, int16_t x)
{
    if (in_water(x))
        return false;
    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++)
        if (hostage_on_foot(&hostages[i]) && abs(FROM_SUB(hostages[i].world_x) + 8 - x) < DOOR_CLEAR)
            return false;
    hostage_t *h = free_slot();
    if (!h)
        return false;
    h->state = H_OUT;
    h->world_x = TO_SUB(x - 8);
    h->home = home;
    /* From a big prison the 17th on take the first ones' places: by then they have gone. */
    h->spot = (level->hostages[home] - compounds[home].hostages_remaining) & 15;
    set_out(h);
    return true;
}

static void kill(hostage_t *h)
{
    h->state = H_FALL;
    h->timer = 0;
    lost_count++;
    sfx_enemy(SFX_HOSTAGE_DIE, SFX_PRI_TOP);
}

bool hostages_check_hit(int16_t x, int16_t y)
{
    if (abs(y - (HOSTAGE_Y + 8)) >= 7)
        return false;
    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++) {
        hostage_t *h = &hostages[i];
        if (hostage_on_foot(h) && abs(x - (FROM_SUB(h->world_x) + 8)) < 5) {
            kill(h);
            return true;
        }
    }
    return false;
}

bool hostages_eaten(int16_t x, uint8_t reach)
{
    bool got = false;
    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++) {
        hostage_t *h = &hostages[i];
        if (hostage_on_foot(h) && abs(x - (FROM_SUB(h->world_x) + 8)) < reach) {
            kill(h);
            h->state = H_INACTIVE; /* nothing left to fall */
            small_explosion_spawn(FROM_SUB(h->world_x) + 8, HOSTAGE_Y + 8);
            got = true;
        }
    }
    return got;
}

static void saved(hostage_t *h)
{
    h->state = H_INACTIVE;
    saved_count++;
    add_score(250);
    sfx_enemy(SFX_HOSTAGE_SAVED, SFX_PRI_EVENT);
}

/* Is someone within SPACING ahead of h, going its way or standing? Then h
 * waits, and they line up. The one waving at the door doesn't count, and
 * neither does one walking straight at h, or the two would stop face to
 * face for good. */
static bool blocked(hostage_t *h, int8_t dir)
{
    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++) {
        hostage_t *o = &hostages[i];
        if (o == h || !hostage_on_foot(o) || o->state == H_WAVE || o->move == -dir)
            continue;
        int16_t sep = FROM_SUB(o->world_x - h->world_x);
        if (dir > 0 ? (sep > 0 && sep < SPACING) : (sep < 0 && sep > -SPACING))
            return true;
    }
    return false;
}

/* Step toward target; true once within ARRIVE of it. */
static bool walk(hostage_t *h, int16_t target)
{
    int16_t d = target - (FROM_SUB(h->world_x) + 8);
    h->move = 0;
    if (abs(d) <= ARRIVE)
        return true;
    int8_t dir = d > 0 ? 1 : -1;
    h->left = dir < 0;
    if (!blocked(h, dir) && !in_water(FROM_SUB(h->world_x) + 8 + dir * 4)) {
        h->move = dir;
        h->world_x += dir * RUN_SPEED;
    }
    return false;
}

/* Running while it moves; waving to a chopper nearby, or at the base's
 * door; otherwise waiting. Each keeps its own time, so a crowd doesn't
 * move as one. */
static void animate(hostage_t *h, uint8_t i, bool near)
{
    if (h->move)
        h->still = 0;
    else if (h->still < 255)
        h->still++;
    uint8_t doing = h->state == H_WAVE ? DO_WAVE : (h->still < RUN_SETTLE ? DO_RUN : (near ? DO_WAVE : DO_WAIT));
    if (doing != h->doing) {
        h->doing = doing;
        h->timer = doing == DO_RUN ? 0 : i * 23;
    }
    if (doing == DO_RUN) {
        if (h->move && ++h->timer >= RUN_FRAME * 6)
            h->timer = 0;
        h->pose = (HF_RUN + h->timer / RUN_FRAME) | (h->left ? 0 : HP_FLIP);
    } else {
        h->timer++;
        h->pose = doing == DO_WAVE ? wave_poses[(h->timer >> 3) & 7] : wait_poses[h->timer >> 5];
    }
}

void hostages_update(void)
{
    int16_t cx = FROM_SUB(chopper_world_x);
    int16_t ccx = chopper_cx();
    bool landed = player_status == PL_LANDED;
    bool low = player_alive() && chopper_y >= GROUND_Y_SUB - TO_SUB(SIGHT_HEIGHT);
    bool at_home = landed && cx >= HOME_PAD_MIN_X && cx <= HOME_PAD_MAX_X;
    bool crushing = player_alive() && !landed && chopper_y > GROUND_Y_SUB - TO_SUB(CRUSH_HEIGHT) &&
                    !(in_held & IN_UP);
    uint8_t crush = chopper_heading == FACING_FRONT ? CRUSH_FRONT : CRUSH_SIDE;

    /* Let passengers off at home, one every UNLOAD_EVERY frames. The last
     * one off waves at the door before going in. */
    if (at_home && cargo_count) {
        if (++unload_timer > UNLOAD_EVERY) {
            unload_timer = 0;
            for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++) {
                hostage_t *h = &hostages[i];
                if (h->state != H_INACTIVE)
                    continue;
                cargo_count--;
                h->state = H_TO_BASE;
                h->world_x = TO_SUB(ccx - 8);
                h->spot = cargo_count == 0; /* 1: the last one */
                set_out(h);
                sfx_player(SFX_HOSTAGE_BOARD, SFX_PRI_EVENT);
                break;
            }
        }
    } else {
        unload_timer = 0;
    }

    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++) {
        hostage_t *h = &hostages[i];
        if (h->state == H_INACTIVE)
            continue;
        if (!hostage_on_foot(h)) { /* only its picture is left */
            if (++h->timer >= (h->state == H_CLIMB ? CLIMB_TIME : DOWN_TIME) || (h->state == H_CLIMB && !player_alive()))
                h->state = H_INACTIVE;
            continue;
        }
        int16_t hx = FROM_SUB(h->world_x) + 8;

        if (crushing && abs(hx - ccx) < crush) {
            kill(h);
            msg_flash("CAREFUL! YOU LANDED ON A HOSTAGE", C_RED, 120);
            continue;
        }

        bool near = player_alive() &&
                    (abs(hx - ccx) < SIGHT_RANGE || abs(DOOR_X(h->home) + DOOR_W * 8 - ccx) < SIGHT_RANGE);

        switch (h->state) {
        case H_OUT:
            /* They see a low chopper near them, or near their own prison:
             * the ones waiting furthest out come too. */
            if (low && near) {
                /* Run for the chopper; climb aboard once it is down. */
                if (walk(h, ccx) && landed && abs(hx - ccx) < BOARD_RANGE && cargo_count < MAX_CARGO) {
                    h->state = H_CLIMB;
                    h->timer = 0;
                    h->left = ccx < hx;
                    cargo_count++;
                    sfx_player(SFX_HOSTAGE_BOARD, SFX_PRI_EVENT);
                    if (cargo_count == MAX_CARGO)
                        msg_flash("CARGO FULL! FLY THEM HOME", C_GOLD, 150);
                }
            } else {
                walk(h, wait_spot(h->home, h->spot));
            }
            break;

        case H_TO_BASE:
            if (walk(h, HOME_DOOR_X)) {
                if (h->spot) {
                    h->state = H_WAVE;
                    h->spot = 0; /* now counts the time */
                } else {
                    saved(h);
                }
            }
            break;

        case H_WAVE:
            if (++h->spot >= WAVE_TIME)
                saved(h);
            break;

        default:
            break;
        }

        if (hostage_on_foot(h))
            animate(h, i, near);
    }
}

void hostages_render(void)
{
    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++) {
        hostage_t *h = &hostages[i];
        uint8_t idx = SPR_HOSTAGE_START + i;
        uint8_t pose = h->pose;
        int16_t y = HOSTAGE_Y;
        if (h->state == H_CLIMB) {
            /* A step up through the door, well under the rotor, and off
             * with the chopper if it goes. */
            pose = HF_CLIMB | (h->left ? 0 : HP_FLIP);
            y += FROM_SUB(chopper_y) - GROUND_Y - (h->timer >> 2);
        } else if (h->state == H_FALL) {
            pose = (h->timer < FALL_TIME ? HF_FALL : HF_DOWN) | (h->left ? 0 : HP_FLIP);
        }
        if (h->state == H_INACTIVE || (h->state == H_FALL && h->timer > DOWN_TIME - 24 && (h->timer & 4))) {
            spr_hide(idx);
            continue;
        }
        spr_place(idx, XRAM_IMG_HOSTAGES + (uint16_t)(pose & 0x7F) * HOSTAGES_FRAME_BYTES, PAL_HOSTAGE, WH(16, 16),
                  pose & HP_FLIP ? OPT4_FLIP : OPT4, FROM_SUB(h->world_x - camera_x), y);
        if (i % 3 == 1)
            spr[idx].palette_ptr = TEXT_PAL_HOSTAGE2;
    }
}
