/* What enemies.c, which has what every level's enemies share, and each
 * level's own (foes1.c, foes2.c, foes3.c, foes4.c) use of each other. */

#ifndef FOES_H
#define FOES_H

#include <stdbool.h>
#include <stdint.h>
#include "enemies.h"
#include "game.h"

/* --- Vehicles: tanks, jeeps... --------------------------------------------- */
#define TANKS_ACTIVE 2        /* moving and shown at once, out of all the zones' */
#define TANKS_PER_BASE 2      /* each prison's zone has two */
#define TANK_SPAWN_DIST 300   /* px from the prison they roll out at, just out of sight */
#define TANK_SPAWN_GAP 180    /* frames between a prison's tanks rolling out (60 in the original) */
#define TANK_TRAVEL 90        /* frames from rolling out to coming into view (measured) */
#define TANK_OFFSCREEN 16     /* px off screen to roll out, wake or go dormant */
#define TANK_RANGE 520        /* px from the chopper within which a rolled-out tank is awake */
#define TANK_ZONE 200         /* px either side of its prison: a tank never leaves this */
#define TANK_PATROL 140       /* px either side of its prison it patrols */
#define TANK_SPOT 180         /* px: how near the chopper must be for a tank to see it */
#define TANK_LOSE 120         /* frames out of sight before a tank gives up the chase */
#define TANK_RESUME 12        /* px the chopper must move off before a parked tank follows */
#define TANK_SPACING 45       /* px behind another tank */
#define TANK_REBUILD 300      /* frames before a prison can roll out a replacement */
/* Frames a tank or jeep holds fire after coming into view. Short (the
 * original's) for a chopper in the air, or one going by low at full speed is
 * past before it fires; long for one on the ground, to give it time to lift off. */
#define FIRST_SHOT_AIR 20
#define FIRST_SHOT_GROUND 120
#define TANK_WARN 90          /* frames before one comes into view that a landed chopper is warned */
#define GUN_LAY 2             /* frames the gun takes to turn by a step */
#define MG_RELOAD 50          /* the jeeps' and the hovercraft's mg_reload */
#define TANK_FIRE_CHANCE 2    /* percent a frame, once reloaded (as in the original) */

/* Every prison's tanks, all the time. A tank is in its prison's garage,
 * out in its zone, or a wreck waiting to be rebuilt. Out in its zone it
 * patrols until it sees the chopper, chases it (never out of the zone),
 * and goes back to patrolling once it loses it. */
enum
{
    T_GARAGE,
    T_OUT,
    T_WRECK
};
enum
{
    M_PATROL,
    M_CHASE,
    M_RETURN /* outside its zone, as when it has just rolled out: drive back in */
};

typedef struct
{
    uint8_t state;
    uint8_t mode;
    bool awake;    /* one of the active tanks just now */
    int16_t x;     /* left edge, while dormant */
    int8_t dir;
    int8_t patrol; /* which way its patrol is heading */
    uint8_t lost;  /* frames since it last saw the chopper */
    uint16_t rebuild;
} zone_tank_t;

/* The tanks moving and shown: TANKS_ACTIVE of them, picked from the zones. */
typedef struct
{
    bool active;
    int32_t x; /* subpixels, left edge */
    bool moving;
    uint8_t base, slot; /* whose: zone[base][slot] */
    uint8_t cooldown;
    uint8_t anim;
    int8_t gun;    /* where it points: 0 up, to 7 steps down to the left (-) or right (+) */
    int8_t want;   /* where it is turning to; it fires when it gets there */
    uint8_t try_aim;  /* a tank tries one launch a frame: the next, */
    int8_t try_best;  /* the best so far, */
    int16_t try_err;  /* and how far off that was */
    bool warned;   /* the landed chopper has been told it is coming */
    bool in_view;  /* on screen: its hold on firing starts when it comes in */
    uint8_t burst; /* a machine gun's rounds still to fire in this burst */
    int8_t vel;    /* one that glides: subpixels per frame */
} tank_t;

#define AIMS 8 /* a gun's angles, straight up to nearly level */

/* What a level's vehicles are like. foes<N>_init() fills it in. */
typedef struct
{
    uint8_t w, h;           /* the sprite; w 0: this level has no vehicles, but its seen() is the first threat */
    int16_t y;              /* its top */
    int8_t speed, patrol;   /* subpixels per frame: chasing, and otherwise */
    uint8_t post;           /* px from its prison it waits, parked; 0: it patrols */
    uint8_t range, reach;   /* a machine gun fires at a chopper this near: px across, and up to its middle */
    bool glides;            /* it slides, like a hovercraft */
    uint8_t points;
    uint8_t pivot_l, pivot_r; /* the gun's pivot, from the left edge, facing left and right */
    int16_t pivot_y;
    uint8_t anim;           /* frames a picture shows, as a shift */
    uint8_t pal;
    uint16_t img, frame_bytes;
    uint8_t gun_w;          /* its gun's frame is square */
    uint16_t gun_img, gun_bytes;
    const char *from_west, *from_east; /* the warnings */
} vehicle_t;

extern vehicle_t veh;
extern tank_t tanks[TANKS_ACTIVE];
extern zone_tank_t zone[NUM_COMPOUNDS][TANKS_PER_BASE];
extern bool opened[NUM_COMPOUNDS]; /* seen breached, so its tanks are due */

int16_t base_x(uint8_t b); /* the middle of its door */
int16_t pivot_x(const tank_t *t);
/* The machine gun, for a level whose vehicles have one: their aim() and fire(). */
void mg_aim(tank_t *t, int16_t ccx);
void mg_fire(tank_t *t, bool view, bool chasing, int16_t to_chopper, int16_t ccx);
extern uint8_t mg_reload, mg_chance; /* least frames between bursts, and then percent a frame: set with the level's vehicles */
void lay_gun(tank_t *t); /* turn its gun a step toward want */
/* A missile launcher (levels 2 and 4), by aim, 35 and 65 degrees: launch speeds, and
 * where the tubes' mouths are from its pivot, at (its width / 2 + 1, 13) in the sprite. */
extern const int8_t launch_vx[2], launch_vy[2], mouth_dx[2], mouth_dy[2];
/* A vehicle at world x (within `reach`) is wrecked. */
bool vehicles_hit(int16_t x, uint8_t reach);

/*
 * Each level's own enemies are in an overlay (overlay.ld): level_enter()
 * loads it with the level's art. Only FOES() may call into one. Every
 * level has all of these:
 *   init(v)       at the start of a level; fills in what its vehicles are like
 *   aim(t, ccx)   a chasing vehicle works out where its gun should point (t->want)
 *   fire(...)     and whether to fire; every frame, for every active one
 *   update(...)   the others
 *   bomb(x)       a bomb bursting on the ground, that no vehicle stopped
 *   bomb_falling, hit(x, y)   a falling bomb's tip, a cannon shot: true if it hit
 *   seen(x, height)           for the map: one that flies or tunnels
 *   render(cam)
 */
#define FOES_DECLARE(n)                                                                     \
    void foes##n##_init(vehicle_t *v);                                                      \
    void foes##n##_aim(tank_t *t, int16_t ccx);                                             \
    void foes##n##_fire(tank_t *t, bool view, bool chasing, int16_t to_chopper, int16_t ccx); \
    void foes##n##_update(int16_t ccx, int16_t ccy, bool safe);                             \
    void foes##n##_bomb(int16_t x);                                                         \
    bool foes##n##_bomb_falling(int16_t x, int16_t y);                                      \
    bool foes##n##_hit(int16_t x, int16_t y);                                               \
    bool foes##n##_seen(int16_t *x, int16_t *height);                                       \
    void foes##n##_render(int16_t cam)
FOES_DECLARE(1);
FOES_DECLARE(2);
FOES_DECLARE(3);
FOES_DECLARE(4);

/* In the overlay's source: keeps a function a call away, where FOES() can find it. */
#define ENTRY __attribute__((noinline))

#endif /* FOES_H */
