"""Level 3's enemies: hovercraft and their guns, and the gunship. They use
level 1's enemy palette slots (PAL_HOVER is PAL_TANK, PAL_GUNSHIP PAL_JET)."""

from __future__ import annotations

import math

import numpy as np

from . import heli
from .guns import jeep_guns

HOVER_W, HOVER_H = 40, 16


def hovercraft():
    """Facing left, two pictures of the fan and the skirt."""
    out = []
    for phase in (0, 1):
        a = np.zeros((HOVER_H, HOVER_W), np.uint8)

        def rect(x0, y0, x1, y1, c):
            a[y0:y1, x0:x1] = c
        # The fan at the stern, in its ring.
        cx, cy = 32.5, 5.0
        for y in range(HOVER_H):
            for x in range(HOVER_W):
                r = math.hypot(x + 0.5 - cx, y + 0.5 - cy)
                if r < 5.2:
                    a[y, x] = 14 if r > 3.9 else 2
                    if r <= 3.9:
                        ang = math.degrees(math.atan2(y + 0.5 - cy, x + 0.5 - cx)) + phase * 45
                        if (ang % 90) < 34:
                            a[y, x] = 15
        # The hull, its deck, the cabin.
        rect(4, 8, 37, 11, 3)
        rect(3, 9, 38, 11, 3)
        rect(5, 8, 36, 9, 5)
        rect(6, 10, 30, 11, 12)
        rect(8, 4, 19, 8, 4)
        rect(9, 3, 18, 4, 6)
        rect(8, 5, 12, 7, 13)
        rect(14, 5, 17, 7, 13)
        rect(18, 5, 19, 8, 3)
        rect(20, 6, 27, 8, 4)
        rect(20, 6, 27, 7, 5)
        # The skirt, bulging, and the spray under it.
        for x in range(1, 39):
            e = min(x - 1, 38 - x)
            top = 11 if e > 0 else 12
            for y in range(top, 15 if e > 1 else 14):
                seg = (x + phase) % 5
                a[y, x] = 8 if seg == 0 else (10 if y == top else 9)
        for x in range(2, 38):
            if (x * 5 + phase * 7) % 6 < 3:
                a[15, x] = 6 if x % 2 else 5
        b = heli.outline(a)
        b[15] = np.where(a[15], a[15], 0)
        out.append(b)
    return out


# --- The gunship: heli.py's way of drawing, with a meaner model ------------------

def parts(p):
    e, c = heli.ellipsoid, heli.capsule
    return [
        (e(p, (1.0, 0.2, 0), (10.0, 3.3, 3.2)), "body"),
        (e(p, (8.2, -0.6, 0), (5.0, 2.4, 2.4)), "body"),
        (e(p, (5.2, 2.2, 0), (4.4, 2.4, 1.9)), "glass"),
        (e(p, (9.6, 0.8, 0), (3.2, 2.0, 1.7)), "glass"),
        (e(p, (-2.0, 3.8, 0), (5.4, 2.0, 2.8)), "engine"),
        (c(p, (-6, 0.8, 0), (-15.5, 2.2, 0), 2.2, 0.9), "body"),
        (e(p, (-16.0, 4.6, 0), (1.7, 3.2, 0.7)), "fin"),
        (e(p, (-13.0, 2.2, 0), (1.4, 0.6, 3.4)), "fin"),
        (e(p, (0.5, -1.2, 0), (2.4, 0.7, 7.0)), "wing"),
        *[(c(p, (-2.5, -2.6, z), (4.0, -2.6, z), 1.15), "pod") for z in (-5.2, 5.2)],
        (c(p, (9.5, -2.8, 0), (14.5, -3.6, 0), 0.55), "skid"),
        (c(p, (-1, 5, 0), (-1, 7.6, 0), 0.75), "mast"),
        *[(c(p, (x, -3.0, z), (x, -6.0, z), 0.9), "skid") for x in (4.5,) for z in (-2.6, 2.6)],
        (c(p, (-13, 0.5, 0), (-13.5, -3.6, 0), 0.6), "skid"),
    ]


def color(kind, p, n, dith):
    light = n @ (np.array([-0.35, 0.8, 0.5]) / np.linalg.norm([-0.35, 0.8, 0.5]))
    s = np.clip(light * 0.62 + 0.45 + dith * 0.06, 0, 0.999)
    pick = lambda ramp: np.array(ramp)[(s * len(ramp)).astype(int)]
    if kind == "glass":
        return pick((9, 10, 10, 11))
    if kind in ("fin", "pod"):
        return pick((6, 7, 8))
    if kind == "body":
        x = p[..., 0]
        return np.where((x < -9) & (x > -11.5), pick((6, 7, 8)), pick((2, 3, 4, 5)))
    if kind in ("engine", "wing"):
        return pick((2, 3, 4))
    return np.full(s.shape, heli.MAST if kind == "mast" else heli.SKID)


def gunship():
    """Facing left: level, nose down, turning; each with two rotor phases."""
    out = []
    for yaw, pitch, dx, dy in ((4, 0, 0, 0), (4, 9, 0, -0.4), (55, 0, 0, 0)):
        px, m = heli.render(yaw, pitch, 0, dx, dy, parts=parts, color=color)
        px = heli.outline(px)
        out += [heli.rotors(px, m, ph, dx, dy) for ph in (0, 1)]
    return out


SHEETS = [
    ("hover", HOVER_W, HOVER_H, hovercraft, "TANK"),
    ("hovergun", 16, 16, jeep_guns, "GUN", 2),
    ("gunship", heli.W, heli.H, gunship, "JET"),
]
