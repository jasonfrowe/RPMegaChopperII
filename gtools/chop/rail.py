"""Level 4: the Railway. A mountain pass by moonlight, with one track through
it from a tunnel in the west to one short of the border: steep peaks with the
full moon behind them, and a gorge with a stone viaduct over it.
"""

from __future__ import annotations

import numpy as np

from . import far, fg, mid, pal
from .paint import bayer, fbm, wave

T = fg.T
COLS = [32, 112, 184]      # three prisons that stand still; the fourth is a car of the train
# The tunnels: the 48 px of each that hide the train, which rail_sprites.portal()
# is drawn over again in front of it. Their mouths are at WEST_X + 48 and EAST_X.
WEST_X, EAST_X = 32, 3616
LANDMARKS = [(0, 6), (EAST_X // T - 1, EAST_X // T + 7)]   # columns whose tiles are never merged: the tunnels
LAMPS = (360, 900, 1380, 2200, 2700, 3400)  # the searchlights (lamp_x in foes4.c): nothing stands behind them

MOON_X, MOON_Y, MOON_R = 328, 64, 19
MOON = (296, 40, 360, 88)  # its tiles are never merged


def far_paint(seed=45):
    W, H = far.W, far.H
    rng = np.random.default_rng(seed)
    img = np.zeros((H, W), np.uint8)
    yy, xx = np.mgrid[0:H, 0:W]
    d8 = bayer(H, W, 8)
    far.sky(img, yy, d8)
    # The moon, a little light round it, and its seas.
    r = np.hypot(xx - MOON_X, yy - MOON_Y)
    img[(r < MOON_R + 5) & (d8 < 1.3 - (r - MOON_R) / 5)] = 4
    img[r < MOON_R] = 7
    for dx, dy, q in ((-6, -5, 5), (3, -9, 3.5), (6, 3, 4.5), (-3, 7, 3), (-11, 3, 2.5)):
        sea = np.hypot(xx - MOON_X - dx, yy - MOON_Y - dy)
        img[(sea < q) & (r < MOON_R - 1) & ((xx + yy) % 2 == 0)] = 6
    img[(r < MOON_R) & (r > MOON_R - 1.5) & (xx + yy > MOON_X + MOON_Y + 8)] = 6
    # Thin cloud, the same every 128 pixels to save tiles. The game's palette
    # rotation (the aurora's, on other levels) sends moonlight along it.
    for k, (y0, th) in enumerate(((38, 3), (71, 4))):
        line = np.tile(y0 + wave(128, [(1, 3), (2, 1)], seed + k), W // 128)
        n = np.tile(fbm(1, 128, 32, seed + 20 + k, octaves=3)[0], W // 128)
        thick = th * np.clip((n - 0.38) * 3, 0, 1)
        d = yy - line[None, :]
        inside = (np.abs(d) <= thick[None, :]) & (r > MOON_R + 5)
        slot = (np.floor((xx + yy * 5) / 12.8 + d8 * 1.6).astype(int) % 5).astype(np.uint8)
        soft = d8 < 1.1 - np.abs(d) / (thick[None, :] + 0.5) * 0.8
        img[inside & soft] = (pal.FAR_AURORA + slot)[inside & soft]
    ridge = far.mountains(img, yy, xx, d8, seed, rng, width=(56, 104), top=(62, 116), slope=(1.0, 1.7), step=(0.55, 0.85))
    far.foothills(img, yy, d8, seed)
    clear = np.minimum(ridge, 200)
    clear[MOON_X - 40:MOON_X + 40] = 0      # none near the moon
    far.stars(img, rng, clear)
    return img


VIA0, VIA1 = 352, 640      # the gorge the viaduct crosses
DECK = 30                  # image row of its rails


def viaduct(img):
    """Nine arches of 32 pixels, all the same, on piers that go down into the
    gorge's mist, lit by the moon from the left."""
    for x in range(VIA0 - 16, VIA1 + 16):
        u = (x - VIA0) % 32
        for y in range(DECK, mid.H):
            arch = u - 15.5
            open_ = abs(arch) < 11 and y > DECK + 21 - np.sqrt(max(0, 121 - arch * arch))
            if y < DECK + 5:
                c = (9, 8, 13, 15, 12)[y - DECK]                # snow on the parapet, and its ledge
            elif open_:
                continue
            else:
                edge = abs(arch) < 13 and y > DECK + 18 - np.sqrt(max(0, 169 - arch * arch))
                course = (y - DECK) % 4 == 0
                left = u > 26                                   # a pier's lit side
                c = 15 if edge and arch > 0 or left else 13
                if course or ((x + (y - DECK) // 4 * 4) % 8 == 0 and not edge):
                    c = 12 if not left else 13
            img[y, x % mid.W] = c


def mid_paint(seed=23):
    W, H = mid.W, mid.H
    rng = np.random.default_rng(seed)
    img = np.zeros((H, W), np.uint8)
    yy, xx = np.mgrid[0:H, 0:W]
    d8 = bayer(H, W, 8)
    x = np.arange(W)
    # How far into the gorge: 0 on the hills, 1 over its floor.
    gorge = np.clip(np.minimum(x - VIA0 + 20, VIA1 + 20 - x) / 44, 0, 1)
    gorge = gorge * gorge * (3 - 2 * gorge)
    for k, (base, amp, cols) in enumerate([(36, 9, (1, 5, 6)), (50, 7, (1, 5, 6, 7, 8))]):
        top = base + wave(W, [(3, amp), (5, amp * 0.6), (11, amp * 0.25), (23, 1.2)], seed + k)
        # The hills rise to the viaduct's ends, and fall away between them.
        near_end = np.clip(1 - np.minimum(np.abs(x - VIA0), np.abs(x - VIA1)) / 90, 0, 1)
        if k:
            top = top * (1 - near_end) + (DECK + 3) * near_end
            viaduct(img)
        top = top + gorge * (30 if k else 16)
        slope = np.gradient(top)
        below = yy - top[None, :]
        m = below >= 0
        near = (0.95 - slope[None, :] * 0.5 - below / 18.0 + (d8 - 0.5) * 0.3)
        deep = 0.62 - (yy - base) / 70.0 + (d8 - 0.5) * 0.3
        v = np.where(below < 10, np.maximum(near, deep), deep)
        idx = np.clip(np.round(v * (len(cols) - 1)), 0, len(cols) - 1).astype(int)
        img[m] = np.array(cols)[idx][m]
        img[m & ~np.roll(m, 1, axis=0)] = cols[-1] if k else 7
        at = 0
        while at < W:
            if rng.random() < (0.75 if k else 0.6):
                n = int(rng.integers(5, 16))
                px = at
                for j in range(n):
                    px += int(rng.integers(3, 7))
                    edge = min(j, n - 1 - j)
                    h = int(rng.integers(7, 12) if k == 0 else rng.integers(12, 20)) + min(edge, 4) * (1 if k == 0 else 2)
                    if k and VIA0 - 30 < px % W < VIA1 + 30:    # only low ones before the viaduct
                        h = 9
                    mid.pine(img, px % W, min(H - 1, int(top[px % W]) + 4), h, rng, far=(k == 0))
                at = px + int(rng.integers(24, 60))
            else:
                at += int(rng.integers(30, 80))
        if k:
            mid.cabin(img, 150, int(top[159]) + 2)
            mid.cabin(img, 820, int(top[829]) + 2)
            mid.mast(img, 900, int(top[900]) + 2, 30)
    return img


def track(c, x0, x1):
    """Rails on sleepers, level with the snow. Every tile of it is the same."""
    S = fg.SURF
    for x in range(x0, x1):
        c.px(x, S, 10)
        c.px(x, S + 1, 7)
        c.px(x, S + 2, 8 if x % 8 < 5 else 4)
        c.px(x, S + 3, 7 if x % 8 < 5 else 3)


def spur(c, points):
    """A shoulder of rock with the tunnel in it, snow on its ledges: (x, height)
    points. Its slopes are 1 or 2 in 1 between tile corners, and its roughness
    and its inside repeat every tile, so that it costs few."""
    S = fg.SURF
    xs, hs = zip(*points)
    for x in range(xs[0], xs[-1]):
        h = int(np.interp(x + .5, xs, hs)) + (0, 0, 1, 2, 2, 1, 1, 0, -1, -1, 0, 1, 1, 2, 1, 0)[x % 16]
        right = np.interp(x + 8, xs, hs) < np.interp(x - 8, xs, hs)     # falling away from the moon
        for k in range(h):
            y = S - 1 - k
            col = 7
            if k >= 24:
                u, v = x % 16, y % 16
                if v == (u // 3 + 5) % 16 and u < 11:
                    col = 4                                     # a ledge with snow on it
                elif v == (u // 3 + 6) % 16 and u < 11:
                    col = 1
                elif (u * 3 + v * 5) % 16 == 0:
                    col = 8
                elif (v + u // 2) % 16 == 13 and u > 7:
                    col = 3
            deep = 4 + (x % 16 * 5 % 7) // 2
            if k >= h - deep:
                col = (4 if k > h - deep + 1 else 3) if right else (6 if k > h - deep + 1 else 5)
            if k == h - 1:
                col = 1
            c.px(x, y, col)


def pole(c, x):
    """A telegraph pole: two arms, snow on them."""
    S = fg.SURF
    c.rect(x - 1, S - 50, x + 2, S, 1)
    c.rect(x, S - 49, x + 1, S, 8)
    for y, n in ((S - 46, 7), (S - 40, 5)):
        c.rect(x - n, y, x + n + 1, y + 3, 1)
        c.rect(x - n + 1, y + 1, x + n, y + 2, 9)
        c.rect(x - n + 1, y, x + n, y + 1, 5)
        for dx in (-n + 1, n - 1):
            c.rect(x + dx, y - 2, x + dx + 1, y, 10)


def signal(c, x):
    """A signal by a tunnel, at danger."""
    S = fg.SURF
    c.rect(x - 1, S - 40, x + 2, S, 1)
    c.rect(x, S - 39, x + 1, S, 10)
    c.box(x - 4, S - 52, x + 5, S - 36, 7, light=8)
    c.rect(x - 2, S - 50, x + 3, S - 45, 14)
    c.px(x - 1, S - 49, 15)
    c.rect(x - 2, S - 43, x + 3, S - 38, 1)
    c.rect(x - 4, S - 53, x + 5, S - 52, 6)


def crater(base):
    """The track blown up: two tiles, over the surface `base` (16 x 32)."""
    a = base.copy()
    for x in range(32):
        d = int(9 * (1 - ((x - 15.5) / 15) ** 2))
        for y in range(max(0, d)):
            a[y, x] = 0 if y < d - 4 else (7 if y < d - 1 else 1)
        if 3 < x < 28 and x % 7 == 2:
            a[max(0, d - 5):max(0, d - 2), x:x + 3] = 9
    a[0:3, 0:3] = 10
    a[0:2, 29:32] = 10
    return a


def fg_paint(seed=37):
    from . import rail_sprites
    c = fg.Canvas(fg.W, fg.H)
    S = fg.SURF
    fg.ground(c, 21)
    rng = np.random.default_rng(seed)
    busy = [(0, 200), (EAST_X - 80, fg.BORDER_X + 70), (fg.HANGAR_COL * T - 40, fg.W)]
    busy += [(x - 12, x + 12) for x in LAMPS]
    for col in COLS:
        fg.compound(c, col, np.random.default_rng(26))
        busy.append((col * T - 24, (col + fg.COMPOUND_W) * T + 24))
    fg.helipad(c)
    fg.flagpole(c)
    fg.checkpoint(c)
    fg.hangar(c, rng)

    def free(a, b):
        return all(b < p or a > q for p, q in busy)

    # Poles every 128 px, the ground's own period, so they share tiles; and
    # between them, where there is room, pines: one drawing, alone or in twos
    # and threes. The tunnels took the room other things would need.
    for x0 in range(0, EAST_X, fg.SLOT):
        if free(x0, x0 + 16):
            pole(c, x0 + 8)
        if free(x0 + 32, x0 + 128):
            for k in ((), (1,), (0, 1), (1, 2), (0, 1, 2))[int(rng.integers(0, 5))]:
                fg.pine(c, x0 + 48 + 32 * k, 54, np.random.default_rng(3))
    spur(c, [(0, 80), (32, 80), (80, 32)])
    spur(c, [(EAST_X, 32), (EAST_X + 48, 80), (EAST_X + 80, 80), (EAST_X + 120, 0)])
    signal(c, WEST_X + 72)
    signal(c, EAST_X - 24)
    track(c, 0, EAST_X + 48)
    # The portals, the same as the sprite that hides the train.
    inv = {1: 1, 2: 9, 3: 7}
    p = rail_sprites.portal()[0]
    for x0, im in ((EAST_X, p), (WEST_X, p[:, ::-1])):
        for y in range(p.shape[0]):
            for x in range(p.shape[1]):
                if im[y, x]:
                    c.px(x0 + x, S - p.shape[0] + y, inv[int(im[y, x])])
    b = fg.Canvas(fg.W, fg.H)
    b.a[:] = c.a
    fg.bunker(b, COLS[0] * T, np.random.default_rng(26), breached=True)
    x0 = (COLS[0] + fg.DOOR_COL) * T
    door = b.a[S - (fg.DOOR_H + 1) * T:S, x0:x0 + fg.DOOR_W * T].copy()
    at = 48 * T
    return c.a, door, {"crater": crater(c.a[S:S + 16, at:at + 32])}
