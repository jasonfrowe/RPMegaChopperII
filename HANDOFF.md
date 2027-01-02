# Handoff: 2027-01-01

## State
Everything is on `main`, pushed, and in the web player; no work is under way. `controls`, `level4` and `highscores` are merged, and can go when the user says so.
Four sectors, the tundra, the lakes, the strait and the railway, then round again, harder: the user wants more levels as we go, and no ending. SDK 0.47.
Next, nothing is agreed: see "Still open" under the balance review. A note for MegaGammaForce about its music, from the high scores' work, is in its HANDOFF.md, not committed there.

Controls and load, played and approved by the user: a button each for the cannon and the bombs, both working whichever way the chopper faces; one press
turns it right round; 60 rounds and 8 bombs (`MAX_ROUNDS`, `MAX_BOMBS`), made up on the helipad. Why the load: holding fire while flying low killed everything.
Since then, asked for by the user: on the gamepad X fires and A turns (they were the other way round). On the menus both choose. The keyboard is as it was.

**Level 4, the Railway, played and approved by the user:** an armoured train (`foes4.c`) runs between two tunnels on one track and is the fourth prison, 16 of the 64. A
bomb on the track or the engine stops it for 20 s; then its door can be blown open and the hostages get off there. Its engine runs over hostages on the track and a
landed or very low chopper. Its gun car (110 px across, 80 up) is out for 10 s after a bomb; for the last 3 s it blinks, with a
warning, and can be bombed again (`playtest.py traingun`). Each barracks has a missile site on the roof, manned from the start: it
fires at anything in the air, but not within 48 px. A prison with column 0 in `compound_cols` is on rails: `door_x[]` moves.
Six searchlights stand between the barracks; the one nearest the middle of the screen sweeps. Half a second in the light, above 80 px, and flak walks in on the
chopper; speed or getting low is the way out: nothing harms the lamps, as the user wants. Flying the whole way along the top at full speed without dodging lost 11 of 16; 20 px lower, 0 of 16.
The beam is 14 strips of sprite on plane 1, in place of 14 of the snow's (`spr_beam()`); the engine's wheels turn by swapping two colors.
Art is `rail.py` (moonlit peaks, a viaduct), `rail_sprites.py`, and fills `ENEMY_IMG_BYTES` to the byte; the ground has no tiles left for more props. (The sound effects were packed to fit the jet: `pack()` in gen_sfx.py.) This overlay is the largest, 4.8 KB over the next, so
another level costs little. About 2 KB of RAM are free.
Level 1's jets come too (`jet.h`, code that foes1.c and foes4.c each include), once two prisons are open: sitting at an opened
prison was safe for 30 s, and now lasts 5-7. Its picture takes the place of 20 of this level's hill tiles (`RAILJET_TILES`).
Music: `Stage4.vgm`, style 15 (`railway`), seed 424, the take the user
picked; they found its high notes annoying and the tune flat, so `_Railway` in arcade.py brings the lead down under G5 and moves the pad under it.

With level 4, but for every level, asked for by the user after playing: turned round at speed the chopper slows to the backward limit; four hostages wait outside a
prison and the rest come out only for a landed chopper; passengers take no slot.

**High scores, played by the user on the real machine:** points for enemies cut to a tenth or so, an extra chopper for every 40 hostages home
(`EXTEND_EVERY`) and not for points, and a table of the five best games with initials (`hiscore.c`): points, saved, lost, sectors played. It is in `SAVE:rpmegachopper2.hi`, mark `MC21`,
and starts afresh: old scores were made with other points, and `chopper2.dat` is no longer read. Its code is overlay H, in the place of the level's enemies, and so is what runs once at
the start (`BOOT` in level.h), which freed 2 KB. The user hears MegaGammaForce's music hang for a moment on the real machine when its table comes up, so here `load_tick()` plays on between the
parts of a load, and the file is written only between two tunes. The user hears no slowdown on the real machine; the emulator's files are too fast to show one.

First round (the user tried it on the real machine and likes the new screen and hostages):
- A new status bar and map, framed messages, 14-frame hostages, a new explosion, `playtest.py` repaired.

Second round, from the user's notes after that; in every build they have played on the real machine since, with no complaint:
- The chopper is redrawn from a small 3D model (`heli.py`), slimmer, above all from the front. Its hit box is unchanged. Tracers leave at the angle it tilts.
- Tanks and jeeps have a separate gun sprite with 8 angles. It turns to the launch it has picked, and shots leave from its mouth. The guns replaced
  the barrels in `tank.png` and `jeep.png`; the hulls are as they were.
- More warning on the ground only: tanks and jeeps coming into view hold fire 120 frames (was 60) if the chopper is landed, and it is told 90 frames before.
- In the air they hold 20 frames, as in the original. (A long hold there let the player fly home low without a shot fired: the user's report.) Jeeps now lead their target.
- The bar shows choppers in reserve: 2, 1, 0.
- Hostages duck in under the rotor. START is above QUIT.
- To make room for the guns: big explosions 6 to 4, small ones 8 to 7, snowflakes 24 to 22.
- No dropped frames at 8 MHz; at 4 MHz `soak` drops 19, 31 and 16 (levels 1 to 3) of about 1,440.

Third round, level 3, agreed with the user: played on the real machine; music approved. The gunship was too little of a threat, and comes from lower since (balance review):
- The strait: prison ships in pack ice at dawn, hovercraft, a gunship, thin ice. The rules and numbers are in `docs/ORIGINAL_GAMEPLAY.md`.
- Prisons of 24, 20, 12 and 8, to see how uneven ones go; the railway has them too (24, 16, 8, and the train's 16). The user's decision: breaking ice kills the hostages on it too.
- Each level's enemies are now an overlay. Levels 1 and 2 play as before (checked against the build from before the split).
- `Stage3.vgm`: the same style as Stage 1 and 2, made of their instruments. Two other takes are in `music/scratch/` (seeds 303, 326).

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

The gunship now comes from 60 px up (`GS_AIR_ZONE`), was 88: the user wanted more of a threat, and 60-88 px was out of everything's reach. Holding a height of 68
or 80 px, hovering or crossing: shot down 0 of 24 before, 24 of 24 now, in 4-5 s. Climbing and diving 40 px or so got away every time (measured before this change).

Still open, for the user to decide:
1. **No reason to choose anything.** A prison holds 16 and so does the chopper: four identical trips. Flying alone is about 2.4 minutes of a sector, and the farthest prison is 27
   seconds each way over ground with nothing new. Tried on the strait and the railway: prisons of 8 to 24. Also proposed: a bonus for time or for a full sector.
2. **The lakes may be easier than the tundra**: the cannon and any bomb kill a jeep; a tank needs a bomb from over 60 px. But jeeps come so
   early that a load can't be finished without fighting. Proposal: first jeep at 9 s rather than 7, tougher jeeps or a third one later.

## Adding a level: what it takes
- Art: modules like `strait.py` (three layers) and `strait_sprites.py`, palettes in `pal.py`, an entry in `LEVELS` in `gen_art.py`; the build finds `images/level<N>/`.
- Limits: 214 far, 224 hill and 192 ground tiles; the enemies' pictures in 3,944 bytes (XRAM is full); an overlay of up to 10.3 KB costs nothing.
- Code: `foes<N>.c` with every function in `FOES_DECLARE`, `.ovl<N>` in overlay.ld, a case in `FOES` and `FOES_RETURN` (enemies.c); a `THEME_` and rows in `levels[]`;
  in CMakeLists.txt the source, the music track and `foreach(n 1 2 3 4 H)`; `ENTRIES` in ovlcheck.py.

## Backlog
- There is no `tests/run.py` with checks, as the other games have: only `playtest.py`, to be looked at.
- `campaign` loses a hostage a prison: it lands on them, which is the rule.
