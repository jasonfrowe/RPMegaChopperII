# RP Mega Chopper II: Picocomputer 6502 (RP6502) helicopter rescue game (llvm-mos, C)

README.md is the manual. `docs/ORIGINAL_GAMEPLAY.md` has the rules: how `../RPMegaChopper` plays, and where this game departs from it on
purpose. HANDOFF.md has the current state, the balance review and the backlog. Sister games: `../MegaGammaForce` (levels, tests),
`../RP6502_Astro_Wing` (text).

## Build / run
- `cmake --preset llvm-mos/Release`, then `cmake --build --preset llvm-mos/Release -j8` → `build/llvm-mos/release/RPMegaChopperII/`
  (`.rp6502`, `.elf`, `.sym`, `rp6502-emu`). llvm-mos is in `~/.rp6502/llvm-mos/bin`. New source files go in `target_sources`.
- **Files straight in `build/llvm-mos/release/` are leftovers of an older SDK**: don't run that ROM.
- On the real machine: `python3 tools/rp6502.py run <rom>` (`-h` for the port). Ask the user first.
- Every push to `main` publishes the web player. Commit and push only when the user says so.
- Hardware and OS docs: https://picocomputer.github.io/ (`vga`, `ria`, `os`, `emu`).

## Test
- `python3 tools/playtest.py NAME [--stage N] [--phi2 4000] [--out DIR]`: `screens`, `flight`, `rescue`, `load`, `ambush`, `gameover`, `soak` take a few
  seconds, `campaign` 20. Run them at the same time. Look at the pictures; `lag_frames` must be 0 at full speed, on every level.
  `ice --stage 3` breaks the ice and meets the gunship; `train --stage 4` stops the train, empties it and is run over by it; `runover --stage 4` leaves hostages on the track and wrecks a missile site; `lights`, `traingun`: its searchlights, its gun.
- `python3 tools/flypast.py` (about 70 s): how often tanks, jeeps and hovercraft shoot down a chopper going by. With 12 passes, a difference of 4 is chance. Run it after touching their fire.
- A script of your own: `{symbol}` is its address; `dump {test_stats} 10` is explained at the top of playtest.py. Hooks: `first_level`,
  `chopper_invulnerable`, `debug_warp_y` then `debug_warp_x`, `debug_kill`, `debug_storm`, `debug_train`.
- **The high scores are `SAVE:rpmegachopper2.hi`**: for the emulator, a `.sav` beside the ROM, which is the user's. Never run the emulator by hand without `--save-file`: `playtest.py`
  uses one of its own. `chopper2.dat` here is the user's old high score: leave it. `scores` is the test for the table.

## Memory
- **XRAM is full** (a few bytes left at most; `xram.h` stops the build). Room was made by keeping the sound effects in RAM, and by the logo and the hostages sharing
  a place: `load_shared()` in main.c fills it for the title or for a game. The font's pages have 8 x 32 bytes spare.
- RAM: each level's enemies are code in an overlay (`foes<N>.c`, `overlay.ld`), loaded by `level_enter()`: all share one place, as large as the largest. The build
  prints what is free (2 KB). Overlay H is the high scores and, marked `BOOT`, what runs once at the start, when it is the one loaded. An overlay may use itself and resident code only, its entry points are `ENTRY`, its variables and bare strings stay resident:
  `foes.h`. `tools/ovlcheck.py` stops the build if one uses another.
- Each level's enemies, tiles, maps and palettes are a bank, `ROM:level<N>.bin`, loaded by `level_enter()`. All levels share the world layout but for where the prisons stand and how many
  each holds (`compound_cols`, `level->hostages`; 64 in all), and `ENEMY_IMG_BYTES`, the size of the largest set of enemies.

## Screen
- Planes: 0 far; 1 hills; 2 ground, sprites and text. Where the status bar is: 0 the bar, 1 the map's box, 2 text and the map's sprites. Messages are on plane 2,
  with their shadow on plane 1; both must end above the hills (`MID_Y`) and the ground (`FG_Y`).
- Text (`hud.c`, `gtools/chop/text.py`): a mode 1 program per scanline, each with its line's palette. Capitals only: glyphs 32-95 are ASCII, 1-31 icons, 96-111 the
  map's skyline. Colors are `C_*` in hud.h. `msg_text()` keeps the panel behind it; `msg_center()` clears the row only outside a panel.
- The status bar is 24 lines, but `CEILING_Y` is 26, set by hand: heights in the rules are tuned to it.
- Game logic doesn't write positions to XRAM: they go out together in the commits, straight after vsync.

## Art and music
- `.venv/bin/python gtools/gen_art.py` (needs `gtools/requirements.txt`) always redraws the tile layers, `text.bin`, `blips.png` and `src/gen/assets.h`, and
  gives the same bytes if nothing changed. Sprite sheets only with `--sprites NAME`.
- **`jet.png` is edited by hand**: never `--sprites` without names, or with `jet`.
- Pictures and physics that must agree: the chopper's tilt (`heli.py`) and `CANNON_*` (player.c); the guns' angles (`guns.py`) and `aim_*`, `*_mouth_*`, `tank_lands` (foes1.c), `mg_mouth_*` (enemies.c); the cracks and the hole
  (`crack_tiles()` in strait.py) and `ICE_*` (foes3.c).
- The build only reads `images/` and `music/*.vgm`. **Never run `generate_music.py` without `--scratch`**: the tracks have been remastered by hand.
- `src/gen/` is generated: never edit it by hand.

## Conventions
- The user's games share their controls: Start pauses, B goes back (in flight it bombs), QUIT is only on the title.
- **Settled: landing on hostages kills them, a crash kills all aboard, and a sector may be cleared with nobody saved.** Don't propose changing these.
- Rules are the user's to decide: propose a change in balance, with numbers, before making it.
- Comments say why, briefly. Keep README.md, `src/help.txt`, `docs/ORIGINAL_GAMEPLAY.md` and HANDOFF.md in step with behavior.
