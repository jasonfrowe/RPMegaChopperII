#include <rp6502.h>
#include <fcntl.h>
#include <stdbool.h>
#include <unistd.h>
#include "opl.h"
#include "xram.h"

#define SFX_OFFSETS
#include "level.h"
#include "sfx.h"

/*
 * Sound effects play from RAM (XRAM is full), where sfx_init() reads
 * gtools/gen_sfx.py's blob. Each is a stream of reg val (a write), hi lo (a wait in
 * 44.1 kHz samples; hi is under 0x20, where no register is) and 0xFF (end). Two channels, each with its own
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

BOOT void sfx_init(void)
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
        uint8_t reg = c->ptr[0];
        if (reg == 0xFF) {
            c->priority = 0;
            return;
        }
        uint8_t val = c->ptr[1];
        c->ptr += 2;
        if (reg < 0x20)
            c->wait = (uint16_t)reg << 8 | val;
        else
            opl_write(reg, val);
    }
}

void sfx_update(void)
{
    advance(&ch_player);
    advance(&ch_enemy);
}
