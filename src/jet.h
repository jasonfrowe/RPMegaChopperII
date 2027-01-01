/* The jet, on levels 1 and 4. Not a header like the others: code, which each
 * of foes1.c and foes4.c includes to have its own copy in its overlay. The
 * picture's address is JET_IMG, if it isn't level 1's. */

#ifndef JET_IMG
#define JET_IMG XRAM_IMG_JET
#endif

#define JET_WARN_TIME 90      /* frames of warning before a jet arrives */
#define JET_GROUND_WAIT 120   /* frames landed before a bomber may come */
#define JET_AIR_WAIT 180      /* frames up high before a fighter may come */
#define JET_AIR_ZONE 85       /* "up high": chopper's top above this screen row */
#define JET_SPEED 4           /* px per frame: whole ones, so that 16 bits do for everything here */
#define JET_CLIMB 2           /* px per frame, leaving */
#define JET_BOMBER_HEIGHT 80  /* px above landed height */
#define JET_STICK 3           /* bombs in a stick, JET_STICK_GAP frames apart */
#define JET_STICK_GAP 4
#define JET_BOMB_SPEED 2
#define JET_SHOT_RANGE 100
#define JET_SHOT_SPEED TO_SUB(6)

enum
{
    JET_OFF,
    JET_WARN,   /* on its way: a marker blinks at the edge it will come from */
    JET_ATTACK,
    JET_LEAVE
};

typedef struct
{
    uint8_t state;
    bool bomber;
    int16_t x; /* left edge */
    int16_t y;
    int8_t dir;
    uint8_t timer;
    uint8_t bombs; /* dropped so far in this run's stick */
} jet_t;

static jet_t jet;
static uint16_t loiter_ground, loiter_air;
static bool radar_warned;

static void jet_init(void)
{
    jet.state = JET_OFF;
    loiter_ground = loiter_air = 0;
    radar_warned = false;
}

static void update_jet(int16_t ccx, bool safe)
{
    jet_t *j = &jet;
    if (j->state == JET_OFF) {
        if (compounds_breached() < level->air_trigger)
            return;
        if (safe) {
            loiter_ground = loiter_air = 0;
            return;
        }
        bool go = false;
        if (chopper_y >= GROUND_Y_SUB) {
            if (++loiter_ground > JET_GROUND_WAIT && rng_range8(0, 99) < 2) {
                go = true;
                j->bomber = true;
            }
        } else {
            loiter_ground = 0;
        }
        if (FROM_SUB(chopper_y) < JET_AIR_ZONE) {
            /* Halfway there, a first warning to get low. */
            if (++loiter_air > JET_AIR_WAIT / 2 && !radar_warned) {
                radar_warned = true;
                msg_flash("ENEMY RADAR HAS YOU - GET LOW!", C_ORANGE, 120);
            }
            if (loiter_air > JET_AIR_WAIT && rng_range8(0, 99) < 2) {
                go = true;
                j->bomber = false;
            }
        } else {
            loiter_air = 0;
            radar_warned = false;
        }
        if (!go)
            return;
        loiter_ground = loiter_air = 0;
        radar_warned = false;
        /* It locks onto the chopper's height now and keeps it, so getting
         * out of the way is the answer to the warning. */
        j->state = JET_WARN;
        j->timer = JET_WARN_TIME;
        j->bombs = 0;
        j->dir = rng_coin() ? 1 : -1;
        j->y = j->bomber ? GROUND_Y - JET_BOMBER_HEIGHT : FROM_SUB(chopper_y) + CHOPPER_H / 2 - JET_H / 2;
        msg_flash("JET INBOUND!", C_RED, JET_WARN_TIME);
        sfx_enemy(SFX_WARNING, SFX_PRI_EVENT);
        return;
    }
    if (j->state == JET_WARN) {
        if (--j->timer)
            return;
        j->state = JET_ATTACK;
        j->x = FROM_SUB(camera_x) + (j->dir > 0 ? -JET_W : SCREEN_W);
        sfx_enemy(SFX_JET_FLYBY, SFX_PRI_EVENT);
        return;
    }

    j->x += j->dir > 0 ? JET_SPEED : -JET_SPEED;
    int16_t jx = j->x;
    int16_t jcx = jx + JET_W / 2;
    int16_t ahead = j->dir > 0 ? ccx - jcx : jcx - ccx; /* how far the chopper is in front */

    if (j->state == JET_ATTACK) {
        if (j->bomber) {
            /* It works out how long a bomb takes to fall to the chopper and
             * how far it carries meanwhile, and lets go of a stick of bombs
             * spread either side of where the chopper will be. */
            if (!j->bombs) {
                int16_t drop = (int16_t)chopper_y + TO_SUB(CHOPPER_H / 2) - TO_SUB(j->y + JET_H / 2 + 6);
                int16_t fall = 0;
                int16_t v = 0;
                uint8_t n = 0;
                while (fall < drop && n < 120) {
                    fall += v;
                    v += JET_BOMB_GRAVITY;
                    n++;
                }
                int16_t carry = JET_BOMB_SPEED * n;
                int16_t lead = FROM_SUB(chopper_vel_x * (int16_t)n);
                if (j->dir < 0)
                    lead = -lead;
                /* Each bomb lands where the jet was when it let go, plus
                 * the carry, so the stick is spaced by how far the jet
                 * flies between them: the first lands one gap short of the
                 * chopper, the middle one on it, the last one gap past. */
                int16_t gap = JET_SPEED * JET_STICK_GAP;
                if (ahead + lead <= carry + gap)
                    j->timer = 0, j->bombs = 1;
            } else {
                j->timer++;
            }
            if (j->bombs && j->timer % JET_STICK_GAP == 0) {
                ebullet_spawn(jcx - 4, j->y + JET_H / 2, j->dir > 0 ? TO_SUB(JET_BOMB_SPEED) : -TO_SUB(JET_BOMB_SPEED), 0, EB_BOMB);
                if (j->bombs == 1)
                    sfx_enemy(SFX_BOMB_DROP, SFX_PRI_EVENT);
                if (++j->bombs > JET_STICK)
                    j->state = JET_LEAVE;
            }
        } else if (abs(ahead) < JET_SHOT_RANGE) {
            ebullet_spawn(j->dir > 0 ? jx + JET_W - 4 : jx - 4, j->y + JET_H / 2 - 2, j->dir > 0 ? JET_SHOT_SPEED : -JET_SHOT_SPEED, 0,
                          EB_SHOT);
            sfx_enemy(SFX_TANK_FIRE, SFX_PRI_FIRE);
            j->state = JET_LEAVE;
        }
    } else {
        j->y -= JET_CLIMB;
    }
    int16_t sx = screen_x(jx);
    if (sx < -JET_W - 8 || sx > SCREEN_W + 8 || j->y < HUD_H - JET_H)
        j->state = JET_OFF;
}

static bool jet_hit(int16_t x, int16_t y)
{
    jet_t *j = &jet;
    if (j->state == JET_OFF || j->state == JET_WARN)
        return false;
    int16_t jcx = j->x + JET_W / 2;
    if (abs(x - jcx) >= 12 + (JET_W - 16) / 2 || abs(y - (j->y + JET_H / 2)) >= 8)
        return false;
    j->state = JET_OFF;
    add_score(300);
    explosion_spawn(jcx, j->y + JET_H / 2, true);
    return true;
}

/* For the map. */
static bool jet_seen(int16_t *x, int16_t *height)
{
    if (jet.state < JET_ATTACK)
        return false;
    *x = jet.x + JET_W / 2;
    *height = GROUND_Y - jet.y;
    return true;
}

static void jet_render(int16_t cam)
{
    if (jet.state >= JET_ATTACK)
        spr_place(SPR_JET_START, JET_IMG + ((frame_count >> 1) & 1) * JET_FRAME_BYTES, PAL_JET, WH(JET_W, JET_H),
                  jet.dir > 0 ? OPT4_FLIP : OPT4, jet.x - cam, jet.y);
    /* The warning: a reticle blinking at the screen edge the jet will come
     * from, at the height it will fly. */
    else if (jet.state == JET_WARN && (frame_count & 8))
        spr_place(SPR_JET_START, XRAM_IMG_TARGET + ((frame_count >> 2) & 1) * TARGET_FRAME_BYTES, PAL_TARGET,
                  WH(16, 16), OPT4, jet.dir > 0 ? 2 : SCREEN_W - 18, jet.y + JET_H / 2 - 8);
    else
        spr_hide(SPR_JET_START);
}
