# Handoff: 2026-12-31

## State
Controls and load, played and approved by the user: a button each for the cannon and the bombs, both working whichever way the chopper faces; one press
turns it right round; 60 rounds and 8 bombs (`MAX_ROUNDS`, `MAX_BOMBS`), made up on the helipad. Why the load: holding fire while flying low killed everything.

Three sectors, the tundra, the lakes and the strait, then round again, harder: the user wants more levels as we go, and no ending. SDK 0.47.

First round (the user tried it on the real machine and likes the new screen and hostages):
- A new status bar and map, framed messages, 14-frame hostages, a new explosion, `playtest.py` repaired.

Third round, level 3, agreed with the user: played once by them on the real machine; music approved, no verdict yet on the gunship:
- The strait: prison ships in pack ice at dawn, hovercraft, a gunship, thin ice. The rules and numbers are in `docs/ORIGINAL_GAMEPLAY.md`.
- Prisons of 24, 20, 12 and 8, on this level only, to see how it goes. The user's decision: breaking ice kills the hostages on it too.
- Each level's enemies are now an overlay. Levels 1 and 2 play as before (checked against the build from before the split).
- `Stage3.vgm`: the same style as Stage 1 and 2, made of their instruments. Two other takes are in `music/scratch/` (seeds 303, 326).

Second round, from the user's notes after that, **not yet tried on the real machine**:
- The chopper is redrawn from a small 3D model (`heli.py`), slimmer, above all from the front. Its hit box is unchanged. Tracers leave at the angle it tilts.
- Tanks and jeeps have a separate gun sprite with 8 angles. It turns to the launch it has picked, and shots leave from its mouth. The guns replaced
  the barrels in `tank.png` and `jeep.png`; the hulls are as they were.
- More warning on the ground only: tanks and jeeps coming into view hold fire 120 frames (was 60) if the chopper is landed, and it is told 90 frames before.
- In the air they hold 20 frames, as in the original. (A long hold there let the player fly home low without a shot fired: the user's report.) Jeeps now lead their target.
- The bar shows choppers in reserve: 2, 1, 0.
- Hostages duck in under the rotor. START is above QUIT. The high score keeps how many were saved (6 bytes; old 4-byte files still load).
- To make room for the guns: big explosions 6 to 4, small ones 8 to 7, snowflakes 24 to 22.
- No dropped frames at 8 MHz; at 4 MHz `soak` drops 19, 31 and 16 (levels 1 to 3) of about 1,440.

## Balance review
**Decided by the user: landing kills hostages, a crash kills all aboard, a sector may be cleared with nobody saved. They stay.**

Measured over 12 runs a level: open the nearest prison, land beside the door, stay put.

| | Tundra | Lakes |
|---|---|---|
| Shot down, seconds after landing, before | 12.5-19, median 14 | 10.5 |
| Now | 14.5-16.5, median 15 | 11-11.5 |
| Aboard by then, now | 15-16 | 10-11 |

**The intended balance (the user's): fly low and the tanks get you, fly high and the jets do.** `tools/flypast.py` flies past an opened prison's two
tanks, jeeps or hovercraft, flat out, never dodging. Shot down, of 32:

| Height above landed | Tundra | Lakes | Strait |
|---|---|---|---|
| 24 px | 25 | 26 | 17 of 20 |
| 44 px | | | 18 of 20 |
| 64 px | 19 | 23 | 0 |

(Earlier figures here, 8 and 4 of 12, were too low: all the passes shared one stream of random numbers.) The knobs: the hold (`FIRST_SHOT_AIR`),
`TANK_FIRE_CHANCE`, and for hovercraft `GLIDE_LEAD`, `HOVER_REACH`
and `HOVER_ROUND_LIFE`. The user found the first hovercraft too mobile to bomb and reaching too high: slower, settling under a hovering chopper, and a short gun since.

The gunship, 12 runs each: hovering up high, shot down every time, 4 s after getting there; climbing and diving 40 px or so, never; flying on west, once.

Still open, for the user to decide:
1. **No reason to choose anything.** A prison holds 16 and so does the chopper: four identical trips. Flying alone is about 2.4 minutes of a sector, and the farthest prison is 27
   seconds each way over ground with nothing new. Being tried on the strait: prisons of 8 to 24. Also proposed: a bonus for time or for a full sector.
2. **The lakes may be easier than the tundra**: the cannon and any bomb kill a jeep; a tank needs a bomb from over 60 px. But jeeps come so
   early that a load can't be finished without fighting. Proposal: first jeep at 9 s rather than 7, tougher jeeps or a third one later.
3. **Points can be farmed.** Tanks (200) are back in 5 s, jeeps 150, worms 300, and every 20,000 points is a chopper; a perfect sector is 30,800. Proposal: less for each one from the same prison.

## Adding a level: what it takes
- Art: modules like `strait.py` (three layers) and `strait_sprites.py`, palettes in `pal.py`, an entry in `LEVELS` in `gen_art.py`; the build finds `images/level4/`.
- Limits: 214 far, 224 hill and 192 ground tiles; the enemies' pictures in 3,944 bytes (XRAM is full); an overlay of up to 5.9 KB costs nothing.
- Code: `foes4.c` with every function in `FOES_DECLARE`, `.ovl4` in overlay.ld, a case in `FOES` and `FOES_RETURN` (enemies.c); a `THEME_` and rows in `levels[]`;
  in CMakeLists.txt the source, the music track and `foreach(n 1 2 3)`; `ENTRIES` in ovlcheck.py.

## Backlog
- The high score is `chopper2.dat` in the current folder; the other games use `SAVE:`.
- There is no `tests/run.py` with checks, as the other games have: only `playtest.py`, to be looked at.
- `campaign` loses a hostage a prison: it lands on them, which is the rule.
