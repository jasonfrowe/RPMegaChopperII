# Asset Generation Tools (`gtools`)

These scripts generate the graphics, sound effects and music. They are not
part of the build, so PNG and VGM/Furnace assets in `images/` and `music/`
that have been touched up by hand are never overwritten by a normal build.

## Setup

Regenerating the art requires Pillow and numpy in a virtual environment:

```sh
python3 -m venv .venv
.venv/bin/pip install -r gtools/requirements.txt
```

## Overview

| Tool | Makes |
|---|---|
| `gtools/gen_art.py` | Every graphic in `images/`, and `src/gen/assets.h` |
| `gtools/chop/` | The art itself: `far.py` (sky, aurora, mountains), `mid.py` (hills, forest, cabins, masts), `fg.py` (the ground, the four prisons, the home base), `boreal.py` (level 2's three layers: forested ridges, the lake, the forest floor), `sprites.py`, `people.py` (the hostages), `heli.py` (the chopper, a small 3D model drawn from each side), `guns.py` (the tanks' and jeeps' guns, 2 bits per pixel), `text.py` (the font, its icons and line palettes, and the map's blips), `boreal_sprites.py` (level 2's enemies), `strait.py` and `strait_sprites.py` (the same for level 3, and the cracks and the hole in its ice), `logo.py`, `pal.py` (every palette, and each level's), `tilemap.py` (cutting a layer into tiles and fitting it to a budget) |
| `gtools/art/kit.py` | The lit, outlined pixel-art shapes the sprites are drawn with, from MegaGammaForce. The rest of `gtools/art/` is MegaGammaForce's stage art and is not used here. |
| `gtools/gen_sfx.py` | OPL2 sound effects in `music/sfx.bin`, `music/sfx/*.vgm`, `src/gen/sfx_ids.h` |
| `gtools/generate_music.py` | OPL2 music via Furnace: `music/fur_levels/*.fur` and `music/*.vgm` |

## Graphics (`gtools/gen_art.py`)

```sh
.venv/bin/python gtools/gen_art.py [--preview DIR] [--sprites [NAME ...]]
```

Writes the shared sprite sheets (`images/<name>.png`, frames side by side),
`logo.png` (1 bit per pixel) and `src/gen/assets.h`, and for each level, in
`images/level<N>/`: its enemy sheets, its three tile layers
(`far_tiles.png` and `mid_tiles.png` in 8x8 tiles, `fg_tiles.png` in 16x16,
with `*_map.bin`), `palettes.bin` (every palette, with the level's own
colors) and `level.json`, the list `tools/mklevel.py` packs into
`ROM:level<N>.bin` at build time. `--preview DIR` also writes mock screens
of each level at a few places in the world, and every sprite sheet blown up.

**Sprite sheets are left alone if they exist**, since they get touched up by
hand. `--sprites` redraws all of them from the code; `--sprites tank jeep`
just those. The tile layers are always redrawn, and so are `text.bin` and
`blips.png`. **`jet.png` has been edited by hand** and differs from the
code: never use `--sprites` without names, or with `jet`. (`tank.png` was too;
its edits are now in the code.)

Every level has the same world layout (border and home base where `fg.py` puts
them), but for the prisons: a level's `cols` in `LEVELS` says where they stand
(multiples of 8), or they are where level 1's are. Level 2's enemies are drawn
as character grids in `boreal_sprites.py`, like `sprites.py`, and use level
1's enemy palette slots (`PAL_JEEP` is `PAL_TANK`, `PAL_TURRET` is
`PAL_BALLOON`, `PAL_WORM` is `PAL_JET`; level 3's `PAL_HOVER` is `PAL_TANK`, `PAL_GUNSHIP` is
`PAL_JET`, and its gunship is modelled like the chopper, with `heli.py`). The enemies of all levels share one
region of XRAM, `ENEMY_IMG_BYTES`, the size of the largest set.

Each layer is painted as one picture and cut into tiles. When it needs more
distinct tiles than its budget (`FAR_TILES`, `MID_TILES`, `FG_TILES` at the
top of `gen_art.py`), the tiles that differ least from another are merged
into it until it fits. The prison door's tiles, as built and blown open,
are kept exact, because the game swaps one set for the other. The budgets
and the sprites together fill XRAM; `src/xram.h` asserts that it all fits.

The far layer's palette entries 8-12 are the aurora (on level 3 the clouds): the
game rotates them through each level's `AURORA_WAVES` (in `pal.py`) so light ripples along the curtains.
Entry 11 of the mid layer is the radio masts' beacon, which blinks.

## Music Generation (`gtools/generate_music.py`)

The remastered tracks in `music/fur_levels/*.fur` and `music/*.vgm` no
longer match `gtools/music_manifest.json`. Running `generate_music.py`
without `--scratch` writes over them, so use it only for new material. The
rest of this section describes how the original tracks were generated.
What the remaster changed is the bass: `25` on Stage 1, `23` on Stage 2.
`Stage3.vgm` and `Stage4.vgm` are as generated, with the commands in the manifest. Stage 4's
style is 15, **railway**: airwolf's chords and hooks over a train's rhythm.

### Patches

Melodic parts use only patches `00`-`7F` of RPTracker's bank (the General
MIDI set), and drums only its custom kit: `FD` bass drum, `FE` snare, `FF`
hat. Crashes, rides and toms are played on the kit. `--patch` refuses
anything else, and every generated song is checked before it is written.

### The generator

The title, stage 1 and stage 1 boss music use style 9, **silvergun**, written for this game in
`gtools/musicgen/silvergun.py`: orchestral-epic instead of RPDemo's
electronic styles, but with a rock kit underneath for drive. That means
brass and string leads playing phrases and 16th-note runs, galloping
string ostinatos, octave-jumping bass, choir pads, timpani, a bass drum and
hi-hat groove, crashes and orchestra hits, chromatic "epic minor" harmony,
and optional 6/8 time. Tempo comes in steps, because a 16th note is a whole
number of 60 Hz ticks: 6 ticks is 150 bpm, 5 is 180.

Four more styles, in `gtools/musicgen/arcade.py`, give you something else
to try with `--style`:

| Style | Sound |
|---|---|
| 10 **fmrock** | Mega Drive FM rock: distorted guitar or synth brass riffs, palm-muted 16th chug, picked bass, rock organ, double-kick runs |
| 11 **eurobeat** | Synth brass hooks, a two-octave 16th broken-chord sequence, octave bass on every 8th, four-on-the-floor kick |
| 12 **chiparcade** | Square leads, a fast one-row-per-note chord arpeggio, bouncing bass, and the pad channel used as an echo of the lead |
| 13 **fusion** | Sax or synth lead, electric piano stabs, slap bass with octave pops and ghost notes, a busy funk kit |

Stage 2 uses eurobeat, stage 3 fusion and the battleship fmrock, stage 4 silvergun with Phrygian chords (`--prog 6,7`) and the wyrm fmrock, stage 5 chiparcade and the crawler eurobeat, stage 6 fusion and the station silvergun, stage 7 eurobeat and the mass driver fmrock, stage 8 trance and the mothership dnb, stage 9 silvergun and GAMMA PRIME fmrock (`Final.vgm`); the stage 2 boss reuses `Boss.vgm`.
`Victory.vgm` (and its `.fur`) comes from RPDemo as it is, and plays once after a boss is destroyed.
`Gameover.vgm` is generated (style 9, `"form": "jingle"` in its mood: one phrase and a cadence home, played once).
All four are in 4/4. On a 6/8 track (the boss), they keep the same eighth-note
pulse, so they play 1.5 times as fast.

The base mix already includes the `--vol -3,3,0,0,0,0,12` balance that
RPDemo's tracks always needed, so `vol` offsets in the manifest start at 0. Track moods
(key, tempo, meter, intensity) are in `gtools/musicgen/tracks.py`.

Every generated track is recorded in `gtools/music_manifest.json`: its
seed, style, per-role volume offsets and patches, mood, and the exact
command. To tweak a track, edit its `vol` or `patch` there (roles in
`lead,arp,bass,pad,kick,snare,hat` order; patches are hex indices into
RPTracker's bank) and rebuild it without re-rolling the composition:

```sh
.venv/bin/python gtools/generate_music.py --track boss --from-manifest --export-vgm
.venv/bin/python gtools/generate_music.py --track all --from-manifest --export-vgm
```

`--vol`/`--patch` on that command line override the recorded values for
one run. A new `--seed` re-rolls the composition. Then rebuild the game.

To change only the chords, pick the two themes' progressions with
`--prog A,B`. `--list-progs` prints the banks, such as the "royal road"
IV-V-iii-vi. The melody, rhythms and instruments of the seed stay the same,
and the choice is recorded in the manifest:

```sh
.venv/bin/python gtools/generate_music.py --list-progs            # every style's banks
.venv/bin/python gtools/generate_music.py --list-progs --style 11 # one style's
.venv/bin/python gtools/generate_music.py --track title --from-manifest --prog 6,0 --export-vgm
```

### Trying out new music

The `.vgm` files in `music/` are what the game plays. The build packs
every track's `music/<Track>.vgm` into the ROM as it is, so nothing else
needs converting. The `.fur` files are only for editing
in Furnace.

Add `--scratch` to try ideas without touching the game's tracks. Takes go
to `music/scratch/` (which is gitignored), are named by track, style and
seed, and are not recorded in the manifest:

```sh
# Each style once at the Stage 1 mood, to hear the differences.
for s in 9 10 11 12 13; do
  .venv/bin/python gtools/generate_music.py --track stage1 --style $s --scratch --export-vgm
done
# Then vary one you like: the same seed with other chords, or another tempo.
.venv/bin/python gtools/generate_music.py --track stage1 --style 11 --seed 42 --prog 2,3 --scratch --export-vgm
.venv/bin/python gtools/generate_music.py --track stage1 --style 11 --seed 42 --bpm 150 --scratch --export-vgm
```

Open a take's `.fur` in Furnace to listen and edit it. To hear it in the
game, either:

- **Keep it:** rerun the take's command without `--scratch`. Every run prints
  its command. That writes `music/Stage1.vgm` and records the take in the
  manifest.
- **Use your Furnace edits:** in Furnace, choose File > Export > VGM and save over
  `music/Stage1.vgm`. The songs this tool writes are already OPL2 only. You can also
  export without the GUI:
  `furnace -subsong 0 -loops 1 -vgmout music/Stage1.vgm music/scratch/<take>.fur`.

Then rebuild. The exported VGM must be plain OPL2 on channels 1-7: the
game's player doesn't understand OPL3, and channels 8-9 are kept for sound
effects.

`--bpm` takes any number, but the speed is a whole number of 60 Hz ticks
per 16th note, so the tempo lands on 900/n: 180, 150, 128.6, 112.5, 100.

See [`gtools/musicgen/README.md`](musicgen/README.md) for more details on
the composer internals and sound effects generator (`gtools/gen_sfx.py`).
