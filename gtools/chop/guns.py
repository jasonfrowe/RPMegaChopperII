"""The tanks' and jeeps' guns, sprites of their own over the vehicle, with a
picture for each angle they fire at. 2 bits per pixel, pointing up and left;
flipped for the right. Frame 0 is straight up. The gun turns about its
pivot, GUN_PIVOT from the frame's right and bottom edges.
"""

from __future__ import annotations

import math

import numpy as np

SS = 8
PIVOT = 2.5
TANK_ANGLES = [90, 80, 70, 60, 50, 40, 30, 20]            # aim_vx, aim_vy in src/enemies.c
JEEP_ANGLES = [90 - i * 90 / 7 for i in range(8)]
PAL = [(8, 10, 18), (56, 60, 66), (120, 128, 130)]         # outline, steel, lit steel


def gun(size, angle, r0, r1, half, brake):
    """A barrel from r0 to r1 px from the pivot, with a thicker end `brake` long."""
    ys, xs = (np.mgrid[0:size * SS, 0:size * SS] + 0.5) / SS
    dx, dy = size - PIVOT - xs, size - PIVOT - ys
    a = math.radians(angle)
    along = dx * math.cos(a) + dy * math.sin(a)
    across = -dx * math.sin(a) + dy * math.cos(a)           # up is the lit side
    wide = np.where(along > r1 - brake, half + 0.55, half)
    on = (along >= r0) & (along <= r1) & (np.abs(across) <= wide)
    lit = (across > 0) if angle < 85 else (across < 0)
    px = np.where(on, np.where(lit, 3, 2), 0)
    cells = px.reshape(size, SS, size, SS).swapaxes(1, 2).reshape(size, size, -1)
    out = np.zeros((size, size), np.uint8)
    for y in range(size):
        for x in range(size):
            c = np.bincount(cells[y, x], minlength=4)
            if c[0] < SS * SS * 0.55:
                out[y, x] = 2 if c[2] > c[3] else 3
    p = np.pad(out != 0, 1)
    near = p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:]
    out[(out == 0) & near] = 1
    return out


def tank_guns():
    return [gun(20, a, 4, 15, 1.25, 2.5) for a in TANK_ANGLES]


def jeep_guns():
    return [gun(16, a, 0, 12, 0.8, 0) for a in JEEP_ANGLES]
