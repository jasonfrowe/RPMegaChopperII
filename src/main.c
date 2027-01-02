#include <rp6502.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdlib.h>
#include <unistd.h>
#include "bg.h"
#include "compounds.h"
#include "enemies.h"
#include "fx.h"
#include "game.h"
#include "hiscore.h"
#include "hostages.h"
#include "hud.h"
#include "input.h"
#include "level.h"
#include "music.h"
#include "player.h"
#include "projectiles.h"
#include "sfx.h"
#include "sprites.h"
#include "weather.h"
#include "xram.h"

game_state_t gstate;
uint32_t score;
uint8_t lives;
uint8_t current_level = 1;
uint8_t saved_count;
uint8_t lost_count;
uint8_t cargo_count;
int32_t camera_x;
uint16_t game_timer;
uint8_t frame_count;
volatile uint16_t lag_frames;
volatile uint8_t first_level; /* poked by test scripts: start this many sectors in */

/* A copy of the game's numbers for test scripts to read. The game keeps
 * the real ones in registers between frames, so memory can be stale. */
volatile struct
{
    uint8_t state, cargo, saved, lost, lives, breached;
    uint16_t score;
    uint8_t storm;
    uint8_t inside; /* hostages still in the prisons */
} test_stats;

#define TITLE_WAIT 1200 /* frames the title waits for someone before it shows the high scores */

static uint8_t vs; /* the last vsync seen */
static uint8_t to_extend; /* hostages until the next extra chopper */
static uint32_t clear_bonus = 0;
static uint16_t lfsr_state = 0xACE1u;

void rng_seed(uint16_t seed)
{
    if (seed == 0) seed = 0xACE1u;
    lfsr_state = seed;
}

/* xorshift16 (7, 9, 8). The shift register this replaced handed out each
 * number as the last one shifted right by a bit, so a value tested one
 * way fixed the low bits of the next: a jet that had just passed its 2%
 * roll always came from the right. */
uint16_t rng_next(void)
{
    uint16_t x = lfsr_state;
    x ^= x << 7;
    x ^= x >> 9;
    x ^= x << 8;
    lfsr_state = x;
    return x;
}

uint8_t rng_range8(uint8_t min, uint8_t max)
{
    if (max <= min) return min;
    return min + (uint8_t)(rng_next() % (max - min + 1));
}

void add_score(uint16_t pts)
{
    score += pts;
}

/* Extra choppers are for people brought home, not for points, so there is
 * none to be had by shooting the same tank again and again. */
void hostage_home(void)
{
    saved_count++;
    add_score(250);
    if (!--to_extend) {
        to_extend = EXTEND_EVERY;
        if (lives < 9) {
            lives++;
            msg_flash("EXTRA CHOPPER!", C_CYAN, 120);
            sfx_player(SFX_EXTEND, SFX_PRI_TOP);
        }
    }
}

void load_tick(void)
{
    uint8_t now = ria_vsync();
    if (now == vs)
        return;
    vs = now;
    music_update();
    sfx_update();
}

/* This game, in all its sectors, for the high scores. */
static hs_entry_t game;

/* A sector is over, whichever way. */
static void tally(void)
{
    game.saved += saved_count;
    game.lost += lost_count;
    game.score = score;
}

/* The logo, on the hostage sprites (there are none on the title): for each
 * 64-pixel piece a shadow, a light rim and the face, back to front. */
#define LOGO_X ((SCREEN_W - LOGO_W) / 2)
#define LOGO_Y 28 /* just under the status bar, over the message box's empty top rows */

_Static_assert(sizeof(((xram_layout_t *)0)->img_logo) <= sizeof(((xram_layout_t *)0)->img_hostages),
               "the logo borrows the hostages' pictures too");

/* Fill the pictures the two share. No sprite may be showing them. */
static void load_shared(const char *name)
{
    spr_hide_all();
    spr_commit();
    int fd = open(name, O_RDONLY);
    if (fd < 0)
        return;
    read_xram(XRAM_IMG_HOSTAGES, HOSTAGES_FRAMES * HOSTAGES_FRAME_BYTES, fd);
    close(fd);
}

static void logo_show(void)
{
    static const int8_t off[3][2] = {{2, 2}, {-1, -1}, {0, 0}};
    for (uint8_t pass = 0; pass < 3; pass++)
        for (uint8_t p = 0; p < LOGO_PIECES; p++)
            spr_place(SPR_HOSTAGE_START + pass * LOGO_PIECES + p, XRAM_IMG_LOGO + p * LOGO_PIECE_BYTES, PAL_LOGO,
                      WH(LOGO_PIECE_W, LOGO_H), MODE5_1BPP, LOGO_X + p * LOGO_PIECE_W + off[pass][0],
                      LOGO_Y + off[pass][1]);
    /* Point each pass at its own two colors. */
    for (uint8_t pass = 0; pass < 3; pass++)
        for (uint8_t p = 0; p < LOGO_PIECES; p++)
            spr[SPR_HOSTAGE_START + pass * LOGO_PIECES + p].palette_ptr = PAL_ADDR(PAL_LOGO) + pass * 4;
}

_Static_assert(3 * LOGO_PIECES <= SPR_HOSTAGE_COUNT, "the logo borrows the hostage sprites");

/* The title's level select: left and right choose where a game starts,
 * and the title flies over that level. */
static void title_level(void)
{
    char t[] = "SECTOR 1";
    t[7] = (char)('1' + first_level);
    level_enter(1 + first_level);
    enemies_init(); /* its enemies, for the flags and turrets on view */
    logo_show(); /* loading a level hides every sprite */
    msg_text(15, 5, "<", C_GOLD);
    msg_text(17, 5, t, C_CYAN);
    msg_text(26, 5, "           ", C_WHITE);
    msg_text(26, 5, level->name, C_WHITE);
    msg_text(37, 5, ">", C_GOLD);
}

/* What fire does on the title: up and down choose. */
static bool title_quit;
/* QUIT is there only if a launcher started us: without one, exit() stops a MiSTer, a Pocket, RetroArch or a web page for good */
static bool launched;

static void title_choice(void)
{
    bool on = !(game_timer & 16);
    msg_text(5, 5, on && !title_quit ? ">" : " ", C_GOLD);
    msg_text(7, 5, "START", title_quit ? C_GREY : C_WHITE);
    if (!launched)
        return;
    msg_text(5, 7, on && title_quit ? ">" : " ", C_GOLD);
    msg_text(7, 7, "QUIT", title_quit ? C_WHITE : C_GREY);
}

/* Back to the monitor, or a launcher */
static void quit(void)
{
    music_stop();
    exit(0);
}

static uint8_t pause_choice;

static void pause_draw(void)
{
    static const char *const item[] = {"RESUME", "TITLE SCREEN"};
    for (uint8_t i = 0; i < 2; i++) {
        bool on = i == pause_choice;
        msg_text(12, 3 + 2 * i, on ? ">" : " ", C_GOLD);
        msg_text(14, 3 + 2 * i, item[i], on ? C_WHITE : C_GREY);
    }
}

static void pause_show(void)
{
    msg_clear();
    msg_panel(0, 7, 20);
    msg_center(1, "PAUSED", C_GOLD);
    pause_draw();
}

static void show_hiscores(bool add)
{
    gstate = GS_HISCORE;
    if (add)
        music_stop(); /* not to hang on a note while the table is saved */
    msg_clear();
    hud_map(false);
    spr_hide_all();
    level_overlay(OVERLAY_HISCORE);
    hiscore_open(add ? &game : NULL);
    music_play("ROM:Title.vgm");
    load_tick(); /* the load is no dropped frame */
}

static void enter_title(void)
{
    title_quit = false;
    gstate = GS_TITLE;
    weather_init();
    game_timer = 0;
    load_shared("ROM:logo.bin");
    music_play("ROM:Title.vgm");
    compounds_init();
    hostages_init();
    projectiles_init();

    hud_clear();
    hud_map(false);
    hud_text(5, 0, "HIGH SCORE", C_GOLD);
    hud_num(16, 0, hs_table[0].score, 6, C_WHITE);
    hud_text(24, 0, "SAVED", C_LGREEN);
    hud_num(30, 0, hs_table[0].saved, hs_table[0].saved < 100 ? 2 : (hs_table[0].saved < 1000 ? 3 : 5), C_WHITE);
    hud_text(3, 1, "ARROWS FLY  Z GUN  C BOMB  X TURN", C_GREY);
    msg_clear();
    msg_center(3, "OPERATION NORTHERN LIGHTS", C_AURORA);
    if (first_level >= LEVEL_BANKS)
        first_level = 0;
    title_level();
}

/* After a game, or out of one. */
static void game_left(void)
{
    if (hiscore_worthy(score))
        show_hiscores(true);
    else
        enter_title();
}

static void start_level(uint8_t lvl)
{
    gstate = GS_PLAY;
    game_timer = 0;
    saved_count = 0;
    lost_count = 0;
    cargo_count = 0;
    current_level = lvl;

    game.sectors++;
    spr_hide_all();
    level_enter(lvl);
    vs = ria_vsync(); /* the load is no dropped frame */
    player_init();
    compounds_init();
    hostages_init();
    enemies_init();
    projectiles_init();
    weather_init();

    hud_clear();
    hud_update();
    hud_map(true);
    msg_clear();
    msg_panel(0, 5, 34);
    msg_text(10, 1, "SECTOR", C_GOLD);
    msg_num(17, 1, lvl, lvl < 10 ? 1 : 2, C_GOLD);
    msg_text(20, 1, level->name, C_WHITE);
    msg_center(3, level_theme == THEME_RAIL ? "BOMB THE TRACK TO STOP THE TRAIN" : "SHOOT OR BOMB THE PRISON DOORS", C_AURORA);
    msg_timeout(180);

    music_play(level->music);
}

static void enter_play(void)
{
    score = 0;
    game.saved = game.lost = game.sectors = 0;
    lives = STARTING_LIVES;
    to_extend = EXTEND_EVERY;
    load_shared("ROM:hostages.bin");
    start_level(1 + first_level);
}

static void enter_level_clear(void)
{
    gstate = GS_LEVEL_CLEAR;
    game_timer = 0;
    music_play_once("ROM:Victory.vgm");

    clear_bonus = (uint32_t)saved_count * 200;
    add_score(clear_bonus);
    hud_update(); /* the last rescue and the bonus, now play has stopped */
    tally();
    msg_clear();
    msg_panel(0, 7, 26);
    msg_center(1, "SECTOR CLEAR!", C_GOLD);
    msg_text(9, 3, "HOSTAGES SAVED", C_LGREEN);
    msg_num(26, 3, saved_count, 2, C_WHITE);
    msg_text(28, 3, "/64", C_GREY);
    msg_text(9, 5, "RESCUE BONUS", C_CYAN);
    msg_num(26, 5, clear_bonus, 5, C_WHITE);
}

static void enter_gameover(void)
{
    gstate = GS_GAMEOVER;
    game_timer = 0;
    hud_update();
    tally();
    music_play_once("ROM:Gameover.vgm");
    msg_clear();
    msg_panel(0, 5, 24);
    msg_center(1, "MISSION FAILED", C_RED);
    msg_text(12, 3, "SAVED", C_LGREEN);
    msg_num(21, 3, saved_count, 2, C_WHITE);
    msg_text(23, 3, "/64", C_GREY);
}

/* Things that keep moving in every state: the sky and the snow. */
static void ambience(int16_t cam_dx)
{
    bg_animate(storm);
    snow_update(cam_dx);
    snow_render();
}

int main(void)
{
    launched = ria_attr_get(RIA_ATTR_LAUNCHER) > 0;
    xreg_vga_canvas(CANVAS_320X240);
    level_overlay(OVERLAY_HISCORE); /* the inits are in it */
    input_init();
    bg_init();
    hud_init();
    spr_init();
    music_init();
    sfx_init();
    hiscore_load();
    level_enter(1);
    rng_seed(ria_vsync());
    snow_init();

    enter_title();

    /* Only now do the layers go on: until the first level and the title are
     * in XRAM they would show whatever was there. */
    spr_commit();
    hud_commit();
    bg_show();
    hud_show();

    int16_t last_cam = 0;
    int8_t pan = 1;
    vs = ria_vsync();
    while (1) {
        uint8_t now;
        while ((now = ria_vsync()) == vs)
            ;
        if ((uint8_t)(now - vs) > 1)
            lag_frames++;
        vs = now;

        /* What the last frame computed goes to the VGA right after vsync. */
        spr_commit();
        bg_commit();
        hud_commit();

        music_update();
        sfx_update();
        input_update();
        frame_count++;
        msg_tick();

        switch (gstate) {
        case GS_HISCORE:
        case GS_TITLE:
            /* Drift over the battlefield while the title is up. */
            game_timer++;
            camera_x += pan * 6;
            if (camera_x <= 0 || camera_x >= CAMERA_MAX_X)
                pan = -pan;
            if (gstate == GS_HISCORE) {
                compounds_render();
                uint8_t h = hiscore_update();
                if (h == HS_NAMED) {
                    /* Between two tunes, so that nobody hears it wait for the card. */
                    music_stop();
                    hiscore_save();
                    music_play_once("ROM:Victory.vgm");
                } else if (h == HS_LEAVE) {
                    enter_title();
                }
                break;
            }
            if (in_pressed)
                game_timer = 0;
            if (game_timer > TITLE_WAIT) {
                show_hiscores(false);
                break;
            }
            title_choice();
            enemies_render();
            compounds_render();
            if (in_pressed & (IN_LEFT | IN_RIGHT)) {
                first_level = (uint8_t)((first_level + (in_pressed & IN_LEFT ? LEVEL_BANKS - 1 : 1)) % LEVEL_BANKS);
                title_level();
                sfx_player(SFX_HOSTAGE_BOARD, SFX_PRI_EVENT);
            } else if (launched && (in_pressed & (IN_UP | IN_DOWN))) {
                title_quit = !title_quit;
                sfx_player(SFX_HOSTAGE_BOARD, SFX_PRI_EVENT);
            } else if (launched && (in_pressed & IN_BACK)) { /* it only points there: nobody leaves by accident */
                title_quit = true;
                sfx_player(SFX_HOSTAGE_BOARD, SFX_PRI_EVENT);
            } else if (in_pressed & (IN_OK | IN_START)) {
                if (title_quit)
                    quit();
                enter_play();
            }
            break;

        case GS_PLAY:
            if (in_pressed & IN_START) {
                gstate = GS_PAUSE;
                pause_choice = 0;
                pause_show();
                break;
            }
            game_timer++;
            weather_update();
            player_update();
            compounds_update();
            hostages_update();
            enemies_update();
            projectiles_update();

            player_render();
            compounds_render();
            hostages_render();
            enemies_render();
            projectiles_render();
            if ((frame_count & 3) == 0)
                hud_update();
            else if ((frame_count & 3) == 2)
                hud_map_update();

            if (player_status == PL_RESPAWN_WAIT && lives == 0)
                enter_gameover();
            else if (saved_count + lost_count >= TOTAL_HOSTAGES && cargo_count == 0)
                enter_level_clear();
            break;

        case GS_PAUSE:
            if (in_pressed & (IN_UP | IN_DOWN)) {
                pause_choice ^= 1;
                pause_draw();
                sfx_player(SFX_HOSTAGE_BOARD, SFX_PRI_EVENT);
            } else if ((in_pressed & IN_OK) && pause_choice) {
                tally();
                game_left();
            } else if (in_pressed & (IN_OK | IN_START | IN_BACK)) { /* Start goes on, whatever is chosen */
                gstate = GS_PLAY;
                msg_clear();
            }
            break;

        case GS_LEVEL_CLEAR:
            game_timer++;
            hostages_update();
            hostages_render();
            projectiles_update();
            projectiles_render();
            msg_center(7, (game_timer > 90 && (game_timer & 32)) ? "PRESS FIRE FOR THE NEXT SECTOR" : "", C_WHITE);
            if (game_timer > 90 && (in_pressed & (IN_FIRE | IN_OK | IN_START)))
                start_level(current_level + 1);
            break;

        case GS_GAMEOVER:
            game_timer++;
            projectiles_update();
            projectiles_render();
            msg_center(6, (game_timer > 90 && (game_timer & 32)) ? "PRESS FIRE" : "", C_WHITE);
            if (game_timer > 90 && (in_pressed & (IN_FIRE | IN_OK | IN_START)))
                game_left();
            break;
        }

        test_stats.state = gstate;
        test_stats.cargo = cargo_count;
        test_stats.saved = saved_count;
        test_stats.lost = lost_count;
        test_stats.lives = lives;
        test_stats.score = (uint16_t)score;
        test_stats.storm = storm;
        test_stats.inside = TOTAL_HOSTAGES - compounds_freed();
        {
            uint8_t b = 0;
            for (uint8_t i = 0; i < NUM_COMPOUNDS; i++)
                b |= compounds[i].breached << i;
            test_stats.breached = b;
        }

        int16_t cam = FROM_SUB(camera_x);
        if (gstate != GS_PAUSE) {
            ambience(cam - last_cam);
            bg_update(cam);
        }
        last_cam = cam;
    }
}
