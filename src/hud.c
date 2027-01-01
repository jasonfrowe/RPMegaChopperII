#include <rp6502.h>
#include <string.h>
#include "compounds.h"
#include "enemies.h"
#include "game.h"
#include "hostages.h"
#include "hud.h"
#include "level.h"
#include "player.h"
#include "sprites.h"
#include "xram.h"

/*
 * Every line of a letter has a palette of its own, so letters are shaded
 * and panels have thin edges: a mode 1 program for each scanline, all over
 * the same text, eight configs in turn. They live with the font (xram.h).
 */

static mode1_4bpp_data_t hud_grid[HUD_ROWS][HUD_COLS];
static mode1_4bpp_data_t msg_grid[MSG_ROWS][MSG_COLS];
static mode5_csprite_t blip[BLIP_SPR_COUNT];
static bool hud_dirty, msg_dirty, blip_dirty;
static uint8_t flash_timer;
static uint32_t score_shown; /* taking a score apart is slow: only when it changes */

/* A panel's cells (line_palette() in gtools/chop/text.py) */
#define BG_NONE 0
#define BG_FILL 1
#define BG_TOP 2
#define BG_BOTTOM 3
#define FG_TRIM 13
#define FG_CORNER 15

static void put(mode1_4bpp_data_t *cell, uint8_t ch, uint8_t fg)
{
    cell->glyph_code = ch;
    cell->bg_fg_index = (cell->bg_fg_index & 0xF0) | fg;
}

static mode1_config_t text_config(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t data, uint16_t pal)
{
    mode1_config_t c = {
        .x_wrap = false,
        .y_wrap = false,
        .x_pos_px = x,
        .y_pos_px = y,
        .width_chars = w,
        .height_chars = h,
        .xram_data_ptr = data,
        .xram_palette_ptr = pal,
        .xram_font_ptr = XRAM_TEXT,
    };
    return c;
}

/* The map's box: a line round it, a night sky, a skyline, and snow. These
 * use PAL_HUD, the same for every line. */
#define M_SKY 1
#define M_BAR 2
#define M_LINE 3
#define M_SNOW 4

BOOT static void draw_map_box(void)
{
    mode1_4bpp_data_t m[MAP_ROWS][MAP_COLS];
    for (uint8_t c = 0; c < MAP_COLS; c++) {
        m[0][c].glyph_code = G_MAP_TOP;
        m[0][c].bg_fg_index = M_SKY << 4 | M_LINE;
        m[1][c].glyph_code = G_HILLS + c - 1;
        m[1][c].bg_fg_index = M_SKY << 4 | M_BAR;
        m[2][c].glyph_code = G_MAP_FLOOR;
        m[2][c].bg_fg_index = M_SNOW << 4 | M_LINE;
    }
    static const BOOT_DATA uint8_t ends[MAP_ROWS][2] = {
        {G_MAP_TOP_LEFT, G_MAP_TOP_RIGHT}, {G_MAP_LEFT, G_MAP_RIGHT}, {G_MAP_END_LEFT, G_MAP_END_RIGHT}};
    for (uint8_t r = 0; r < MAP_ROWS; r++)
        for (uint8_t e = 0; e < 2; e++) {
            mode1_4bpp_data_t *cell = &m[r][e ? MAP_COLS - 1 : 0];
            cell->glyph_code = ends[r][e];
            cell->bg_fg_index = M_LINE;
        }
    xram0_write(XRAM_MAP, m, sizeof(m));

    static const BOOT_DATA mode1_4bpp_data_t bar[MAP_ROWS] = {
        {G_BAR_TOP, M_BAR << 4 | M_LINE}, {' ', M_BAR << 4 | M_LINE}, {G_BAR_END, M_BAR << 4 | M_LINE}};
    xram0_write(XRAM_BAR, bar, sizeof(bar));
}

BOOT void hud_init(void)
{
    hud_clear();
    msg_clear();
    hud_map(false);
    hud_commit();
    draw_map_box();

    mode1_config_t c = text_config(0, 0, 1, MAP_ROWS, XRAM_BAR, PAL_ADDR(PAL_HUD));
    c.x_wrap = true; /* one column, all the way across */
    xram0_write(XRAM_BAR_CONFIG, &c, sizeof(c));
    c = text_config(1, MSG_Y + 1, MSG_COLS, MSG_ROWS, XRAM_MSG, TEXT_PAL_SHADOW);
    xram0_write(XRAM_SHADOW_CONFIG, &c, sizeof(c));
    for (uint8_t l = 0; l < 8; l++) {
        c = text_config(HUD_TEXT_Y, HUD_TEXT_Y, HUD_COLS, HUD_ROWS, XRAM_HUD, XRAM_TEXT_PAGE(l, pal));
        xram0_write(XRAM_TEXT_PAGE(l, hud), &c, sizeof(c));
        c = text_config(0, MSG_Y, MSG_COLS, MSG_ROWS, XRAM_MSG, XRAM_TEXT_PAGE(l, pal));
        xram0_write(XRAM_TEXT_PAGE(l, msg), &c, sizeof(c));
    }
}

void hud_show(void)
{
    xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_BAR_CONFIG, 0, 0, HUD_H);
    xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_MAP_CONFIG, 1, MAP_Y, HUD_H - 2);
    xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_SHADOW_CONFIG, 1, MSG_Y + 1, MSG_Y + 1 + MSG_ROWS * 8);
    for (uint8_t v = 0; v < HUD_ROWS * 8; v++)
        xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_TEXT_PAGE(v & 7, hud), 2, HUD_TEXT_Y + v, HUD_TEXT_Y + v + 1);
    for (uint8_t v = 0; v < MSG_ROWS * 8; v++)
        xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_TEXT_PAGE(v & 7, msg), 2, MSG_Y + v, MSG_Y + v + 1);
    xreg_vga_mode5(MODE5_CUSTOM, XRAM_BLIP_SPR, BLIP_SPR_COUNT, 2, 0, HUD_H);
}

/* --- The status bar ------------------------------------------------------- */

void hud_clear(void)
{
    for (uint8_t r = 0; r < HUD_ROWS; r++)
        for (uint8_t c = 0; c < HUD_COLS; c++) {
            hud_grid[r][c].glyph_code = ' ';
            hud_grid[r][c].bg_fg_index = 0;
        }
    score_shown = 0xFFFFFFFF;
    hud_dirty = true;
}

void hud_text(uint8_t col, uint8_t row, const char *str, uint8_t fg)
{
    while (*str && col < HUD_COLS)
        put(&hud_grid[row][col++], (uint8_t)*str++, fg);
    hud_dirty = true;
}

static void digits(char *buf, uint32_t val, uint8_t width)
{
    buf[width] = '\0';
    for (int8_t i = width - 1; i >= 0; i--) {
        buf[i] = '0' + (val % 10);
        val /= 10;
    }
}

void hud_num(uint8_t col, uint8_t row, uint32_t val, uint8_t width, uint8_t fg)
{
    char buf[11];
    digits(buf, val, width);
    hud_text(col, row, buf, fg);
}

static void two_digits(uint8_t row, uint8_t col, uint8_t val, uint8_t fg)
{
    put(&hud_grid[row][col], '0' + val / 10, fg);
    put(&hud_grid[row][col + 1], '0' + val % 10, fg);
}

/*
 * Row 0: 000000 [home]00/64 [cross]00 [chopper]3
 * Row 1: a seat for each passenger, the rounds and the bombs left
 */
#define COL_SAVED 7
#define COL_LOST 14
#define COL_LIVES 18
#define COL_ROUNDS MAX_CARGO /* up to the map, at column 21 */
#define COL_BOMBS (COL_ROUNDS + 3)
#define LOW_ROUNDS 15
#define LOW_BOMBS 2

void hud_update(void)
{
    if (score != score_shown) {
        score_shown = score;
        hud_num(0, 0, score, 6, C_WHITE);
    }
    put(&hud_grid[0][COL_SAVED], G_HOME, C_LGREEN);
    two_digits(0, COL_SAVED + 1, saved_count, C_LGREEN);
    hud_text(COL_SAVED + 3, 0, "/64", C_DIM);
    uint8_t c = lost_count ? C_RED : C_DIM;
    put(&hud_grid[0][COL_LOST], G_LOST, c);
    two_digits(0, COL_LOST + 1, lost_count, c);
    /* Choppers in reserve, not counting the one flying: at 0 it is the last.
     * One that is shot down has already been taken off `lives`. */
    uint8_t reserve = player_alive() ? lives - 1 : lives;
    c = reserve ? C_CYAN : C_ORANGE;
    put(&hud_grid[0][COL_LIVES], G_CHOPPER, c);
    put(&hud_grid[0][COL_LIVES + 1], G_CHOPPER + 1, c);
    put(&hud_grid[0][COL_LIVES + 2], '0' + reserve, c);

    bool full = cargo_count == MAX_CARGO;
    for (uint8_t i = 0; i < MAX_CARGO; i++) {
        if (i < cargo_count)
            put(&hud_grid[1][i], G_PERSON, full ? C_GOLD : C_ORANGE);
        else
            put(&hud_grid[1][i], G_SEAT, C_DIM);
    }
/* What is left to fire and to drop: orange when it is getting low. */
    put(&hud_grid[1][COL_ROUNDS], G_ROUNDS, C_GOLD);
    two_digits(1, COL_ROUNDS + 1, rounds, rounds > LOW_ROUNDS ? C_WHITE : C_ORANGE);
    put(&hud_grid[1][COL_BOMBS], G_BOMBS, C_GOLD);
    put(&hud_grid[1][COL_BOMBS + 1], '0' + bombs, bombs > LOW_BOMBS ? C_WHITE : C_ORANGE);
    hud_dirty = true;
}

/* --- The map -------------------------------------------------------------- */

/* World x to the map: 36 px to one, 128 across, near enough. */
static int16_t map_x(int16_t wx)
{
    return MAP_X + 8 + (int16_t)(((uint16_t)wx >> 3) * 57 >> 8);
}

static void blip_place(uint8_t i, uint8_t img, uint8_t pal, int16_t wx, int16_t y, bool flip)
{
    mode5_csprite_t *s = &blip[i];
    s->x_pos_px = map_x(wx) - 4;
    s->y_pos_px = y;
    s->xram_sprite_ptr = XRAM_IMG_BLIPS + img * 16;
    s->palette_ptr = TEXT_PAL_BLIP(pal);
    s->width_height = WH(8, 8);
    s->options = MODE5_2BPP | (flip ? MODE5_HFLIP : 0);
}

#define MAP_GROUND (MAP_Y + 9) /* a blip standing on the snow */

/* Up from the snow by a height above landed: 163 px of sky in 8. */
static int16_t map_y(int16_t height)
{
    return MAP_GROUND - (height > 0 ? height * 51 >> 10 : 0);
}

void hud_map(bool on)
{
    mode1_config_t c = text_config(MAP_X, on ? MAP_Y : SCREEN_H, MAP_COLS, MAP_ROWS, XRAM_MAP, PAL_ADDR(PAL_HUD));
    xram0_write(XRAM_MAP_CONFIG, &c, sizeof(c));
    memset(blip, 0, sizeof(blip));
    for (uint8_t i = 0; i < BLIP_SPR_COUNT; i++) {
        blip[i].y_pos_px = SPR_HIDDEN_Y;
        blip[i].xram_sprite_ptr = XRAM_IMG_BLIPS;
        blip[i].palette_ptr = TEXT_PAL_BLIP(0);
    }
    if (on) {
        blip_place(BLIP_SPR_HOME, BLIP_HOME, BLIP_PAL_HOME, HOME_DOOR_X, MAP_GROUND, false);
        blip_place(BLIP_SPR_BORDER, BLIP_BORDER, BLIP_PAL_EMPTY, SAFE_LINE + 72, MAP_GROUND, false);
        hud_map_update();
    }
    blip_dirty = true;
}

void hud_map_update(void)
{
    for (uint8_t i = 0; i < NUM_COMPOUNDS; i++) {
        if (ON_RAILS(i) && train_hidden) {
            blip[BLIP_SPR_PRISON + i].y_pos_px = SPR_HIDDEN_Y;
            continue;
        }
        blip_place(BLIP_SPR_PRISON + i, BLIP_PRISON,
                   !compounds[i].breached ? BLIP_PAL_SHUT : (compounds[i].hostages_remaining ? BLIP_PAL_OPEN : BLIP_PAL_EMPTY),
                   DOOR_X(i) + DOOR_W * 8, MAP_GROUND, false);
    }

    for (uint8_t i = 0; i < MAX_ACTIVE_HOSTAGES; i++) {
        if (hostage_on_foot(&hostages[i]))
            blip_place(BLIP_SPR_PERSON + i, BLIP_PERSON, BLIP_PAL_PERSON, FROM_SUB(hostages[i].world_x) + 8,
                       MAP_GROUND, false);
        else
            blip[BLIP_SPR_PERSON + i].y_pos_px = SPR_HIDDEN_Y;
    }

    for (uint8_t i = 0; i < BLIP_THREATS; i++) {
        int16_t x, height;
        if (enemies_seen(i, &x, &height) && x > 0 && x < WORLD_W_PX && (i < BLIP_THREATS - 1 || (frame_count & 8)))
            blip_place(BLIP_SPR_THREAT + i, i < BLIP_THREATS - 1 ? BLIP_VEHICLE : BLIP_FLYER, BLIP_PAL_ENEMY, x,
                       map_y(height), false);
        else
            blip[BLIP_SPR_THREAT + i].y_pos_px = SPR_HIDDEN_Y;
    }

    if (player_status == PL_RESPAWN_WAIT)
        blip[BLIP_SPR_CHOPPER].y_pos_px = SPR_HIDDEN_Y;
    else
        blip_place(BLIP_SPR_CHOPPER, BLIP_CHOPPER, (frame_count & 16) ? BLIP_PAL_CHOPPER : BLIP_PAL_FLASH, chopper_cx(),
                   map_y(GROUND_Y - FROM_SUB(chopper_y)), chopper_heading == FACING_RIGHT);
    blip_dirty = true;
}

void hud_commit(void)
{
    if (hud_dirty) {
        xram0_write(XRAM_HUD, hud_grid, sizeof(hud_grid));
        hud_dirty = false;
    }
    if (blip_dirty) {
        xram0_write(XRAM_BLIP_SPR, blip, sizeof(blip));
        blip_dirty = false;
    }
    if (msg_dirty) {
        xram0_write(XRAM_MSG, msg_grid, sizeof(msg_grid));
        msg_dirty = false;
    }
}

/* --- Messages ------------------------------------------------------------- */

void msg_clear(void)
{
    memset(msg_grid, 0, sizeof(msg_grid)); /* glyph 0 is blank */
    flash_timer = 0;
    msg_dirty = true;
}

void msg_panel(uint8_t row, uint8_t rows, uint8_t w)
{
    uint8_t left = (MSG_COLS - w) / 2, right = left + w - 1, last = row + rows - 1;
    for (uint8_t r = row; r <= last; r++) {
        uint8_t bg = r == row ? BG_TOP : (r == last ? BG_BOTTOM : BG_FILL);
        for (uint8_t c = left; c <= right; c++) {
            msg_grid[r][c].glyph_code = ' ';
            msg_grid[r][c].bg_fg_index = bg << 4;
        }
        bool end = bg != BG_FILL;
        put(&msg_grid[r][left], end ? (r == row ? G_CORNER_TL : G_CORNER_BL) : G_SIDE_L, end ? FG_CORNER : FG_TRIM);
        put(&msg_grid[r][right], end ? (r == row ? G_CORNER_TR : G_CORNER_BR) : G_SIDE_R, end ? FG_CORNER : FG_TRIM);
    }
    msg_dirty = true;
}

void msg_text(uint8_t col, uint8_t row, const char *str, uint8_t fg)
{
    while (*str && col < MSG_COLS)
        put(&msg_grid[row][col++], (uint8_t)*str++, fg);
    msg_dirty = true;
}

void msg_center(uint8_t row, const char *str, uint8_t fg)
{
    for (uint8_t c = 0; c < MSG_COLS; c++)
        if (!(msg_grid[row][c].bg_fg_index & 0xF0))
            msg_grid[row][c].glyph_code = ' ';
    msg_text((uint8_t)((MSG_COLS - strlen(str)) / 2), row, str, fg);
}

void msg_num(uint8_t col, uint8_t row, uint32_t val, uint8_t width, uint8_t fg)
{
    char buf[11];
    digits(buf, val, width);
    msg_text(col, row, buf, fg);
}

void msg_timeout(uint8_t frames)
{
    flash_timer = frames;
}

void msg_flash(const char *str, uint8_t fg, uint8_t frames)
{
    uint8_t w = (uint8_t)((strlen(str) + 5) & ~1); /* even, to be centered */
    msg_clear();
    msg_panel(0, 3, w < MSG_COLS ? w : MSG_COLS);
    msg_center(1, str, fg);
    flash_timer = frames;
}

void msg_tick(void)
{
    if (flash_timer && --flash_timer == 0)
        msg_clear();
}
