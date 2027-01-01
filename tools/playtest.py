#!/usr/bin/env python3
"""Run an emulator script against the built ROM, with symbols filled in.

The emulator's --script language addresses memory by number, and the
numbers move every build. Write {name} in a script instead, and this
fills in the address of that symbol from the ELF. {name+1} works too.

Built-in scripts (pass the name instead of a file):
  screens  a screenshot of the title on each level, a start and the pause
  flight   take off and fly west, shooting and bombing, with screenshots
  rescue   breach a prison, land, load hostages, unload them at home
  campaign empty every prison and clear the sector
  ambush   sit under fire, without invulnerability
  gameover lose every chopper
  scores   bring 16 home (the first is due an extra chopper), quit: initials,
           the table, the machine off and on, and the table on its own
  load     run out of rounds and bombs, and reload at home
  train    level 4 (--stage 4): stop the train, empty it, be run over
  lights   level 4: a searchlight and its flak
  traingun level 4: wait by the train while its gun is repaired
  runover  level 4: hostages left on the track; a missile site; flying backward
  ice      level 3 (--stage 3): the ice breaks; the gunship comes
  soak     fly about holding fire through a full storm, invulnerable,
           printing dropped frames

test_stats (dumped by the scripts) is: state, cargo, saved, lost, lives,
breached prisons (a bit each), score (2 bytes), storm strength (0-16), hostages still in the prisons. Dump that rather than the
game's own variables, which can be stale in memory.

Usage:
  tools/playtest.py rescue [--out DIR]
  tools/playtest.py my_script.txt [--out DIR]
  tools/playtest.py soak --phi2 4000     # the 6502 at half speed: does it still keep up?
"""

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build" / "llvm-mos" / "release" / "RPMegaChopperII"
ROM = BUILD / "RPMegaChopperII.rp6502"
ELF = BUILD / "RPMegaChopperII.elf"
NM = Path.home() / ".rp6502" / "llvm-mos" / "bin" / "llvm-nm"
# The build puts the emulator beside the ROM.
EMU = BUILD / ("rp6502-emu.exe" if sys.platform == "win32" else "rp6502-emu")

def le(v, n=4):
    return " ".join(f"${(v >> (8 * i)) & 0xFF:02X}" for i in range(n))


def _assets():
    """Where things are, from the generated src/gen/assets.h."""
    text = (ROOT / "src" / "gen" / "assets.h").read_text()
    defs = {k: int(v) for k, v in re.findall(r"#define (\w+) (-?\d+)\b", text)}
    rows = re.search(r"level_cols\[LEVEL_BANKS\]\[NUM_COMPOUNDS\] = \{(.*)\};", text).group(1)
    doors = [[(int(c) + defs["DOOR_COL"]) * 16 for c in row.split(",") if int(c)]  # each door's left edge
             for row in re.findall(r"\{([^}]*)\}", rows)]
    home = (defs["HOME_PAD_X0"] + defs["HOME_PAD_X1"] - 40) // 2  # chopper x, on the pad
    return doors, home


LEVEL_DOORS, HOME_X = _assets()  # a row a level, west to east; the chopper lands at HOME_X at home
THIN_ICE = 2                     # the level (from 0) whose ice breaks under a landed chopper
TRAIN = 3                        # the level with a prison on a train, its fourth
PRISONS = {THIN_ICE: (24, 20, 12, 8), TRAIN: (0, 24, 16, 8)}  # hostages in each, where they aren't 16 (level.c)


# Put the chopper at world (x, y), hovering, with the camera on it.
def place(x, y):
    return (f"poke {{debug_warp_y}} {le(y, 2)}\n"
            f"poke {{debug_warp_x}} {le(x, 2)}\n")


# Level 4: send the train out of the west tunnel now. A crater at 780 stops it with its door at TRAIN_DOOR.
TRAIN_OUT = "poke {debug_train} 1\n"
TRAIN_DOOR = 648


def tap(key):
    return f"press {key}\nrun 2\nrelease {key}\n"


def sit(x, frames, hop):
    """Land at x and stay to load up. On thin ice, hop: a short way along every
    300 frames, and back."""
    if not hop:
        return place(x, 150) + f"press s\nrun 40\nrelease s\nrun {frames}\n"
    return "".join(place(x + 48 * (k % 3 - 1), 160) + "press s\nrun 30\nrelease s\nrun 270\n"
                   for k in range(-(-frames // 300)))


def builtins(level):
    """The built-in scripts, for a level (from 0)."""
    DOORS = LEVEL_DOORS[level]
    EAST_DOOR = DOORS[-1]
    ice = level == THIN_ICE
    return {
        "screens": (
            "run 60\nshot \"{out}/title1.png\"\n" + tap("right") + "run 30\nshot \"{out}/title2.png\"\n"
            + tap("right") + "run 60\nshot \"{out}/title3.png\"\n" + tap("left") + "run 60\n"
            + tap("left") + "run 10\n" + tap("z") + "run 60\nshot \"{out}/start.png\"\n"
            + tap("enter") + "run 10\nshot \"{out}/pause.png\"\n"
        ),
        # Fly west from the helipad across the map, firing.
        "flight": (
            "run 30\n"
            "shot \"{out}/01_title.png\"\n"
            "press z\nrun 2\nrelease z\n"
            "run 60\n"
            "shot \"{out}/02_home_base.png\"\n"
            "press w\nrun 30\nrelease w\n"
            "press a\n"
            + "".join("run 21\npress w\nrun 9\nrelease w\n" for _ in range(6))
            + "shot \"{out}/03_in_flight.png\"\n"
            "press z\n"
            + "".join("run 21\npress w\nrun 9\nrelease w\n" for _ in range(6))
            + "release z\n"
            "shot \"{out}/04_firing.png\"\n"
            "release a\n"
            "press x\nrun 8\nshot \"{out}/04b_turning.png\"\nrelease x\nrun 14\n"
            "press c\nrun 2\nrelease c\nrun 20\n"
            "shot \"{out}/05_bombing.png\"\n"
            "run 60\n"
            "shot \"{out}/06_tundra.png\"\n"
            "dump {lag_frames} 2\n"
            "dump {test_stats} 10\n"
        ),
        # Shoot open the nearest prison, land, load up, fly home and unload.
        "rescue": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\n"
            "poke {chopper_invulnerable} 1\n"
            + place(EAST_DOOR + 84, 172)
            + "press a\nrun 2\nrelease a\nrun 4\n"
            "press z\nrun 30\nrelease z\nrun 20\n"
            "shot \"{out}/01_breach.png\"\n"
            "dump {test_stats} 10\n"
            + place(EAST_DOOR - 4, 150)
            + "press s\nrun 40\nrelease s\n"
            "run 400\n"
            "shot \"{out}/02_boarding.png\"\n"
            "run 1000\n"
            "shot \"{out}/03_boarded.png\"\n"
            "dump {test_stats} 10\n"
            # Home: climb, then put it over the helipad and set it down.
            "press w\nrun 10\nrelease w\n"
            + place(HOME_X, 150)
            + "press s\nrun 40\nrelease s\nrun 60\n"
            "shot \"{out}/04_unloading.png\"\n"
            "run 700\n"
            "shot \"{out}/05_home.png\"\n"
            "dump {test_stats} 10\n"
            "dump {lag_frames} 2\n"
        ),
        # Empty every prison in turn and fly everyone home: the sector clears.
        "campaign": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\npoke {chopper_invulnerable} 1\n"
            + "".join(
                place(door + 84, 172)
                + "press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\nrun 20\n"
                + "".join(
                    sit(door - 4, 1500, ice)
                    + f"shot \"{{out}}/c{k}_loaded{trip}.png\"\n"
                    "dump {test_stats} 10\n"
                    "press w\nrun 10\nrelease w\n"
                    + place(HOME_X, 150)
                    + "press s\nrun 40\nrelease s\nrun 800\n"
                    "dump {test_stats} 10\n"
                    for trip in range(2 if PRISONS.get(level, (16,) * 4)[3 - k] > 16 else 1))
                for k, door in enumerate(reversed(DOORS))
            )
            + ("" if level != TRAIN else
               place(780, 100) + "press c\nrun 2\nrelease c\nrun 60\n" + place(720, 60) + TRAIN_OUT + "run 560\n"
               + place(TRAIN_DOOR + 64, 172) + "press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\n"
               + sit(TRAIN_DOOR - 20, 1500, False) + "shot \"{out}/c_train.png\"\ndump {test_stats} 10\n"
               "press w\nrun 10\nrelease w\n" + place(HOME_X, 150) + "press s\nrun 40\nrelease s\nrun 800\n")
            + "run 400\nshot \"{out}/c_clear.png\"\ndump {test_stats} 10\n"
        ),
        # Level 3: sit on the ice until it breaks, with hostages round the
        # chopper; then a new chopper goes up high and meets the gunship.
        "ice": (
            "run 30\npress z\nrun 2\nrelease z\nrun 60\npoke {chopper_invulnerable} 1\n"
            + place(EAST_DOOR + 84, 172)
            + "press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\n"
            + place(EAST_DOOR + 60, 40) + "run 380\n" + place(EAST_DOOR + 60, 165)
            + "press s\nrun 30\nrelease s\nrun 150\nshot \"{out}/i1_cracks.png\"\ndump {test_stats} 10\n"
            "run 120\nshot \"{out}/i2_giving_way.png\"\nrun 70\npoke {chopper_invulnerable} 0\n"
            "run 25\nshot \"{out}/i3_broken.png\"\nrun 40\nshot \"{out}/i4_broken.png\"\n"
            "dump {test_stats} 10\nrun 600\npoke {chopper_invulnerable} 1\n"
            + place(DOORS[-2] + 84, 172)
            + "press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\n"
            + place(DOORS[-2] + 116, 60)
            + "".join(f"press w\nrun 2\nrelease w\nrun 6\n" + (f"shot \"{{out}}/g{k // 12}.png\"\n" if k % 12 == 11 else "")
                      for k in range(72))
            + "dump {lag_frames} 2\ndump {test_stats} 10\n"
        ),
        # Real danger, no invulnerability: open the first prison, wait on the
        # ground while the tanks roll in, then hover high above their flak,
        # then sit on the ground at the second prison until the bomber comes.
        "ambush": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\n"
            + place(EAST_DOOR + 84, 172)
            + "press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\nrun 20\n"
            "press s\nrun 30\nrelease s\nrun 400\n"
            "shot \"{out}/a1_tanks.png\"\ndump {test_stats} 10\n"
            "press w\nrun 100\nrelease w\n"
            + "".join("press w\nrun 2\nrelease w\nrun 5\n" for _ in range(60))
            + "shot \"{out}/a2_high.png\"\ndump {test_stats} 10\n"
            "poke {chopper_invulnerable} 1\n"
            + place(DOORS[-2] + 116, 172)
            + "press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\n"
            "press s\nrun 30\nrelease s\n"
            + "".join(f"run 60\nshot \"{{out}}/a3_ground_{k}.png\"\n" for k in range(8))
            + "dump {test_stats} 10\n"
        ),
        # Level 4 (--stage 4): blow up the track in the train's way, open the
        # prison car, load up, watch it leave; then be run over by it.
        "train": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\npoke {chopper_invulnerable} 1\n"
            + place(120, 60) + TRAIN_OUT + "run 25\nshot \"{out}/t1_tunnel.png\"\n"
            + place(780, 100) + "press c\nrun 2\nrelease c\nrun 60\nshot \"{out}/t2_crater.png\"\n"
            + place(700, 90) + "run 440\nshot \"{out}/t3_stopped.png\"\ndump {train_stopped} 1\n"
            # Beside the gun car, low; then a bomb on the door.
            + "".join(place(720, 130) + f"run 25\nshot \"{{out}}/t4_gun{k}.png\"\n" for k in range(2))
            + place(TRAIN_DOOR - 20, 100) + "press c\nrun 2\nrelease c\nrun 50\nshot \"{out}/t5_open.png\"\ndump {test_stats} 10\n"
            + place(TRAIN_DOOR - 20, 160) + "press s\nrun 30\nrelease s\nrun 300\nshot \"{out}/t6_loading.png\"\ndump {test_stats} 10\n"
            "run 640\nshot \"{out}/t7_whistle.png\"\nrun 160\nshot \"{out}/t8_left.png\"\ndump {test_stats} 10\n"
            "poke {chopper_invulnerable} 0\n"
            + place(900, 160) + "press s\nrun 30\nrelease s\n" + TRAIN_OUT
            + "run 330\nshot \"{out}/t9_warning.png\"\nrun 150\nshot \"{out}/t10.png\"\nrun 60\nshot \"{out}/t11.png\"\nrun 60\n"
            "dump {test_stats} 10\ndump {lag_frames} 2\n"
        ),
        # Level 4: hover high by a searchlight until the flak comes; the cannon does it no harm.
        "lights": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\npoke {chopper_invulnerable} 1\n"
            + place(880, 60)
            + "".join(f"press w\nrun 3\nrelease w\nrun 10\n" + (f"shot \"{{out}}/l{k:02}.png\"\n" if k % 3 == 2 else "") for k in range(36))
            + "dump {lag_frames} 2\n" + place(950, 178) + "press z\nrun 24\nrelease z\nshot \"{out}/m_shot.png\"\nrun 30\n"
            + place(880, 60) + "run 10\nshot \"{out}/m_still.png\"\ndump {test_stats} 10\ndump {lag_frames} 2\n"
        ),
        # Level 4: bomb the train's gun, land at the door and wait there while it
        # is repaired. Dumps every half second from the bomb: when is the chopper lost?
        "traingun": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\npoke {chopper_invulnerable} 1\n"
            + place(780, 100) + "press c\nrun 2\nrelease c\nrun 60\n" + place(700, 60) + TRAIN_OUT + "run 560\n"
            + place(TRAIN_DOOR - 20, 100) + "press c\nrun 2\nrelease c\nrun 50\n"
            + place(TRAIN_DOOR + 32, 110) + "press c\nrun 2\nrelease c\nrun 28\n"
            + place(TRAIN_DOOR - 20, 165) + "poke {chopper_invulnerable} 0\npress s\nrun 30\nrelease s\n"
            + "".join(f"run 30\ndump {{test_stats}} 5\n" + (f"shot \"{{out}}/u{k}.png\"\n" if k in (11, 12, 13, 18) else "")
                      for k in range(30))
            + "dump {lag_frames} 2\n"
        ),
        # Level 4: open the train and stay in the air: four come out and no more.
        # The train comes by again and runs them over. Then a missile site, and a
        # turn at full speed: dumps chopper_vel_x as it slows.
        "runover": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\npoke {chopper_invulnerable} 1\n"
            + place(780, 100) + "press c\nrun 2\nrelease c\nrun 60\n" + place(700, 60) + TRAIN_OUT + "run 560\n"
            + place(TRAIN_DOOR - 20, 100) + "press c\nrun 2\nrelease c\nrun 50\n"
            + "".join(place(TRAIN_DOOR - 20, 60) + "run 100\n" for _ in range(3))
            + "shot \"{out}/r1_four.png\"\ndump {test_stats} 10\n" + TRAIN_OUT
            + "".join(place(TRAIN_DOOR - 20, 60) + "run 100\n" for _ in range(5))
            + "shot \"{out}/r2_hit.png\"\ndump {test_stats} 10\n"
            + "run 100\n" + place(EAST_DOOR + 110, 70)
            + "".join(f"run 12\nshot \"{{out}}/r3_site{k:02}.png\"\n" for k in range(14))
            + place(EAST_DOOR + 90, 120) + "press z\nrun 30\nrelease z\nshot \"{out}/r4_wrecked.png\"\ndump {test_stats} 10\n"
            + place(2600, 60) + "press a\nrun 60\ndump {chopper_vel_x} 2\npress e\nrun 2\nrelease e\n"
            + "run 10\ndump {chopper_vel_x} 2\n" * 4 + "release a\ndump {lag_frames} 2\n"
        ),
        # The load: turn, fire and bomb until there is nothing left, reload at
        # home. Dumps rounds, bombs, and which way it is turned (-8 left, 8 right).
        "load": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\npoke {chopper_invulnerable} 1\n"
            + place(EAST_DOOR + 400, 60)
            + "".join(f"press {k}\nrun {n}\nrelease {k}\ndump {{turned}} 1\n"
                      for k, n in (("e", 20), ("e", 6), ("q", 5), ("e", 3), ("e", 20), ("x", 20), ("x", 20)))
            + "press z\nrun 5\nshot \"{out}/w1_firing.png\"\n"
            + "press w\nrun 100\nrelease w\ndump {rounds} 1\npress w\nrun 100\nrelease w\ndump {rounds} 1\n"
            "press w\nrun 250\nrelease w\nrelease z\ndump {rounds} 1\nshot \"{out}/w2_empty.png\"\n"
            + "press c\nrun 2\nrelease c\npress w\nrun 60\nrelease w\ndump {bombs} 1\n" * 9
            + "press c\nrun 2\nrelease c\nshot \"{out}/w3_no_bombs.png\"\n"
            + place(HOME_X, 150)
            + "press s\nrun 40\nrelease s\ndump {rounds} 1\ndump {bombs} 1\nrun 90\ndump {rounds} 1\ndump {bombs} 1\n"
            "shot \"{out}/w4_reloaded.png\"\ndump {lag_frames} 2\n"
        ),
        # Free a prison, load up, then lose all three choppers (shot down by
        # the test) and check the game ends.
        "gameover": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\npoke {chopper_invulnerable} 1\n"
            + place(EAST_DOOR + 84, 172)
            + "press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\n"
            "press s\nrun 30\nrelease s\nrun 600\npoke {chopper_invulnerable} 0\n"
            + "".join(place(EAST_DOOR + 84, 160) + "run 200\npoke {debug_kill} 1\nrun 240\n" for _ in range(3))
            + "shot \"{out}/gameover.png\"\ndump {test_stats} 10\n"
        ),
        # A game good enough for the high scores, left from the pause.
        "scores": (
            "run 30\npress z\nrun 2\nrelease z\nrun 30\npoke {chopper_invulnerable} 1\npoke {to_extend} 1\n"
            + place(EAST_DOOR + 84, 172)
            + "press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\nrun 20\n"
            + sit(EAST_DOOR - 4, 1500, ice) + "press w\nrun 10\nrelease w\n"
            + place(HOME_X, 150) + "press s\nrun 40\nrelease s\nrun 100\nshot \"{out}/s1_extra.png\"\nrun 700\n"
            "dump {test_stats} 10\n"
            + tap("enter") + "run 10\n" + tap("down") + "run 10\n" + tap("enter") + "run 60\nshot \"{out}/s2_new.png\"\n"
            + tap("up") + "run 10\n" + tap("up") + "run 5\n" + tap("z") + "run 20\n" + tap("down") + "run 5\n"
            + tap("z") + "run 20\nshot \"{out}/s3_typing.png\"\n" + tap("0x29") + "run 10\n" + tap("down") + "run 5\n"
            + tap("z") + "run 5\n" + tap("z") + "run 60\nshot \"{out}/s4_table.png\"\n"
            + tap("z") + "run 60\nshot \"{out}/s5_title.png\"\n"
            # A game with nothing done goes straight to the title.
            + tap("z") + "run 60\n" + tap("enter") + "run 10\n" + tap("down") + "run 10\n" + tap("enter")
            + "run 60\nshot \"{out}/s6_straight.png\"\ndump {lag_frames} 2\n"
            "sys stop\nload \"{rom}\"\nrun 1300\nshot \"{out}/s7_after_restart.png\"\nrun 700\nshot \"{out}/s8_title.png\"\n"
            "dump {lag_frames} 2\n"
        ),
        "soak": (
            "run 30\npress z\nrun 2\nrelease z\npoke {chopper_invulnerable} 1\npoke {debug_storm} 16\n"
            + "".join(
                f"press {k}\nrun 120\nshot \"{{out}}/soak_{i}.png\"\ndump {{lag_frames}} 2\nrelease {k}\n"
                for i, k in enumerate("wazwazxzdwzs")
            )
        ),
    }


def symbols():
    out = subprocess.run([str(NM), str(ELF)], capture_output=True, text=True, check=True).stdout
    syms = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3:
            syms[parts[2]] = int(parts[0], 16)
    return syms


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("script")
    ap.add_argument("--out", default=tempfile.gettempdir())
    ap.add_argument("--seed", default="3")
    ap.add_argument("--stage", type=int, default=1, help="the stage a built-in script plays (1 up)")
    ap.add_argument("--phi2", help="6502 clock in kHz (default 8000); lower it to measure CPU headroom")
    args = ap.parse_args()
    args.out = str(Path(args.out).resolve())
    Path(args.out).mkdir(parents=True, exist_ok=True)
    text = builtins((args.stage - 1) % len(LEVEL_DOORS)).get(args.script)
    if text is None:
        text = Path(args.script).read_text()
    elif args.stage > 1:
        # Once the title is up: the C startup clears memory before that.
        text = text.replace("run 30\n", f"run 30\npoke {{first_level}} {le(args.stage - 1, 1)}\n", 1)
    if not ROM.exists() or not EMU.exists():
        sys.exit(f"{ROM} or its emulator is missing: build the llvm-mos/Release preset first")
    syms = symbols()

    def sub(m):
        name, plus = m.group(1), m.group(2)
        if name == "out":
            return args.out
        if name == "rom":
            return str(ROM)
        if name == "stage":
            return str(args.stage - 1)
        if name not in syms:
            sys.exit(f"unknown symbol {name}")
        return hex(syms[name] + (int(plus) if plus else 0))

    text = re.sub(r"\{([\w.]+)(?:\+(\d+))?\}", sub, text)
    with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as f:
        f.write(text)
    cmd = [str(EMU), str(ROM), "--memseed", args.seed, "--mute", "--script", f.name,
           "--save-file", f.name + ".sav"]  # the one beside the ROM is the player's
    if args.phi2:
        cmd += ["--phi2", args.phi2]
    # The high score is a file in the current folder: keep the player's own out of it.
    with tempfile.TemporaryDirectory() as cwd:
        r = subprocess.run(cmd, cwd=cwd)
    sys.exit(r.returncode)


if __name__ == "__main__":
    main()
