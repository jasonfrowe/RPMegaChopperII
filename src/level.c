#include <rp6502.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include "bg.h"
#include "game.h"
#include "level.h"
#include "sprites.h"
#include "xram.h"

/* Each level, then the same again harder each time round. */
static const level_t levels[LEVEL_BANKS][2] = {
    {
        {"ROM:level1.bin", "ROM:Stage1.vgm", "THE TUNDRA", {8 * 60, 6 * 60, 5 * 60, 5 * 60}, 3, 10, {16, 16, 16, 16}},
        {"ROM:level1.bin", "ROM:Stage1.vgm", "THE TUNDRA", {6 * 60, 5 * 60, 4 * 60, 4 * 60}, 2, 16, {16, 16, 16, 16}},
    },
    {
        {"ROM:level2.bin", "ROM:Stage2.vgm", "THE LAKES", {7 * 60, 5 * 60, 4 * 60, 4 * 60}, 2, 13, {16, 16, 16, 16}},
        {"ROM:level2.bin", "ROM:Stage2.vgm", "THE LAKES", {6 * 60, 4 * 60, 3 * 60, 3 * 60}, 1, 16, {16, 16, 16, 16}},
    },
    {
        {"ROM:level3.bin", "ROM:Stage3.vgm", "THE STRAIT", {6 * 60, 5 * 60, 4 * 60, 4 * 60}, 2, 11, {24, 20, 12, 8}},
        {"ROM:level3.bin", "ROM:Stage3.vgm", "THE STRAIT", {5 * 60, 4 * 60, 3 * 60, 3 * 60}, 1, 16, {24, 20, 12, 8}},
    },
    {   /* No vehicles; the fourth prison is the train. */
        {"ROM:level4.bin", "ROM:Stage4.vgm", "THE RAILWAY", {0, 0, 0, 0}, 2, 10, {24, 16, 8, 16}},
        {"ROM:level4.bin", "ROM:Stage4.vgm", "THE RAILWAY", {0, 0, 0, 0}, 1, 16, {24, 16, 8, 16}},
    },
};

uint8_t level_theme;
uint8_t compound_cols[NUM_COMPOUNDS];
int16_t door_x[NUM_COMPOUNDS];
uint8_t level_lap;
const level_t *level = &levels[0][0];

static uint8_t loaded = 0xFF; /* the bank in XRAM */

static void read_run(int fd, uint16_t addr, uint16_t n)
{
    while (n) {
        uint16_t k = n > 0x1000 ? 0x1000 : n;
        if (read_xram(addr, k, fd) <= 0)
            return;
        addr += k;
        n -= k;
        load_tick();
    }
}

/* What is in the overlays' place (overlay.ld): a level's own enemies, by its
 * bank, or OVERLAY_HISCORE. */
void level_overlay(uint8_t b)
{
    extern uint8_t __ovl_start[], __ovl_end[];
    static char name[] = "ROM:code1.bin";
    static uint8_t there = 0xFF;
    if (b == there)
        return;
    there = b;
    name[8] = (char)('1' + b);
    int fd = open(name, O_RDONLY);
    uint8_t *to = __ovl_start;
    int got = -1;
    if (fd >= 0)
        while ((got = read(fd, to, (size_t)(__ovl_end - to) > 512 ? 512 : (size_t)(__ovl_end - to))) > 0) {
            to += got;
            load_tick();
        }
    /* Without its code there is no game to go on with. */
    if (to == __ovl_start)
        exit(1);
    close(fd);
}

static void load_bank(uint8_t b)
{
    /* Nothing shows while the tiles change: no sprites, and the three
     * layers' palettes cleared to transparent, so the screen is black
     * behind the text. */
    spr_hide_all();
    spr_commit();
    static const palette_t clear = {{0}};
    xram0_write(PAL_ADDR(PAL_FAR), &clear, sizeof(clear));
    xram0_write(PAL_ADDR(PAL_MID), &clear, sizeof(clear));
    xram0_write(PAL_ADDR(PAL_FG), &clear, sizeof(clear));

    int fd = open(levels[b][0].bank, O_RDONLY);
    if (fd < 0)
        return;
    read_run(fd, XRAM_IMG_ENEMY, ENEMY_IMG_BYTES);
    read_run(fd, XRAM_TILES_FAR, XRAM_LEVEL_TILES_BYTES);
    read_run(fd, XRAM_PALETTES, PAL_COUNT * sizeof(palette_t));
    close(fd);
    loaded = b;
    bg_palettes_init();
}

void level_enter(uint8_t sector)
{
    uint8_t n = sector - 1;
    level_theme = n % LEVEL_BANKS;
    level_lap = n / LEVEL_BANKS;
    level = &levels[level_theme][level_lap ? 1 : 0];
    for (uint8_t i = 0; i < NUM_COMPOUNDS; i++) {
        compound_cols[i] = level_cols[level_theme][i];
        door_x[i] = (int16_t)(compound_cols[i] + DOOR_COL) * 16;
    }
    level_overlay(level_theme);
    if (loaded != level_theme)
        load_bank(level_theme);
    spr_beam(level_theme == THEME_RAIL);
    bg_reset_doors();
}
