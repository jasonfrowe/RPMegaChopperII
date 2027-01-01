#ifndef GAME_HOSTAGES_H
#define GAME_HOSTAGES_H

#include <stdint.h>
#include <stdbool.h>

/* Hostages out in the snow. Those aboard are only counted (cargo_count),
 * and take no slot. */
#define MAX_ACTIVE_HOSTAGES 16
#define MAX_WAITING 12 /* out of the prisons, all together: the other slots are for letting passengers off */
#define OUT_AT_ONCE 4  /* out of one prison */

typedef enum
{
    H_INACTIVE,
    H_OUT,     /* out of the prison: waiting, or running for a low chopper */
    H_TO_BASE, /* let off at home, running for the door */
    H_WAVE,    /* the last one off, waving at the door before going in */
    H_CLIMB,   /* counted aboard, its picture still climbing in */
    H_FALL,    /* lost: its picture falls and lies there a moment */
} hostage_state_t;

typedef struct
{
    hostage_state_t state;
    int32_t world_x; /* subpixels, left edge of the 16-pixel sprite */
    int16_t door;    /* the door it came out of: its middle, world x */
    uint8_t spot;    /* where it waits: the order it came out in */
    uint8_t pose;    /* the frame to show; HP_FLIP turns it round */
    uint8_t timer;   /* runs through the pictures of what it is doing */
    uint8_t doing;   /* running, waving or waiting */
    uint8_t still;   /* frames since it last moved */
    int8_t move;     /* -1, 0 or 1: how it moved last frame */
    bool left;       /* facing left */
} hostage_t;

extern hostage_t hostages[MAX_ACTIVE_HOSTAGES];

/* Out in the snow, and able to be hurt? */
static inline bool hostage_on_foot(const hostage_t *h)
{
    return h->state != H_INACTIVE && h->state < H_CLIMB;
}

void hostages_init(void);
/* A hostage steps out of prison `home`'s door at world x, if it can. */
bool hostages_spawn(uint8_t home, int16_t x);
/* How many are out of the door at world x. */
uint8_t hostages_out(int16_t door);
void hostages_update(void);
void hostages_render(void);
/* A cannon shot, or a falling shell, at world (x, y): kills a hostage there. */
bool hostages_check_hit(int16_t x, int16_t y);
/* A worm bursting up, or ice breaking, at world x: every hostage on foot within `reach` of
 * it is lost. True if it got any. */
bool hostages_eaten(int16_t x, uint8_t reach);

#endif /* GAME_HOSTAGES_H */
