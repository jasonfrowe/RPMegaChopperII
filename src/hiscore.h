#ifndef HISCORE_H
#define HISCORE_H

#include <stdbool.h>
#include <stdint.h>

/* The five best games. */
#define HS_ENTRIES 5
#define HS_INITIALS 3

typedef struct
{
    char name[HS_INITIALS];
    uint32_t score;
    uint16_t saved, lost; /* hostages, in the whole game */
    uint8_t sectors;      /* played, the last one too */
} hs_entry_t;

extern hs_entry_t hs_table[HS_ENTRIES];

static inline bool hiscore_worthy(uint32_t pts)
{
    return pts > hs_table[HS_ENTRIES - 1].score;
}

/* The rest is an overlay, in place of a level's enemies:
 * level_overlay(OVERLAY_HISCORE) first. */
void hiscore_load(void);
/* Put the table up. `game`: the game just played, to go into it, or NULL. */
void hiscore_open(const hs_entry_t *game);
enum
{
    HS_SHOWING,
    HS_NAMED, /* the initials are in: time for hiscore_save() */
    HS_LEAVE
};
uint8_t hiscore_update(void); /* every frame */
/* Writing to the card takes a while, and the music waits: not while it plays. */
void hiscore_save(void);

#endif
