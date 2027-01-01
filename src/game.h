#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>
#include "gen/assets.h"

#define SCREEN_W 320
#define SCREEN_H 240
#define HUD_H 24

#define SUBPIXEL_BITS 4
#define ONE_PIXEL (1 << SUBPIXEL_BITS)
#define TO_SUB(px) ((int32_t)(px) << SUBPIXEL_BITS)
#define FROM_SUB(sub) ((int16_t)((sub) >> SUBPIXEL_BITS))

#define WORLD_MAX_X (WORLD_W_PX - SCREEN_W)
#define CAMERA_MAX_X TO_SUB(WORLD_MAX_X)

/* The chopper's box is CHOPPER_W x CHOPPER_H; its skids are its bottom row.
 * Landed, the skids rest on the snow's surface. */
#define GROUND_Y (GROUND_LINE - CHOPPER_H + 1)
#define GROUND_Y_SUB TO_SUB(GROUND_Y)
#define CEILING_Y 26 /* just under the status bar */
#define CEILING_Y_SUB TO_SUB(CEILING_Y)

/* Where things stand: the top row of their sprite. */
#define HOSTAGE_Y (GROUND_LINE - 14)
#define TANK_Y (GROUND_LINE - TANK_H + 2)

/* Home base. The chopper starts and unloads on the helipad. */
#define CHOPPER_START_X ((HOME_PAD_X0 + HOME_PAD_X1 - CHOPPER_W) / 2)
#define HOME_PAD_MIN_X (HOME_PAD_X0 - 8)
#define HOME_PAD_MAX_X (HOME_PAD_X1 - CHOPPER_W + 8)

/* The left column of each prison, west to east: this level's. 0: it is a
 * car of a train, which keeps its door_x up to date and opens it (foes4.c). */
extern uint8_t compound_cols[NUM_COMPOUNDS];
#define ON_RAILS(i) (!compound_cols[i])
/* A compound's door, in world pixels. */
extern int16_t door_x[NUM_COMPOUNDS];
#define DOOR_X(i) (door_x[i])
#define DOOR_TOP (GROUND_LINE - DOOR_H * 16)
/* Its concrete block, which stops shots. */
#define BUNKER_X0(i) (door_x[i] - (DOOR_COL - 2) * 16)
#define BUNKER_X1(i) (door_x[i] + (9 - DOOR_COL) * 16)
#define BUNKER_TOP (GROUND_LINE - 58)

/* Tank shells fall back under this gravity (subpixels per frame, each
 * frame) and climb at most FLAK_PEAK px, about to screen row 90, so they
 * can't reach a chopper flying in the upper half of the sky. */
#define FLAK_GRAVITY 2
#define FLAK_PEAK 100

/* A bomb dropped from more than this above landed height reaches tank depth. */
#define BOMB_DEEP_HEIGHT 60

/* East of the border flag nothing attacks: the home base is safe, as in
 * Choplifter. It stands about halfway between the last prison and home. */
#define SAFE_LINE BORDER_X

/* Camera dead zone, as screen x of the chopper's left edge: the screen
 * scrolls only once the chopper leaves the 80 pixels around the middle,
 * and stops at the ends of the world, as in the original game. */
#define SCROLL_LEFT_EDGE (SCREEN_W / 2 - 40)
#define SCROLL_RIGHT_EDGE (SCREEN_W / 2 + 40 - CHOPPER_W)

/* Flight */
#define TURN_HALF 8 /* frames from facing one side to facing the screen: a turn is twice that */
#define MAX_SPEED (2 * ONE_PIXEL + 8) /* 2.5 px/frame */
#define ACCEL_RATE 1
#define FRICTION_RATE 1
#define GRAVITY_SPEED 6
#define CLIMB_SPEED 20
#define DIVE_SPEED 28

#define MAX_CARGO 16
/* A chopper's load, made up again on the helipad. */
#define MAX_ROUNDS 60
#define MAX_BOMBS 8
#define TOTAL_HOSTAGES 64 /* in every level, shared out by level->hostages */
#define STARTING_LIVES 3
#define EXTEND_EVERY 40 /* hostages brought home for an extra chopper */

typedef enum
{
    GS_TITLE,
    GS_PLAY,
    GS_PAUSE,
    GS_LEVEL_CLEAR,
    GS_GAMEOVER,
    GS_HISCORE
} game_state_t;

typedef enum
{
    FACING_LEFT = -1,
    FACING_RIGHT = 1
} chopper_heading_t;

extern game_state_t gstate;
extern uint32_t score;
extern uint8_t lives;
extern uint8_t current_level;
extern uint8_t saved_count;
extern uint8_t lost_count;
extern uint8_t cargo_count;
extern int32_t camera_x; /* subpixels */
extern uint16_t game_timer;
extern uint8_t frame_count;

void rng_seed(uint16_t seed);
uint16_t rng_next(void);
uint8_t rng_range8(uint8_t min, uint8_t max);
/* A coin toss, from the top bit (the low bits of the generator are the
 * weakest, and the game draws numbers in the same order every frame). */
static inline bool rng_coin(void)
{
    return rng_next() >> 15;
}

void add_score(uint16_t pts);
/* One is brought home: the points, and every so many an extra chopper. */
void hostage_home(void);
/* Between the parts of a long load: keeps the music playing. */
void load_tick(void);

/* World x to screen x. */
static inline int16_t screen_x(int16_t wx)
{
    return wx - FROM_SUB(camera_x);
}

#endif /* GAME_H */
