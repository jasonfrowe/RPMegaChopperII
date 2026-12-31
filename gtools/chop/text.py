"""The text's font, its icons, and the map's blips.

Mode 1 text, 8x8. The game gives each line of a character its own palette
(a mode 1 program per scanline, src/hud.c), so a color can differ from line
to line: that is what shades the letters, and what makes the thin edges of a
message's panel out of a cell's background color. From RP6502_Astro_Wing.

images/text.bin is eight pages of 256 bytes, one for each line: that line of
glyphs 0-127, its palette (32 bytes), then room for the game's configs, and
in the first pages' last 32 bytes the palettes in PAGE_PALS.
"""

from __future__ import annotations

import numpy as np

from . import guns
from .pal import rgb555

# Rows from the top, a bit a pixel, the left one the highest. The letters
# are those of RP6502_Astro_Wing and RP6502_Driver.
LETTERS = {
    "A": "1C 36 63 63 7F 63 63", "B": "7E 63 63 7E 63 63 7E", "C": "1E 33 60 60 60 33 1E", "D": "7C 66 63 63 63 66 7C",
    "E": "7F 60 60 7E 60 60 7F", "F": "7F 60 60 7E 60 60 60", "G": "1F 30 60 67 63 33 1F", "H": "63 63 63 7F 63 63 63",
    "I": "3F 0C 0C 0C 0C 0C 3F", "J": "0F 03 03 03 03 63 3E", "K": "63 66 6C 78 7C 6E 67", "L": "60 60 60 60 60 60 7F",
    "M": "63 77 7F 7F 6B 63 63", "N": "63 73 7B 7F 6F 67 63", "O": "3E 63 63 63 63 63 3E", "P": "7E 63 63 63 7E 60 60",
    "Q": "3E 63 63 63 6F 66 3D", "R": "7E 63 63 67 7C 6E 67", "S": "3C 66 60 3E 03 63 3E", "T": "3F 0C 0C 0C 0C 0C 0C",
    "U": "63 63 63 63 63 63 3E", "V": "63 63 63 77 3E 1C 08", "W": "63 63 6B 7F 7F 77 63", "X": "63 77 3E 1C 3E 77 63",
    "Y": "33 33 33 1E 0C 0C 0C", "Z": "7F 07 0E 1C 38 70 7F",
    "0": "1C 26 63 63 63 32 1C", "1": "0C 1C 0C 0C 0C 0C 3F", "2": "3E 63 07 1E 3C 70 7F", "3": "3F 06 0C 1E 03 63 3E",
    "4": "0E 1E 36 66 7F 06 06", "5": "7E 60 7E 03 03 63 3E", "6": "1E 30 60 7E 63 63 3E", "7": "7F 63 06 0C 18 18 18",
    "8": "3E 63 63 3E 63 63 3E", "9": "3E 63 63 3F 03 06 3C",
    "!": "1C 1C 1C 18 18 00 18", "'": "0C 0C 18 00 00 00 00", ".": "00 00 00 00 00 18 18", ",": "00 00 00 00 18 18 30",
    ":": "00 18 18 00 18 18 00", "-": "00 00 00 3E 00 00 00", "+": "00 0C 0C 3F 0C 0C 00", "/": "03 06 06 0C 18 18 30",
    ">": "30 38 3C 3E 3C 38 30", "<": "06 0E 1E 3E 1E 0E 06", "?": "3E 63 07 0E 0C 00 0C", "*": "08 1C 7F 3E 3E 36 22",
}

# Icons and line work, by name: assets.h gets G_<NAME> for each.
ICONS = {
    # The cargo: someone in a seat, and an empty seat.
    "PERSON": """
..###...
..###...
...#....
.#####..
.#.#.#..
...#....
..#.#...
..#.#...
""",
    "SEAT": """
........
........
........
........
........
...#....
..###...
...#....
""",
    # The spare choppers, two cells wide.
    "CHOPPER": """
#########.......
.....#..........
...######.....##
..##..#########.
.##...#######...
..#########.....
...#...#........
.########.......
""",
    # Saved: a house with a cross. Lost: a cross on a grave.
    "HOME": """
...##...
..####..
.##..##.
##.##.##
.#....#.
.##..##.
.######.
........
""",
    "LOST": """
...##...
...##...
.######.
.######.
...##...
...##...
...##...
........
""",
    # The load: rounds, and bombs.
    "ROUNDS": """
........
..#..#..
.##.##..
.##.##..
.##.##..
........
.##.##..
........
""",
    "BOMBS": """
.#.##.#.
..####..
...##...
..####..
..####..
..####..
...##...
........
""",
    # The map's frame.
    "MAP_TOP": "FF 00 00 00 00 00 00 00",
    "MAP_FLOOR": "00 00 00 FF 00 00 00 00",
    "MAP_LEFT": "01 01 01 01 01 01 01 01",
    "MAP_RIGHT": "80 80 80 80 80 80 80 80",
    "MAP_TOP_LEFT": "00 01 01 01 01 01 01 01",
    "MAP_TOP_RIGHT": "00 80 80 80 80 80 80 80",
    "MAP_END_LEFT": "01 01 01 00 00 00 00 00",
    "MAP_END_RIGHT": "80 80 80 00 00 00 00 00",
    # The status bar's top and bottom lines.
    "BAR_TOP": "FF 00 00 00 00 00 00 00",
    "BAR_END": "00 00 00 00 00 00 00 FF",
    # A panel's left and right sides, and their ends in its top and bottom rows.
    "SIDE_L": "80 80 80 80 80 80 80 80",
    "SIDE_R": "01 01 01 01 01 01 01 01",
    "CORNER_TL": "00 00 00 00 80 80 80 80",
    "CORNER_TR": "00 00 00 00 01 01 01 01",
    "CORNER_BL": "80 80 80 80 00 00 00 00",
    "CORNER_BR": "01 01 01 01 00 00 00 00",
}
HILLS = 96       # G_HILLS: the map's skyline, HILL_CELLS glyphs
HILL_CELLS = 16


def rows(spec):
    """An icon's cells, each 8 bytes."""
    if "\n" not in spec:
        return [[int(v, 16) for v in spec.split()]]
    lines = spec.strip("\n").split("\n")
    assert len(lines) == 8, spec
    w = len(lines[0])
    assert w % 8 == 0 and all(len(ln) == w for ln in lines), spec
    return [[int(ln[x:x + 8].replace("#", "1").replace(".", "0"), 2) for ln in lines] for x in range(0, w, 8)]


def codes():
    """{name: first glyph code}, from 1 up."""
    out, at = {}, 1
    for name, spec in ICONS.items():
        out[name] = at
        at += len(rows(spec))
    assert at <= 32
    return out


def glyphs():
    a = np.zeros((128, 8), np.uint8)
    for ch, spec in LETTERS.items():
        a[ord(ch), :7] = [int(v, 16) for v in spec.split()]
    for name, code in codes().items():
        for k, cell in enumerate(rows(ICONS[name])):
            a[code + k] = cell
    # The skyline: three ranges of peaks, over the row's 8 lines.
    x = np.arange(HILL_CELLS * 8)
    tri = lambda period, phase: np.abs((x + phase) % period - period / 2) / (period / 2)
    height = np.maximum.reduce([7 * tri(46, 9) - 1, 5 * tri(27, 3), 4 * tri(17, 12)]).round().astype(int).clip(1, 7)
    for l in range(8):
        a[HILLS:HILLS + HILL_CELLS, l] = np.packbits(height >= 8 - l)
    return a


def ramp(*stops):
    """A color for each of a letter's 7 lines, from the first to the last."""
    def at(line):
        t = min(line, 6) / 6 * (len(stops) - 1)
        i = min(int(t), len(stops) - 2)
        return tuple(int(round(p + (q - p) * (t - i))) for p, q in zip(stops[i], stops[i + 1]))
    return at


FILL, FILL_LOW, TRIM = (18, 26, 62), (10, 14, 38), (92, 140, 214)
# Text colors (C_* in src/hud.h). 1-3 are a panel's middle, top and bottom
# rows, 13 its line, 15 its corners.
RAMPS = {
    4: ramp((132, 150, 198), (96, 114, 166)),                      # dim
    5: ramp((214, 255, 220), (84, 226, 130), (24, 150, 92)),       # green
    6: ramp((255, 224, 150), (255, 146, 52), (214, 74, 24)),       # orange
    7: ramp((255, 255, 255), (240, 246, 255), (156, 182, 226)),    # white
    8: ramp((255, 250, 190), (255, 212, 60), (232, 128, 20)),      # gold
    9: ramp((255, 176, 150), (250, 70, 58), (178, 22, 48)),        # red
    10: ramp((230, 255, 214), (134, 240, 120), (36, 164, 90)),     # light green
    11: ramp((226, 255, 255), (104, 220, 255), (40, 136, 226)),    # cyan
    12: ramp((206, 214, 232), (150, 162, 192)),                    # grey
    14: ramp((228, 255, 246), (110, 246, 206), (30, 160, 150)),    # aurora
}


def line_palette(l):
    p = [0] * 16
    mid = lambda t: rgb555(tuple(int(a + (b - a) * t) for a, b in zip(FILL, FILL_LOW)))
    p[1] = mid(0.5)
    p[2] = 0 if l < 4 else rgb555(TRIM) if l == 4 else mid(0)
    p[3] = 0 if l > 3 else rgb555(TRIM) if l == 3 else mid(1)
    for i, f in RAMPS.items():
        p[i] = rgb555(f(l))
    p[13] = rgb555(TRIM)
    p[15] = 0 if l in (3, 4) else rgb555(TRIM)
    return p


# --- The map's blips: 8x8, 2 bits a pixel, over four-color palettes --------
BLIPS = {
    "PRISON": """
........
........
........
.222222.
.333333.
.331133.
.331133.
.331133.
""",
    "HOME": """
........
...33...
..3333..
.333333.
.331133.
.311113.
.331133.
.331133.
""",
    "CHOPPER": """
.22222..
...2....
.3333..3
33113333
3333333.
.2..2...
22222...
........
""",
    "BORDER": """
.2333...
.233333.
.2333...
.2......
.2......
.2......
.2......
.2......
""",
    "PERSON": """
........
........
........
........
........
...3....
...3....
...2....
""",
    "VEHICLE": """
........
........
........
........
...33...
.333333.
.333333.
.2.22.2.
""",
    "FLYER": """
........
........
...3....
..333...
.33333..
..333...
...3....
........
""",
}
# Four-color palettes: clear, dark, middle, light. assets.h gets BLIP_PAL_<NAME>.
BLIP_PALS = {
    "SHUT": [(60, 6, 16), (255, 130, 100), (222, 44, 48)],
    "OPEN": [(255, 236, 150), (255, 206, 110), (240, 132, 40)],
    "EMPTY": [(26, 34, 60), (126, 142, 180), (92, 106, 146)],
    "HOME": [(220, 40, 48), (150, 240, 170), (232, 250, 238)],
    "CHOPPER": [(40, 110, 170), (190, 200, 224), (255, 255, 255)],
    "FLASH": [(40, 110, 170), (90, 230, 255), (120, 240, 255)],
    "PERSON": [(0, 0, 0), (90, 120, 220), (255, 176, 60)],
    "ENEMY": [(0, 0, 0), (150, 20, 30), (255, 70, 60)],
}


def blips():
    out = []
    for text in BLIPS.values():
        lines = text.strip("\n").split("\n")
        assert len(lines) == 8 and all(len(ln) == 8 for ln in lines), text
        out.append(np.array([[0 if c == "." else int(c) for c in ln] for ln in lines], np.uint8))
    return out


def page_pals():
    """The 32-byte palettes in the last 32 bytes of pages 0-4."""
    shadow = [0 if i in (0, 1, 2, 3, 13, 15) else rgb555((4, 5, 16)) for i in range(16)]
    blip = [v for p in BLIP_PALS.values() for v in [0] + [rgb555(c) for c in p]]
    from .pal import HOSTAGE2
    other = [0 if i == 0 else rgb555(c) for i, c in enumerate(HOSTAGE2)]
    gun = [0] + [rgb555(c) for c in guns.PAL] + [0] * 12
    return [shadow, blip[:16], blip[16:], other, gun]


def blob():
    g, out = glyphs(), bytearray()
    word = lambda p: b"".join(bytes((v & 0xFF, v >> 8)) for v in p)
    pages = page_pals()
    for l in range(8):
        page = bytes(g[:, l]) + word(line_palette(l))
        page += bytes(224 - len(page)) + (word(pages[l]) if l < len(pages) else bytes(32))
        out += page
    assert len(out) == 2048
    return bytes(out)


def header():
    L = ["", "/* Text: glyph codes (gtools/chop/text.py). Letters are at their ASCII codes, capitals only. */"]
    L += [f"#define G_{k} {v}" for k, v in codes().items()]
    L += [f"#define G_HILLS {HILLS}", f"#define HILL_CELLS {HILL_CELLS}",
          "/* The map's blips, 8x8, 2 bits per pixel, and their palettes. */", f"#define BLIP_FRAMES {len(BLIPS)}"]
    L += [f"#define BLIP_{k} {i}" for i, k in enumerate(BLIPS)]
    L += [f"#define BLIP_PAL_{k} {i}" for i, k in enumerate(BLIP_PALS)]
    return L
