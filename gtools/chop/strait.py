"""Level 3: the Strait. A frozen sea at dawn: icebergs on the horizon, pack
ice and leads of open water, and prison ships locked in the ice.

Three painters, one per layer, the same sizes as level 1's (far.py, mid.py,
fg.py). The colors are pal.S_FAR, pal.S_MID and pal.S_FG, whose indices have
the same jobs as level 1's. The ground is thin ice: CRACKS and the hole are
tiles the game lays over it (src/foes3.c).
"""

from __future__ import annotations

import math

import numpy as np

from . import far, fg, mid
from .paint import bayer, fbm, wave

# Where the prisons stand, as fg.COMPOUND_COLS. Each must be at the same
# place in the ground's 8-tile pattern (a multiple of 8), so they share tiles.
COLS = [16, 64, 144, 200]

# --- Plane 0: dawn ------------------------------------------------------------

SEA = 140      # image row of the horizon


def berg(img, x, base, w, h, seed, cols):
    """An iceberg: facets, lit from the right where the sun is."""
    shade, body, lit = cols
    rng = np.random.default_rng(seed)
    W = img.shape[1]
    n = 5
    px = np.linspace(0, w, n + 2)
    py = np.concatenate([[0], h * rng.uniform(0.45, 1.0, n), [0]])
    py[1 + int(rng.integers(1, n - 1))] = h
    top = np.interp(np.arange(w + 1), px, py)
    ridge = np.interp(np.arange(w + 1), px, np.roll(py, 1) * 0.55)
    for dx in range(w + 1):
        rising = top[min(w, dx + 1)] - top[max(0, dx - 1)] >= 0
        for k in range(int(top[dx]) + 1):
            c = shade if rising else body
            if k > top[dx] - 2:
                c = body if rising else lit
            elif k < ridge[dx]:
                c = shade
            img[base - k, (x + dx) % W] = c


def far_paint(seed=57):
    W, H = far.W, far.H
    img = np.zeros((H, W), np.uint8)
    yy, xx = np.mgrid[0:H, 0:W]
    d8 = bayer(H, W, 8)
    t = np.clip(yy / SEA, 0, 1) ** 1.5 * 5
    img[:] = np.clip(np.floor(t + d8), 0, 5).astype(np.uint8)
    # Long streaks of cloud, lit from below, the same every 128 or 256
    # pixels to save tiles. The game's palette rotation (the aurora's, on the
    # other levels) sends light along them.
    for k, (y0, th, amt, P) in enumerate(((60, 4, 0.62, 256), (77, 6, 0.75, 128), (100, 4, 0.66, 128))):
        mid_ = np.tile(y0 + wave(P, [(1, 3), (2, 1)], seed + k), W // P)
        n = np.tile(fbm(1, P, 32, seed + 20 + k, octaves=3)[0], W // P)
        thick = th * np.clip((n - (1 - amt)) * 3, 0, 1)
        d = yy - mid_[None, :]
        inside = (d <= thick[None, :]) & (d >= -thick[None, :] * 1.3)
        slot = (np.floor((xx + yy * 5) / 12.8 + d8 * 1.6).astype(int) % 5).astype(np.uint8)
        soft = d8 < 1.2 - np.abs(d) / (thick[None, :] + 0.5) * 0.75
        img[inside & soft] = (8 + slot)[inside & soft]
    # The sun, half up.
    sx = 330
    r = np.hypot(xx - sx, (yy - SEA) * 1.0)
    img[(r < 26) & (d8 < 0.75 - r / 48) & (yy < SEA) & (img < 6)] = 5
    img[(r < 13) & (yy < SEA)] = 7
    # The sea below, with the sun's path in it.
    sea = yy >= SEA
    img[sea] = 13
    rng = np.random.default_rng(seed + 3)
    for y in range(SEA + 1, SEA + 10):
        spread = 5 + (y - SEA) * 1.2
        for _ in range(3):
            x0 = int(sx + rng.normal(0, spread))
            for j in range(int(rng.integers(3, 9))):
                img[y, (x0 + j) % W] = 5 if rng.random() < 0.6 else 7
    for i, (x, w, h) in enumerate(((16, 56, 30), (120, 40, 16), (232, 24, 10), (392, 64, 34))):
        berg(img, x, SEA + 1, w, h, seed + 40 + i, (13, 14, 15))
    # Stars, going out.
    ridge = np.full(W, 60)
    far.stars(img, np.random.default_rng(seed + 5), ridge, n=44, top=52)
    return img


# --- Plane 1: pack ice and open leads ------------------------------------------

def floe(img, x, y, w, rng, big=False):
    """A slab of ice afloat: a flat lit top and a blue edge."""
    W = img.shape[1]
    th = 3 if big else 2
    for dx in range(w):
        e = min(dx, w - 1 - dx)
        up = 1 if e > 2 and rng.random() < 0.85 else 0
        img[y - up, (x + dx) % W] = 9 if e > 1 else 8
        for k in range(1 - up, th):
            img[y + k, (x + dx) % W] = 7 if k == 0 else 5
        img[y + th, (x + dx) % W] = 1


def icebreaker(img, x, base):
    """A far-off icebreaker, its windows lit."""
    W = img.shape[1]

    def box(x0, y0, x1, y1, c):
        for y in range(y0, y1):
            for dx in range(x0, x1):
                img[y, (x + dx) % W] = c
    for k in range(9):
        box(k // 2, base - 9 + k, 58 - k // 3, base - 8 + k, 12 if k > 5 else 13)
    box(18, base - 17, 44, base - 9, 7)
    box(18, base - 17, 44, base - 16, 9)
    box(22, base - 22, 38, base - 17, 7)
    box(22, base - 22, 38, base - 21, 9)
    for dx in range(23, 37, 3):
        box(dx, base - 20, dx + 2, base - 18, 10)
    for dx in range(20, 43, 4):
        box(dx, base - 14, dx + 2, base - 12, 10)
    box(40, base - 24, 46, base - 17, 12)
    box(29, base - 34, 30, base - 22, 12)
    box(26, base - 29, 33, base - 28, 12)
    box(29, base - 36, 30, base - 34, 11)


def mid_paint(seed=63):
    """Built to repeat, so it fits its tile budget: water every 64 pixels,
    the pack every 256."""
    W, H = mid.W, mid.H
    img = np.zeros((H, W), np.uint8)
    yy, xx = np.mgrid[0:H, 0:W]
    d8 = bayer(H, W, 8)
    P = 256
    # The edge of the pack, far off: a rough white line over blue shadow.
    line = 36 + wave(P, [(2, 1.5), (5, 1.2), (11, 1)], seed)
    jag = (fbm(1, P, 4, seed + 1, octaves=2)[0] - 0.5) * 9
    top = np.tile(np.round(line + jag), W // P)
    d = yy - top[None, :]
    img[d >= 0] = 5
    img[(d >= 0) & (d < 2)] = 9
    img[(d >= 2) & (d < 4)] = 7
    img[(d >= 4) & (d8 < 0.8 - (d - 4) / 9)] = 6
    # Open water, every 64 pixels: glints of the dawn.
    Q = 64
    rng = np.random.default_rng(seed + 3)
    pat = np.full((H, Q), 2, np.uint8)
    for y in range(48, H):
        dy = y - 48
        if dy < 2:
            pat[y] = 1
            continue
        for _ in range(2 if dy % 2 else 1):
            x0, n = int(rng.integers(0, Q)), int(rng.integers(4, 14))
            pat[y, [(x0 + k) % Q for k in range(n)]] = 3
        if dy % 3 == 0:
            x0, n = int(rng.integers(0, Q)), int(rng.integers(2, 7))
            pat[y, [(x0 + k) % Q for k in range(n)]] = 14 if rng.random() < 0.7 else 15
    img[48:] = np.tile(pat, W // Q)[48:]
    icebreaker(img, 700, 49)
    # Floes, the same each 256 pixels, and nearer ones bigger.
    for x0 in range(0, W, P):
        rng = np.random.default_rng(seed + 7)
        for y, n, lo, hi in ((53, 5, 10, 22), (60, 4, 18, 36), (68, 3, 30, 52)):
            for k in range(n):
                floe(img, x0 + int(P * (k + rng.uniform(0.1, 0.7)) / n), y + int(rng.integers(-1, 2)),
                     int(rng.integers(lo, hi)), rng, big=y > 60)
    # The near pack, up to the ice the game is played on, with ridges.
    line = 77 + wave(P, [(1, 2), (3, 1.5)], seed + 9) - 8 * np.clip(fbm(1, P, 24, seed + 11, octaves=2)[0] - 0.55, 0, 1) * 3
    jag = (fbm(1, P, 5, seed + 12, octaves=2)[0] - 0.5) * 6
    top = np.tile(np.round(line + jag), W // P)
    d = yy - top[None, :]
    img[d >= 0] = 6
    img[(d >= 0) & (d < 1)] = 9
    img[(d >= 1) & (d < 3)] = 8
    img[(d >= 3) & (d < 5)] = 7
    img[(d >= 6) & (d8 < (d - 6) / 12)] = 5
    # Big bergs standing in it.
    for x, w, h, s in ((152, 72, 44, 1), (880, 88, 52, 3)):
        berg(img, x, 84, w, h, seed + 20 + s, (5, 7, 9))
    return img


# --- Plane 2: the ice, and the ships in it --------------------------------------

GRID = 64      # the surface repeats every 64 pixels, so cracks can go anywhere


def ice(c, seed):
    """Flat sea ice: a bright skin of snow, blue ice below it with bubbles
    and old seams. The top row of tiles repeats every GRID pixels."""
    S = fg.SURF
    rng = np.random.default_rng(seed)
    P = 128
    h = fg.H - S
    yy, xx = np.mgrid[0:h, 0:P]
    d = bayer(h, P, 4)
    v = np.clip(5.2 - yy / 5.0 + (d - 0.5) * 1.1, 2, 6)
    g = np.round(v).astype(np.uint8)
    g[0] = 6
    g[1] = np.where(d[1] < 0.6, 6, 5)
    g[2] = np.where(d[2] < 0.3, 6, 5)
    for x0, n, s in ((9, 6, 1), (41, 10, -1)):    # old seams, in both halves
        for half in (0, GRID):
            for k in range(n):
                g[5 + k, (x0 + half + s * k * 2 + (k % 3)) % P] = 5 if k < 5 else 4
    for _ in range(16):                                       # bubbles, lower down
        x, y = int(rng.integers(0, P - 2)), int(rng.integers(17, h - 2))
        g[y, x] = 5
        g[y, x + 1] = 4
    g[:16, GRID:] = g[:16, :GRID]
    for x0 in range(0, fg.W, P):
        c.a[S:, x0:x0 + P] = g


def ridge(c, x0, w, h, seed):
    """Slabs of ice pushed up on end. Nothing below the surface changes, so
    the ice under it can still crack."""
    rng = np.random.default_rng(seed)
    S = fg.SURF
    x = x0
    while x < x0 + w - 6:
        n = int(rng.integers(7, 13))
        t = 1 - abs((x + n / 2 - x0 - w / 2) / (w / 2))
        hh = int(3 + t * h * rng.uniform(0.6, 1.0))
        lean = int(rng.integers(-3, 4))
        for y in range(hh + 1):
            s = int(lean * y / max(1, hh))
            for dx in range(n):
                if dx == 0 or dx == n - 1 or y == hh:
                    col = 1
                elif y >= hh - 2:
                    col = 6
                else:
                    col = 5 if dx < n * 0.4 else (4 if dx < n * 0.75 else 3)
                c.px(x + dx + s, S - 1 - y, col)
        x += n - 2


def ship(c, x0, rng, breached=False):
    """A prison ship frozen in, bow to the west. What stops shots is the same
    block as the other levels' prisons: its house, over the door."""
    T, S = fg.T, fg.SURF
    deck = S - 38
    stern = x0 + 182
    for y in range(deck - 6, S + 1):                          # the hull
        t = (y - deck) / (S - deck)
        bow = x0 + 4 + max(0.0, t) * 16
        x1 = stern - max(0.0, t) * 5
        for x in range(int(bow), int(x1)):
            sheer = 6 * max(0.0, 1 - (x - x0) / 60.0)          # the deck rises to the bow
            if y < deck - sheer:
                continue
            col = 9
            if y < deck - sheer + 1:
                col = 1
            elif y < deck - sheer + 3:
                col = 10
            elif y >= S - 9:
                col = 14 if y < S - 3 else 7                     # red below the waterline
            elif y == S - 10:
                col = 6
            elif (y - deck) % 12 == 8:
                col = 8
            if x < bow + 1 or x >= x1 - 1:
                col = 1
            c.px(x, y, col)
    for x in range(x0 + 34, stern - 8, 24):                     # plates, and rust under the ports
        if not x0 + 76 <= x <= x0 + 114:
            c.rect(x, deck + 4, x + 1, S - 10, 8)
            c.box(x + 9, deck + 9, x + 14, deck + 14, 7, light=10)
    # The house, 7 tiles wide, its roof the prison's.
    hx0, hx1 = x0 + 2 * T, x0 + 9 * T
    c.box(hx0 + 6, S - 52, hx1 - 6, deck + 1, 10, light=6, dark=9)
    for x in range(hx0 + 12, hx1 - 14, 11):
        c.box(x, S - 48, x + 7, S - 43, 15, dark=13)
    c.box(hx0, S - 58, hx1, S - 51, 8, light=10, dark=7)
    c.snowcap(hx0, hx1, S - 58, thick=5, rng=rng)
    # The rail, the crane and the funnel on the after deck, the searchlight's mast.
    for x in range(hx1 + 2, stern - 2, 7):
        c.rect(x, deck - 6, x + 1, deck, 9)
    c.rect(hx1, deck - 6, stern - 3, deck - 5, 10)
    fx = x0 + 9 * T + 6
    c.box(fx, S - 62, fx + 13, deck + 1, 8, light=9, dark=7)
    c.rect(fx + 1, S - 56, fx + 12, S - 51, 14)
    c.box(fx - 1, S - 64, fx + 14, S - 61, 7)
    mx = x0 + 10 * T + 10
    c.rect(mx - 1, S - 84, mx + 2, deck, 1)
    c.rect(mx, S - 84, mx + 1, deck, 10)
    c.rect(mx - 7, S - 74, mx + 8, S - 73, 9)
    c.box(mx - 4, S - 82, mx + 5, S - 76, 15, dark=13)
    c.px(mx, S - 86, 14)
    for x in range(x0 + 8, x0 + 28, 7):                         # the rail at the bow
        c.rect(x, deck - 12, x + 1, deck - 4, 9)
    c.rect(x0 + 8, deck - 12, x0 + 29, deck - 11, 10)
    fg.door(c, x0, rng, breached)
    # Ice piled against her sides.
    ridge(c, x0 + 6, 50, 9, 5)
    ridge(c, x0 + 128, 52, 8, 6)


def crack_tiles(base):
    """What the ice under a landed chopper goes through, GRID wide, over the
    surface `base` (32 rows): two pictures of cracks (the top row of tiles),
    and the hole (both rows)."""
    def cracked(level):
        a = base[:16].copy()
        rng = np.random.default_rng(77)
        for k in range(4 if level == 1 else 9):
            x, y = 4 + k * 15 % 60 + int(rng.integers(0, 4)), 0
            steps = 9 if level == 1 else 15
            dx = 1 if rng.random() < 0.5 else -1
            for _ in range(steps):
                a[min(15, y), x % GRID] = 11 if level == 2 else 2
                if level == 2 and y < 15:
                    a[y, (x + 1) % GRID] = 12
                if rng.random() < 0.6:
                    y += 1
                if rng.random() < 0.7:
                    x += dx
                if rng.random() < 0.2:
                    dx = -dx
        if level == 2:                                           # and running along the top
            for x in range(GRID):
                if (x * 7) % 11 < 6:
                    a[1 + (x // 9) % 2, x] = 11
        return a

    h = base.copy()
    rng = np.random.default_rng(78)
    left = 5 + np.round(wave(32, [(1, 2), (3, 1)], 79)).astype(int)
    right = GRID - 6 + np.round(wave(32, [(1, 2), (2, 1)], 80)).astype(int)
    for y in range(32):
        for x in range(left[y], right[y]):
            if y < 3:
                h[y, x] = 0
            elif y == 3:
                h[y, x] = 5 if (x // 3) % 3 == 0 else 12
            else:
                h[y, x] = 12 if (y < 9 and (x + y * 3) % 7 < 3) else 11
        for x in (left[y] - 1, right[y]):
            h[y, x] = 1 if y > 1 else 6
    for x0, w in ((15, 12), (36, 9)):                            # what is left of it, afloat
        for dx in range(w):
            h[2, x0 + dx] = 6
            h[3, x0 + dx] = 5
            h[4, x0 + dx] = 3
    return cracked(1), cracked(2), h


def fg_paint(seed=29):
    rng = np.random.default_rng(seed)
    c = fg.Canvas(fg.W, fg.H)
    ice(c, seed)
    S = fg.SURF
    base = c.a[S:S + 32, :GRID].copy()
    # The home shore is land: snow, from the border east.
    shore = fg.Canvas(fg.W, fg.H)
    fg.ground(shore, 21)
    x1 = (fg.BORDER_COL + 6) * fg.T
    c.a[S:, x1:] = shore.a[S:, x1:]
    busy = []
    for col in COLS:
        ship(c, col * fg.T, np.random.default_rng(seed + 5))
        busy.append((col * fg.T - 24, (col + fg.COMPOUND_W) * fg.T + 24))
    fg.helipad(c)
    fg.flagpole(c)
    fg.checkpoint(c)
    busy.append((fg.BORDER_X - 50, fg.BORDER_X + 90))
    fg.hangar(c, rng)
    busy.append((fg.HANGAR_COL * fg.T - 40, fg.W))
    for x0 in range(64, fg.HANGAR_COL * fg.T - 160, fg.SLOT):
        if any(x0 - 8 <= b and x0 + fg.SLOT + 8 >= a for a, b in busy):
            continue
        r = rng.random()
        if r < 0.3:
            ridge(c, x0 + 20, 70, 12, 11)
        elif r < 0.5:
            ridge(c, x0 + 44, 38, 20, 12)
        elif r < 0.62:
            ridge(c, x0 + 60, 24, 7, 13)
    b = fg.Canvas(fg.W, fg.H)
    b.a[:] = c.a
    fg.door(b, COLS[0] * fg.T, np.random.default_rng(seed + 5), breached=True)
    x0 = (COLS[0] + fg.DOOR_COL) * fg.T
    top = S - (fg.DOOR_H + 1) * fg.T
    door = b.a[top:S, x0:x0 + fg.DOOR_W * fg.T].copy()
    c1, c2, hole = crack_tiles(base)
    return c.a, door, {"crack1": c1, "crack2": c2, "hole": hole}
