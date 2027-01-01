"""Level 4: the Railway. A mountain pass at night, with one track through it
from a tunnel in the west to one short of the border.

ROUGH: the sky and the hills are level 1's painters with other seeds and
colors (pal.R_FAR, pal.R_MID); only the ground is this level's own.
"""

from __future__ import annotations

import numpy as np

from . import far, fg, mid

T = fg.T
COLS = [32, 112, 184]      # three prisons that stand still; the fourth is a car of the train
# The tunnels: the 48 px of each that hide the train, which rail_sprites.portal()
# is drawn over again in front of it. Their mouths are at WEST_X + 48 and EAST_X.
WEST_X, EAST_X = 32, 3616


def far_paint():
    img = far.paint(seed=31)
    yy, xx = np.mgrid[0:far.H, 0:far.W]
    r = np.hypot(xx - 400, yy - 34)
    img[(r < 13) & (np.hypot(xx - 395, yy - 31) >= 11)] = 7
    return img


def mid_paint():
    return mid.paint(seed=23)


def track(c, x0, x1):
    """Rails on sleepers, level with the snow. Every tile of it is the same."""
    S = fg.SURF
    for x in range(x0, x1):
        c.px(x, S, 10)
        c.px(x, S + 1, 7)
        c.px(x, S + 2, 8 if x % 8 < 5 else 4)
        c.px(x, S + 3, 7 if x % 8 < 5 else 3)


def spur(c, x0, x1, mouth, seed):
    """A shoulder of rock with the tunnel in it."""
    rng = np.random.default_rng(seed)
    S = fg.SURF
    w = x1 - x0
    knots = np.linspace(0, w, 9)
    prof = np.interp(np.arange(w), knots, [8, 44, 62, 78, 84, 74, 66, 46, 6] + rng.uniform(-4, 4, 9))
    for dx in range(w):
        h = int(prof[dx])
        rising = prof[min(w - 1, dx + 2)] > prof[max(0, dx - 2)]
        for k in range(h):
            col = 7  # plain low down, as the portal in front of it is
            if k >= 24 and (dx * 3 + k * 2) % 23 < 3:
                col = 8
            if k > h - 6 - (dx * 7 % 5):
                col = 6 if rising else 5
            if k == h - 1:
                col = 1
            c.px(x0 + dx, S - 1 - k, col)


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
    for col in COLS:
        fg.compound(c, col, np.random.default_rng(26))
        busy.append((col * T - 24, (col + fg.COMPOUND_W) * T + 24))
    fg.helipad(c)
    fg.flagpole(c)
    fg.checkpoint(c)
    fg.hangar(c, rng)
    for x0 in range(64, fg.HANGAR_COL * T - 160, fg.SLOT):
        if any(x0 - 8 <= b and x0 + fg.SLOT + 8 >= a for a, b in busy):
            continue
        r = rng.random()
        if r < 0.4:
            fg.prop(c, x0, int(rng.integers(0, 3)))
        elif r < 0.55:
            fg.rock(c, x0 + 56, 16, 7, np.random.default_rng(3))
    spur(c, 0, WEST_X + 60, WEST_X + 48, 1)
    spur(c, EAST_X - 12, EAST_X + 104, EAST_X, 2)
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
