#include <rp6502.h>
#include <fcntl.h>
#include <stdbool.h>
#include <unistd.h>
#include "opl.h"
#include "xram.h"

#define SFX_OFFSETS
#include "sfx.h"

/*
 * Sound effects play from RAM (XRAM is full), where sfx_init() reads
 * gtools/gen_sfx.py's blob. Each is a stream of 0x5A reg val (write), 0x61 lo hi (wait in
 * 44.1 kHz samples) and 0x66 (end). Two channels, each with its own
 * priority, so enemy noise never cuts off the player's own sounds.
 * Adapted from RPDemo's sfx.c.
 */

#define SAMPLES_PER_FRAME 735u

static uint8_t blob[SFX_BLOB_SIZE];
static bool loaded;

typedef struct
{
    const uint8_t *ptr;
    uint16_t wait;
    uint8_t priority; /* 0 when idle */
    uint8_t key_reg;
    bool triggered; /* already started a sound this frame */
} channel_t;

static channel_t ch_player = {.key_reg = 0xB7};
static channel_t ch_enemy = {.key_reg = 0xB8};

void sfx_init(void)
{
    ch_player.priority = ch_enemy.priority = 0;
    int fd = open("ROM:sfx.bin", O_RDONLY);
    if (fd < 0)
        return;
    uint16_t n = 0;
    while (n < sizeof(blob)) {
        int got = read(fd, blob + n, sizeof(blob) - n);
        if (got <= 0)
            break;
        n += (uint16_t)got;
    }
    close(fd);
    loaded = n == sizeof(blob);
}

static void play(channel_t *c, uint8_t id, uint8_t priority)
{
    if (!loaded)
        return;
    if (c->priority && priority < c->priority)
        return;
    if (c->triggered && priority <= c->priority)
        return;
    c->triggered = true;
    opl_write(c->key_reg, 0); /* release whatever was sounding */
    c->ptr = blob + sfx_offsets[id];
    c->wait = 0;
    c->priority = priority;
}

void sfx_player(uint8_t id, uint8_t priority)
{
    play(&ch_player, id, priority);
}

void sfx_enemy(uint8_t id, uint8_t priority)
{
    play(&ch_enemy, id, priority);
}

static void advance(channel_t *c)
{
    c->triggered = false;
    if (!c->priority)
        return;
    uint16_t budget = SAMPLES_PER_FRAME;
    while (budget) {
        if (c->wait) {
            uint16_t step = c->wait > budget ? budget : c->wait;
            c->wait -= step;
            budget -= step;
            continue;
        }
        uint8_t cmd = c->ptr[0];
        if (cmd == 0x66) {
            c->priority = 0;
            return;
        }
        uint16_t arg = c->ptr[1] | (uint16_t)c->ptr[2] << 8;
        if (cmd == 0x5A) {
            opl_write((uint8_t)arg, (uint8_t)(arg >> 8));
            c->ptr += 3;
        } else if (cmd == 0x61) {
            c->wait = arg;
            c->ptr += 3;
        } else {
            c->priority = 0;
            return;
        }
    }
}

void sfx_update(void)
{
    advance(&ch_player);
    advance(&ch_enemy);
}
