"""Level 4's enemies: the armoured train, a car a sheet, drawn going left, and
the tunnel portal that hides it."""

from __future__ import annotations

import numpy as np

from . import boreal_sprites
from .guns import jeep_guns
from .heli import outline

H = 24


class Art:
    def __init__(self, w, h=H):
        self.a = np.zeros((h, w), np.uint8)

    def r(self, x0, y0, x1, y1, c):
        self.a[y0:y1, x0:x1] = c

    def wheel(self, cx, cy, r, phase):
        h, w = self.a.shape
        for y in range(h):
            for x in range(w):
                d = np.hypot(x + .5 - cx, y + .5 - cy)
                if d < r:
                    self.a[y, x] = 10 if d > r - 1.3 else 9
        self.a[int(cy), int(cx)] = 6
        o = (-(r - 2), 0) if phase else (r - 2, 0)
        self.a[int(cy), int(cx + o[0])] = 6


def loco():
    """48 wide: the boiler, the cab at the back. The wheels turn by color: what is
    bright in one phase only is entry 14, in the other only 15 (foes4.c)."""
    out = []
    for ph in (0, 1):
        g = Art(48)
        g.r(6, 7, 32, 15, 3)                       # boiler
        g.r(6, 7, 32, 8, 5); g.r(6, 8, 32, 9, 4); g.r(6, 14, 32, 15, 2)
        for x in (12, 19, 26):
            g.r(x, 7, x + 1, 15, 2)
        g.r(3, 8, 6, 14, 2); g.r(2, 10, 4, 12, 13)  # smokebox, lamp
        g.r(9, 2, 13, 7, 2); g.r(8, 1, 14, 3, 3)    # chimney
        g.r(19, 4, 24, 7, 4)                        # dome
        g.r(32, 2, 46, 16, 3); g.r(31, 1, 47, 3, 6) # cab, snow on it
        g.r(35, 5, 40, 10, 12); g.r(42, 5, 45, 10, 12)
        g.r(32, 12, 46, 13, 8)
        g.r(4, 15, 46, 17, 8)                       # red frame
        g.r(1, 17, 7, 22, 9); g.r(0, 20, 5, 22, 10) # plough
        for x in (13, 23, 33):
            g.wheel(x, 18.5, 4.5, ph)
        g.wheel(42, 19.5, 3, ph)
        y = 20 if ph else 17
        g.r(13, y, 34, y + 1, 5)                    # the rod
        out.append(outline(g.a))
    a, b = out
    bright = lambda im: (im == 5) | (im == 6)
    a = a.copy()
    a[bright(out[0]) & ~bright(b)] = 14
    a[bright(b) & ~bright(out[0])] = 15
    return [a]


def guncar():
    """The gun itself is a sprite over it: its pivot is at (20, 6)."""
    g = Art(40)
    g.r(1, 11, 39, 17, 3); g.r(1, 11, 39, 12, 5); g.r(1, 15, 39, 16, 8)
    g.r(12, 7, 28, 11, 4); g.r(13, 6, 27, 7, 5)     # the mount
    for x in range(3, 38, 5):
        g.r(x, 13, x + 1, 14, 6)
    for x in (7, 14, 26, 33):
        g.wheel(x, 19.5, 3, 0)
    return [outline(g.a)]


def prison():
    """The west half, shut and open: the game draws the other as its mirror."""
    out = []
    for o in (0, 1):
        g = Art(64)
        g.r(1, 4, 63, 17, 3); g.r(1, 4, 63, 5, 5); g.r(1, 15, 63, 17, 2)
        g.r(1, 2, 63, 4, 6)
        for x in range(8, 60, 8):
            g.r(x, 5, x + 1, 15, 2)
        for x in (10, 18, 42, 50):
            g.r(x, 7, x + 5, 10, 9)
            g.r(x + 1, 7, x + 2, 10, 5); g.r(x + 3, 7, x + 4, 10, 5)
        if o:
            g.r(24, 4, 40, 17, 9)
            g.r(20, 5, 24, 17, 4); g.r(40, 5, 44, 17, 4)
        else:
            for y in range(4, 17):
                for x in range(24, 40):
                    g.a[y, x] = (11 if (x + y) // 3 % 2 else 9) if x < 26 or x >= 38 or y < 6 else 4
            g.r(31, 6, 33, 17, 2); g.r(30, 10, 34, 13, 8)
        for x in (8, 16, 47, 55):
            g.wheel(x, 19.5, 3, 0)
        out.append(outline(g.a)[:, :32])
    return out


def portal():
    """The hillside over the track with the arch at its left, 2 bits per pixel:
    1 dark, 2 the arch's stones, 3 rock."""
    a = np.full((24, 48), 3, np.uint8)
    a[:, 0:8] = 2
    a[:, 8] = 1
    for k, y in enumerate(range(3, 24, 5)):      # courses, their joints staggered
        a[y, 0:9] = 1
        a[y:y + 5, 3 if k % 2 else 5] = 1
    a[0:3, 0:13] = 2                             # the lintel
    a[3, 0:14] = 1
    a[0:3, 13] = 1
    a[0:3, 6] = 1
    return [a]


def battery():
    """The missile site on a barracks roof: level 2's launcher, aimed low and
    aimed steep, in the three colors of the guns."""
    look = np.array([0, 1, 1, 2, 2, 3, 2, 3, 1, 2, 3, 3, 3, 3, 3, 3], np.uint8)
    return [look[f] for f in boreal_sprites.turret()[:2]]


# The searchlight's beam, from the lamp up, in strips of 12 lines that the game
# shifts sideways to lean it: how many bytes wide each is, at a bit a pixel.
BEAM_STRIP = 12
BEAM_BYTES = [1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5]


def beam():
    """The strips' bytes one after another, 8 pixels each: not a picture."""
    rows = []
    for k, n in enumerate(BEAM_BYTES):
        w = n * 8
        for r in range(BEAM_STRIP):
            up = (k + 1) * BEAM_STRIP - 1 - r
            half = 2.5 + up * 0.1
            x = np.arange(w)
            d = np.abs(x + .5 - w / 2) / half
            y = k * BEAM_STRIP + r
            full, thin = (x + y) % 2 == 0, (y % 2 == 0) & ((x + y // 2 * 2) % 4 == 0)
            on = np.where(d < (0.7 if up < 120 else 0.35), full, thin) & (d < 1)
            rows += [on[i:i + 8].astype(np.uint8) for i in range(0, w, 8)]
    return [np.array(rows)]


def lamp():
    """The searchlight on its stand, in the guns' colors."""
    k = {".": 0, "o": 1, "s": 2, "l": 3}
    return [np.array([[k[c] for c in r] for r in """
..oooooooo..
.olllllllllo
.ossssssssso
.ossssssssso
..osssssssso
...osssssoo.
....osssoo..
.....oso....
.....oso....
....ossso...
....ossso...
...ossssso..
..osssossso.
..oso.o.oso.
.osso.o.osso
ooooooooooo.""".split()], np.uint8)]


SHEETS = [
    ("loco", 48, H, loco, "TANK"),
    ("guncar", 40, H, guncar, "TANK"),
    ("prisoncar", 32, H, prison, "TANK"),
    ("traingun", 16, 16, jeep_guns, "GUN", 2),
    ("portal", 48, 24, portal, "BALLOON", 2),
    ("battery", boreal_sprites.TURRET_W, boreal_sprites.TURRET_H, battery, "GUN", 2),
    ("railrocket", boreal_sprites.ROCKET_W, boreal_sprites.ROCKET_H, boreal_sprites.rocket, "BALLOON"),
    ("beam", 8, BEAM_STRIP * sum(BEAM_BYTES), beam, "SNOW", 1),
    ("lamp", 12, 16, lamp, "GUN", 2),
]
