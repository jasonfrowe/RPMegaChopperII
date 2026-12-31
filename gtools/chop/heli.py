"""The chopper: a small 3D model, drawn from each side the game shows.

One model keeps its size and shape the same whichever way it turns, and lets
it tilt by the very angles its cannon fires at (NOSE_DOWN, NOSE_UP; the
speeds are CANNON_* in src/player.c).

The model is in pixels: x to the nose, y up, z to its left side, which is
the side seen as it flies left. It is lit from above, drawn SS times too
big, and each pixel takes the color most of it has.
"""

from __future__ import annotations

import math

import numpy as np

W, H = 40, 20
SS = 6

NOSE_DOWN = 16.3   # degrees: 28 down for 96 across
NOSE_UP = 9.5      # 16 up for 96 across

# Palette entries (pal.CHOPPER), dark to light.
WHITE, RED, GLASS = (2, 3, 4, 5), (6, 7, 8), (9, 10, 11)
SKID, MAST, BLUR, NAV = 12, 13, 14, 15


def ellipsoid(p, c, r):
    q = (p - np.array(c)) / np.array(r)
    k = np.sqrt((q ** 2).sum(-1))
    return (k - 1) * min(r)


def capsule(p, a, b, ra, rb=None):
    a, b = np.array(a, float), np.array(b, float)
    rb = ra if rb is None else rb
    t = np.clip(((p - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1)
    return np.sqrt(((p - a - t[..., None] * (b - a)) ** 2).sum(-1)) - (ra + (rb - ra) * t)


BODY = ((3.0, 0.2, 0), (9.6, 4.9, 4.8))


def parts(p):
    """Each part's distance, and what it is made of."""
    return [
        (ellipsoid(p, *BODY), "body"),
        (ellipsoid(p, (-1.5, 4.4, 0), (5.6, 2.0, 2.5)), "engine"),
        (capsule(p, (-4, 1.6, 0), (-15.5, 2.4, 0), 2.0, 0.9), "boom"),
        (ellipsoid(p, (-16.0, 4.4, 0), (1.6, 3.1, 0.7)), "fin"),
        (ellipsoid(p, (-13.0, 2.4, 0), (1.4, 0.6, 3.2)), "fin"),
        (capsule(p, (-1, 5.5, 0), (-1, 7.6, 0), 0.75), "mast"),
        *[(capsule(p, (-5.5, -7.1, z), (7.5, -7.1, z), 0.62), "skid") for z in (-4.6, 4.6)],
        *[(capsule(p, (7.5, -7.1, z), (9, -6.2, z), 0.6), "skid") for z in (-4.6, 4.6)],
        *[(capsule(p, (x, -3.2, 0.55 * z), (x, -7.1, z), 0.55), "skid") for x in (-2.5, 5.5) for z in (-4.6, 4.6)],
    ]


def turn(yaw, pitch, roll):
    """Model to view: x right, y up, z toward the eye. Yaw 0 faces left, 90 the eye."""
    y, q, r = (math.radians(v) for v in (yaw, pitch, roll))
    rx = np.array([[1, 0, 0], [0, math.cos(r), -math.sin(r)], [0, math.sin(r), math.cos(r)]])
    rz = np.array([[math.cos(q), math.sin(q), 0], [-math.sin(q), math.cos(q), 0], [0, 0, 1]])  # nose down
    # The nose (x) goes to screen left at yaw 0 and to the eye at 90.
    ry = np.array([[-math.cos(y), 0, math.sin(y)], [0, 1, 0], [math.sin(y), 0, math.cos(y)]])
    return ry @ rz @ rx


def color(kind, p, n, dith):
    """Palette entries for points p with view normals n."""
    light = n @ (np.array([-0.35, 0.8, 0.5]) / np.linalg.norm([-0.35, 0.8, 0.5]))
    s = np.clip(light * 0.62 + 0.45 + dith * 0.06, 0, 0.999)
    pick = lambda ramp: np.array(ramp)[(s * len(ramp)).astype(int)]
    if kind == "body":
        x, y, z = p[..., 0], p[..., 1], p[..., 2]
        out = np.where(y < -1.3 + 0.05 * (x - 3), pick(RED), pick(WHITE))
        screen = (x > 6.2 - 0.25 * y) & (y > -0.9) & (np.abs(z) < 3.7)  # the windscreen
        door = (x > 0.6) & (x < 5.0 - 0.25 * y) & (y > -0.5) & (y < 3.0) & (np.abs(z) > 2.6)
        glass = np.where(y > 2.2, GLASS[2], np.where(y > -0.2, GLASS[1], GLASS[0]))
        return np.where(screen, glass, np.where(door, np.where(y > 1.6, GLASS[1], GLASS[0]), out))
    if kind == "engine":
        return pick(RED)
    if kind == "boom":
        return np.where(p[..., 0] < -14.5, pick(RED), pick(WHITE[1:]))
    if kind == "fin":
        return pick(RED)
    return np.full(s.shape, MAST if kind == "mast" else SKID)


def render(yaw, pitch=0.0, roll=0.0, dx=0.0, dy=0.0, parts=parts, color=color):
    """The chopper (or whatever `parts` and `color` make) without its rotors, no
    outline. dx, dy move it on the frame."""
    m = turn(yaw, pitch, roll)
    ys, xs = np.mgrid[0:H * SS, 0:W * SS]
    vx = (xs + 0.5) / SS - 20 - dx
    vy = 11.7 - (ys + 0.5) / SS + dy
    eye = np.stack([vx, vy, np.full(vx.shape, 26.0)], -1)
    at = eye.copy()
    hit = np.zeros(vx.shape, bool)
    which = np.zeros(vx.shape, int)
    dist = lambda v: np.stack([d for d, _ in parts(v @ m)])   # view to model: the transpose
    for _ in range(60):
        d = dist(at)
        k, near = d.argmin(0), d.min(0)
        new = (near < 0.03) & ~hit
        which[new] = k[new]
        hit |= new
        at[..., 2] -= np.where(hit, 0, np.maximum(near * 0.7, 0.02))
    e = 0.05
    n = np.stack([dist(at + np.eye(3)[i] * e).min(0) - dist(at - np.eye(3)[i] * e).min(0) for i in range(3)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True) + 1e-9
    kinds = [k for _, k in parts(at[:1, :1] @ m)]
    dith = ((xs // SS + ys // SS) % 2) - 0.5
    px = np.zeros(vx.shape, np.uint8)
    p = at @ m
    for i, kind in enumerate(kinds):
        w = hit & (which == i)
        px[w] = color(kind, p, n, dith)[w]
    # Down to size: a pixel is what most of it is; thin skids need less to show.
    cells = px.reshape(H, SS, W, SS).swapaxes(1, 2).reshape(H, W, SS * SS)
    out = np.zeros((H, W), np.uint8)
    for y in range(H):
        for x in range(W):
            c = np.bincount(cells[y, x], minlength=16)
            thin = c[SKID] >= SS * SS * 0.34
            if SS * SS - c[0] >= SS * SS * 0.48 or thin:
                c[0] = 0
                out[y, x] = c.argmax()
    return out, m


def outline(px):
    on = np.pad((px != 0) & (px != SKID), 1)  # the skids are dark, and thin, as they are
    near = on[:-2, 1:-1] | on[2:, 1:-1] | on[1:-1, :-2] | on[1:-1, 2:]
    out = px.copy()
    out[(px == 0) & near] = 1
    return out


def rotors(px, m, phase, dx, dy, tail=True):
    """The main rotor over it, and the tail's, in one of two phases."""
    out = px.copy()

    def dot(p, c, over=True):
        v = m @ np.array(p, float)
        x, y = int(math.floor(20 + dx + v[0])), int(math.floor(11.7 + dy - v[1]))
        if 0 <= x < W and 0 <= y < H and (over or out[y, x] == 0):
            out[y, x] = c

    R = 16.5
    ang = math.radians(8 if phase == 0 else 98)
    for k in range(int(-R * 3), int(R * 3) + 1):
        d = k / 3
        # The blade, and across it the blur of where it was.
        dot((-1 + d * math.cos(ang), 8.2, d * math.sin(ang)), SKID if abs(d) < R - 2 else BLUR)
        if abs(d) > 5 and int(abs(d)) % 3 != phase:
            dot((-1 + d * math.sin(ang), 8.2, d * math.cos(ang)), BLUR, over=False)
    for k in range(-9, 10) if tail else ():
        d = k / 3
        c, s = (0.35, 0.94) if phase == 0 else (0.94, -0.35)
        if abs(d) > 0.6:
            dot((-16.4 + d * c, 4.2 + d * s, 1.4), BLUR if abs(d) > 2 else MAST)
    return out


# Frame pairs, in the order of F_* in src/player.c: yaw, pitch, roll, and
# where to put it so that it stays in the frame.
POSES = [
    (4, 0, 0, 0, 0),                 # side
    (4, NOSE_DOWN, 0, 0, -0.8),      # nose down
    (4, -NOSE_UP, 0, 0, -1.0),    # nose up
    (48, 0, 0, 0, 0),                # three-quarter
    (90, 0, 0, 0, 0),                # front
    (90, 0, 12, 0, -0.6),            # front, banking to its right (screen left)
]


def chopper():
    """Frames, in pairs (two rotor phases)."""
    frames = []
    for yaw, pitch, roll, dx, dy in POSES:
        px, m = render(yaw, pitch, roll, dx, dy)
        px = outline(px)
        for phase in (0, 1):
            frames.append(rotors(px, m, phase, dx, dy, tail=yaw < 60))
    return frames
