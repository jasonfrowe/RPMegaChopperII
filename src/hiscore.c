/* The high scores: the table, and putting initials in it. MegaGammaForce's
 * hiscore.c, with what a rescue pilot's game is worth. */

#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "foes.h"
#include "game.h"
#include "hiscore.h"
#include "hud.h"
#include "input.h"
#include "sfx.h"

hs_entry_t hs_table[HS_ENTRIES];

static uint8_t entry;  /* whose initials are going in, or NONE */
static uint8_t cursor, repeat;
static bool fresh;     /* the table has a new one: it stays a while longer */
static uint16_t timer;
static char last_name[HS_INITIALS] = {'A', 'A', 'A'}; /* the next entry starts from these */

#define NONE 0xFF
#define SHOW 600 /* frames */
#define IN_FORWARD (IN_UP | IN_RIGHT)
#define IN_DIRS (IN_FORWARD | IN_DOWN | IN_LEFT)

/* An overlay: see overlay.ld and foes.h. Strings are arrays, or they would be resident. */
#pragma clang section text=".ovlH.text" rodata=".ovlH.rodata"

static const char file[] = "SAVE:rpmegachopper2.hi";
/* The file: a mark, then the table. */
static const char mark[4] = {'M', 'C', '2', '1'};

static const hs_entry_t defaults[HS_ENTRIES] = {
    {{'A', 'C', 'E'}, 10000, 40, 8, 1}, {{'M', 'A', 'X'}, 8000, 32, 10, 1}, {{'S', 'K', 'Y'}, 6000, 24, 12, 1},
    {{'F', 'O', 'X'}, 4000, 16, 14, 1}, {{'J', 'E', 'T'}, 2000, 8, 16, 1},
};

ENTRY void hiscore_load(void)
{
    char m[sizeof(mark)];
    memcpy(hs_table, defaults, sizeof(defaults));
    int fd = open(file, O_RDONLY);
    if (fd < 0)
        return;
    if (read(fd, m, sizeof(m)) != sizeof(m) || memcmp(m, mark, sizeof(m)) ||
        read(fd, hs_table, sizeof(hs_table)) != sizeof(hs_table))
        memcpy(hs_table, defaults, sizeof(defaults));
    close(fd);
}

ENTRY void hiscore_save(void)
{
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0)
        return;
    (void)write(fd, mark, sizeof(mark));
    (void)write(fd, hs_table, sizeof(hs_table));
    close(fd);
}

/* The panel: its rows 2 to 6 are the entries. */
#define ROW0 2
#define PLACE_COL 3
#define NAME_COL 6
#define SCORE_END 18 /* the last digits' columns */
#define SAVED_END 24
#define LOST_END 29
#define SECTORS_END 35

static void letter(uint8_t col, uint8_t row, char ch, uint8_t fg)
{
    char s[2] = {ch, 0};
    msg_text(col, row, s, fg);
}

/* With no zeros in front. */
static void number(uint8_t end, uint8_t row, uint32_t n, uint8_t fg)
{
    do {
        letter(end--, row, (char)('0' + (uint8_t)(n % 10)), fg);
        n /= 10;
    } while (n);
}

static void put_letter(uint8_t i, bool blank)
{
    letter(NAME_COL + i, ROW0 + entry, blank ? '_' : hs_table[entry].name[i], C_GOLD);
}

static void put_title(void)
{
    static const char best[] = "RESCUE PILOTS", again[] = "PRESS FIRE", new[] = "NEW HIGH SCORE",
                      help[] = "ARROWS LETTER  FIRE NEXT  ESC OR B BACK";
    hud_clear();
    if (entry == NONE) {
        hud_text(13, 0, best, C_GOLD);
        hud_text(15, 1, again, C_GREY);
    } else {
        hud_text(13, 0, new, C_GOLD);
        hud_text(0, 1, help, C_GREY);
    }
}

ENTRY void hiscore_open(const hs_entry_t *game)
{
    static const char head[] = "PILOT   SCORE SAVED LOST SECTORS";
    entry = NONE;
    fresh = game;
    timer = 0;
    cursor = 0;
    repeat = 1;
    if (game) {
        entry = HS_ENTRIES - 1;
        while (entry && game->score > hs_table[entry - 1].score) {
            hs_table[entry] = hs_table[entry - 1];
            entry--;
        }
        hs_table[entry] = *game;
        memcpy(hs_table[entry].name, last_name, HS_INITIALS);
        hiscore_save(); /* in case the power goes before the initials are in */
    }
    put_title();
    msg_clear();
    msg_panel(0, 8, 38);
    msg_text(NAME_COL, 1, head, C_AURORA);
    for (uint8_t e = 0; e < HS_ENTRIES; e++) {
        const hs_entry_t *h = &hs_table[e];
        uint8_t row = ROW0 + e, fg = e == entry ? C_GOLD : C_WHITE;
        letter(PLACE_COL, row, (char)('1' + e), C_GREY);
        for (uint8_t i = 0; i < HS_INITIALS; i++)
            letter(NAME_COL + i, row, h->name[i], fg);
        number(SCORE_END, row, h->score, fg);
        number(SAVED_END, row, h->saved, C_LGREEN);
        number(LOST_END, row, h->lost, C_RED);
        number(SECTORS_END, row, h->sectors, C_CYAN);
    }
}

/* Every direction goes through the letters, repeating while held: up and
 * right forward, down and left back. Only a button enters one or goes back,
 * so a nudge of the stick can't. False when all the initials are in. */
static bool initials(void)
{
    char *n = &hs_table[entry].name[cursor];
    if (in_held & IN_DIRS) {
        bool press = in_pressed & IN_DIRS;
        if (press)
            repeat = 1;
        if (--repeat == 0) {
            repeat = press ? 20 : 6;
            /* A to Z, and a space. */
            if (in_held & IN_FORWARD)
                *n = *n == ' ' ? 'A' : (*n == 'Z' ? ' ' : *n + 1);
            else
                *n = *n == ' ' ? 'Z' : (*n == 'A' ? ' ' : *n - 1);
            timer = 0;
        }
    } else {
        repeat = 1;
    }
    if ((timer & 15) == 0) /* it blinks */
        put_letter(cursor, timer & 16);
    timer++;

    if (in_pressed & IN_BACK) {
        if (cursor) {
            put_letter(cursor, false);
            cursor--;
            timer = 0;
        }
    } else if (in_pressed & (IN_START | IN_OK)) {
        put_letter(cursor, false);
        sfx_player(SFX_HOSTAGE_BOARD, SFX_PRI_EVENT);
        timer = 0;
        return ++cursor < HS_INITIALS;
    }
    return true;
}

ENTRY uint8_t hiscore_update(void)
{
    if (entry != NONE) {
        if (initials())
            return HS_SHOWING;
        memcpy(last_name, hs_table[entry].name, HS_INITIALS);
        entry = NONE;
        timer = 0;
        put_title();
        return HS_NAMED;
    }
    return in_pressed || ++timer > (fresh ? 2 * SHOW : SHOW) ? HS_LEAVE : HS_SHOWING;
}

#pragma clang section text="" rodata=""
