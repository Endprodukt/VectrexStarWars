# Project context for Claude Code

Star Wars (Atari 1983) for Vectrex + UVMC2 (Ultimate Vectrex Multicart 2, RP2350). Not an emulator: the game is the
arcade machine ported to C by hand from `F:\Star Wars New` (Star Wars Enhanced, `src/game`, `src/mbox`, `src/core`),
here as an independent copy in `game/src/sw/`. The Enhanced extensions (enhance.c, dogfight, occlusion,
in-between frames) do NOT belong here (owner's requirement 2026-10-14: independent port).
Language: **English everywhere**: source comments (owner's requirement 2026-10-15; applies to game/, host/,
Makefile, tools/), documentation (docs/, README, CLAUDE.md) and commit messages (owner's requirement 2026-12-06).
Visible texts in the game: English. Changes to the copied game core are marked with "(Vectrex port: ...)".

Read `docs/STATUS.md` first (state, bugs, tasks), then `docs/RESUME.md` (how to continue) and
`docs/DESIGN.md` (architecture, measurements, decisions). Style: `docs/STYLE.md`.

## Rules
- The UVMC2 Starter Kit (`uvmc2-starter-kit/`, not checked in; `git clone --recurse-submodules
  https://github.com/tullulah/uvmc2-starter-kit.git`, pico-sdk 2.2.0 into `third_party/pico-sdk`) is the technical
  reference: `docs/09-source-map.md` there first. No changes to its `sdk/`.
- Game code only in `game/src/`, integer only (no float; soft-float on the UVMC2). The game core (`src/sw/`) stays
  bit-exact to the original: saving, shortening and reordering happen in the renderer (`src/vx/render.c`) via the
  tags of the display list, never in the game. Exception: pure tags (e.g. gas.c, shield as a number) change nothing
  in the game state. The only intended deviation in the game state: `sw_machine.hit_fudge` (hit zone, requirement
  2026-10-15), switchable as option HIT BOX, 0 = arcade machine.
- Beam budget in BUS CYCLES: 30000 per 50 Hz frame. Measured: about 46 cycles per ramp, the length hardly matters;
  a text stroke costs about 80 including its jump. After every change to drawing, `mingw32-make cost` and a run of
  `build/sw_cost.exe` (attract and played script, docs/RESUME.md). `dropped` must stay 0.
- NEVER change the order of the strokes (no sorting, no reversing of paths): everything wobbles on the console then
  (measured 2026-10-14; kit CLAUDE.md, invariant 4). The beam path is part of the geometry.
- RAM: the image lives entirely in SRAM (520 KB). As of 2026-10-14: 500 KB (`arm-none-eabi-size
  build_uvm2/pico/starwars.elf`) - it is FULL. The command list has 12288 commands, the stroke buffer 1024 strokes
  (render.c). New large arrays only with a replacement (PSRAM via the uncached alias, see plat.c).
- Never leave out content to save budget (requirement 2026-10-14): only stars and debris may be dropped.
- Core stack 4 KB: large arrays `static` (`-fstack-usage`, largest frame 384 bytes).
- Edit sources with Edit/Write, not via shell heredoc: backslashes (`\n`) get broken that way (happened several times).
  Write Python helper scripts into the scratchpad and run them with `python -I file`.
- Always run `mingw32-make` with `< /dev/null`; `source tools/env.sh` first.
- Never check in or pass on ROMs (MAME set starwars1 or starwars.zip); a copy for testing is in
  `sdcard/roms/` (gitignored).

## Building
```
source tools/env.sh
cd game
mingw32-make host  < /dev/null   # simulator build/sw_host.exe (SDL2.dll from C:/msys64/mingw64/bin next to it)
mingw32-make cost  < /dev/null   # cost measurement build/sw_cost.exe (the kit's real stroke generator)
mingw32-make uvm2  < /dev/null   # build_uvm2/starwars.um2
mingw32-make wasm  < /dev/null   # browser: build_wasm/ (index.html, starwars.js, .wasm); emsdk in ~/emsdk; serve over HTTP
mingw32-make sd    < /dev/null   # both images to ../sdcard/ (THE one place: roms/, config/, images; copy it whole to the card)
```
Simulator and measurement without a window: environment variables in `game/host/host_sdl.c` (header) and `docs/RESUME.md`.
