# Status

Status: 2026-10-15 (fourth pass: VERTICAL on the whole screen, code commented in English; 150 MHz
is enough on the hardware).
Architecture and measurements: [DESIGN.md](DESIGN.md), how to continue: [RESUME.md](RESUME.md).

## What works

- The whole game from the C port, Free Play, ROMs from `roms/starwars.zip` by CRC.
- Sound: sound board in C (sound program, four POKEYs, TMS5220) through the audio jack of the UVMC2 (32 kHz).
- Own AVG renderer with a **stroke buffer**: all strokes of a frame are collected, the catwalks of the
  trench hide what lies behind them (SOLID BARRIERS); output happens in the game's order.
  **A sorting of the strokes (greedy in a grid, -15 % cycles on the PC) was "completely wobbly" on the console
  (owner, 2026-10-14) and has been removed again**: the order determines the beam path, and one that changes
  with every movement shifts the lines from frame to frame. The kit warns against it (invariant 4).
- **Frame size from the calibrated window of the console** (2026-10-15): SIZE X/Y are set to 0 = "the window that
  the kit knows for this console" (uvm2.cfg WIN X / WIN Y / ASPECT, wizard with buttons 2+3 at startup;
  as long as the kit is not calibrated (15500 square) a fixed 14500 x 17500), minus a 1/32 margin. This puts the
  whole playfield including the crosshair on the glass
  (on the arcade machine the crosshair never leaves the frame). **So on the hardware, run the kit's wizard once
  and set WIN X / WIN Y to the edge of the glass**; after that every game fits. SIZE X/Y in the SCREEN menu
  override this if needed; DEFAULTS resets to the window.
- Nose and guns are on in all profiles: "nose cut off just like the wings" was a complaint about
  the cut-off picture, not an instruction (misunderstanding 2026-10-14, cleaned up 2026-10-15). The full
  ROM routines cost 191 strokes (11000 cycles, a third of the frame); BALANCED/SMOOTH use **NOSE AND GUNS =
  SIMPLE** (outer contour, barrel, two wing edges: 96 strokes, about 6000 cycles). Space is then 28k, trench 34k
  on average (without guns 22k / 27k); ON is selectable.
- **Game objects scaled to the height** (2026-10-15, "adapt to the 3:4 screen with the individual objects"):
  ships, shots, crosshair, nose/guns, Death Star on approach and explosion, debris are larger around their anchor
  by ky/ky0 than on a 4:3 frame of the same width (at 14500 x 17500: 1.6x); text, logo and
  displays stay scaled to the width. Whatever reaches beyond the frame is clipped there (clip_dev).
- SCREEN menu decluttered: only SIZE X/Y, POSITION X/Y, HUD X/Y, DEFAULTS (VISIBLE WIDTH and the HUD scale
  stay in the file, without a line).
- **Fifth pass (2026-10-15, after the test with the correct file):**
  - HINT TEXTS (GRAPHICS, off in BALANCED/SMOOTH): SHOOT FIREBALLS, SHOOT TIE FIGHTERS, AVOID CATWALKS, USE THE
    FORCE and the tower counter over the surface (POINTS NEXT TOWER / TOWERS) are dropped; CLEARED ALL LASER
    TOWERS, the bonus and everything shown once at the end of a wave stay.
  - Guns in the trench (PANEL 4/5) simpler: strokes under 8 units dropped (the 9 detail edges of the model),
    until the gun is close. Trench wave 1 is thus 30k on average (was 34k).
  - Instructions as SCROLL TEXT like the title text (static pages with three items flickered at 22 frames/s):
    title, five items with a blank line, shield count in line 3, as half lines through the same perspective
    window, timing from PH_TIM of the phase (32 s). 18.5k on average, max 27.6k, never over the budget.
  - Title text in half lines (split at the space near the middle), font twice as large (23k on
    average). The logo is the first element of the scroll text: at the start it sits a bit ahead of the first line
    and from then on moves exactly like a line at that position (same speed, smaller in perspective,
    faded out at the top, then gone); from a quarter of the window on only its front edges (103 instead of 544
    strokes), so that the text next to it fits into the budget (peak 36k for a few frames).
  - Enemy hit zone somewhat larger (GAME, HIT BOX = WIDER, default): in the game core (shipview.c, ground.c)
    the crosshair radius 10 plus 6 units for ships, bunkers and towers; ARCADE selectable. This is the
    only deviation from the bit-exact core (owner's requirement 2026-10-15).
  - On the surface "50,000 FOR SHOOTING ALL TOWERS" is gone too (HINT TEXTS off); CLEARED ALL LASER TOWERS
    stays.
  - Page detection from the list (page_scan): the attract rules (stars, points, copyright, instructions, entry)
    depend on the tags of the displayed list, no longer on the RAM phase. Before, after pressing start and
    when leaving the initials entry, the old page flashed up once unshortened (the phases SG1/SDS draw it once
    more, under the new phase).
  - Initials entry: frame and crosshair with ONE fixed anchor (frame center of the arcade machine, -66 units)
    and the same scale; otherwise the crosshair sat far below its letter (own anchor, large
    scale), and the frame jumped when the selected letter was drawn larger ("jump at the O").
    The crosshair is held at the screen edge (it reaches 1.4 times as far as the frame).
  - TRENCH WIDTH (SCREEN, per screen orientation; HORIZONTAL 1150, VERTICAL 1000): only trench lines, panels,
    catwalks and guns stretched crosswise around the frame center, nothing else.
  - BRIGHTNESS default 72 instead of 96 (old files with 96 are converted, cfgver 5): with 96 a normal
    stroke was already almost at the maximum of 127, the fireballs could not be brighter ("the shot does not look
    any brighter"). Fireballs are now twice as bright as the rest (up to 127).
- Screen orientation **VERTICAL on the whole screen** (2026-10-15, "as if we had ported it to the Vectrex in 1983"):
  the positions fill the tall CRT (the console's window), every object (ship, crosshair, shot, text line,
  logo) keeps the arcade machine's proportions around its anchor; lines across the frame (trench, stars, lasers,
  panels) go with the positions. Nothing is cut off, the crosshair over an enemy stays
  over it, the lasers start at the gun tips. For this the stroke buffer maps only at the end of the frame
  (render.c, header). HORIZONTAL: the pure 4:3 frame, rotated, along the long axis of the window. Old
  settings files (cfgver < 4) are set to the new values when loaded.
- **Browser version (WebAssembly, 2026-11-05)**: the same sources with `host/host_wasm.c` (the kit's contract with
  Emscripten, Asyncify in v_WaitRecal) and `host/host_plat.c`; the page `host/wasm/index.html` is the CRT (canvas
  with phosphor), joystick (keyboard like the PC simulator, gamepad), sound (32 kHz via Web Audio, starting only after
  a click or key, as browsers require) and SD card (ROM zip and config/ in localStorage, chosen once).
  Tested in the built-in browser: 50.0 frames/s, menu, game start, saving and restoring the
  settings. 404 KB .wasm. Key presses shorter than a frame are held (snapshot per frame).
- Source comments are English (requirement 2026-10-15); documentation and commit messages are English too (requirement 2026-12-06).
- Shield as **bars** (SHIELD = BARS, default): one vertical stroke per shield at the top center.
- Profiles ARCADE / BALANCED (default) / SMOOTH / CUSTOM; individually: stars, nose+guns, shield as a number,
  attract short, simple trench (inner details of distant panels dropped), solid catwalks, budget, brightness, Hz, speed.
- Attract short: high scores title + table, banner without displays, logo in one brightness, new scroll text (a good
  three lines, perspective, fades), instructions on three pages of two items each, every eighth star; no coins,
  no test points in the corners.
- Death Star explosion limited to at most 8 circles per frame (instead of up to 63).
- **Depth through brightness** (DEPTH SHADING): objects in three levels by their size on the screen in the
  previous frame (near = bright), the long trench lines in three pieces darker toward the vanishing point, stars
  dimmed; the catwalks are graded by the game itself. Costs about 10 % (Z changes, split lines).
  Strength in five levels OFF/LOW/MEDIUM/HIGH/FULL (user request 2026-10-26: on dark CRTs the
  towers in wave 2 were hard to see); the intermediate levels blend the darkening linearly toward full brightness, FULL
  is the old ON (cfgver 7 migrates `depth 1` to 4).
- Color 0 (black on the arcade machine) is invisible: destroyed bunkers and tower tops disappear.
- Enemy fireballs: every second stroke, one and a half times as bright, never dimmed. Points (stars, pattern on
  the Death Star) as strokes of 64 units, so that they reliably light up on the CRT; on the Death Star
  only every second one. The budget no longer drops stars (they blinked otherwise), only debris;
  BALANCED has a quarter of the stars.
- Initials entry re-laid out (ATTRACT SHORT): the letter frame (1.4x, letters 1.9x), inside it
  the first three places and the player's line as a block (1.5x) and the crosshair; all messages and
  the remaining lines are dropped. **Third attempt (2026-10-26, user feedback: "cluttered and hard to select the
  letters", "some text fades in and out")**:
  - Frame stretched along the short side (A-I, V-Z) (VERTICAL 1.63, HORIZONTAL 1.38), the letters themselves
    not; before, they touched each other. Frame, line and crosshair moved a bit away from the heading.
  - All letters dimmed (ENTRY_DIM 150/256), the selected one (white instead of red on the arcade machine) at normal
    brightness and drawn only ONCE: the red copy below it is dropped, drawn twice it looked doubled
    (owner's requirement 2026-10-26, replaces "twice as bright" from the same day).
  - Places 1-3 and the player's own line (owner's requirement: "at least 3 high scores and our entry"):
    as a block centered in the frame, the own line from place 5 on with one and a half times the spacing below. For
    this SHOOT YOUR INITIALS is dropped too (with the heading up to 35k in HORIZONTAL); frame centered again.
  - Player's line enlarged around its common center (number, initials, score ran into each other)
    and recognized by number instead of color: the current initial no longer blinks fully on and off.
  - INITIALS SIGHT (CONTROLS): default CENTERS as on the arcade machine (the joystick positions the crosshair, released
    it centers itself; owner's requirement 2026-10-26); STAYS: the deflection is a speed, released it
    stays in place. cfgver 8 sets old files to CENTERS.
  - PRINCESS LEIA'S REBEL FORCE is dropped (HORIZONTAL was just over 30k with the wider frame).
  - Cost with four lines: 23.8-26.7k (VERTICAL), 26.0-29.3k (HORIZONTAL) on average; only the three
    transition frames above that. Before (own line only, two headings) 26.5k / 29.9k. Trench: strokes under 3 units on panels dropped (was 2).
- SCREEN: **BEAM CALIBRATION** opens the kit's calibration wizard (uvm2_config_wizard; ZERO straightens
  slanted text, TAIL closes shapes, SCALE size; saves config/uvm2.cfg for all games, button 4
  back). Before, only reachable with 2+3 at startup (user feedback 2026-10-26). The line shows a
  reference (owner's requirement): long straight line at the top and left, below it four lines in the game font,
  as the game draws them; hint "ROWS PARALLEL TO THE TOP LINE / IF NOT: BUTTON 1, ADJUST ZERO". The wizard gets
  the same picture as the game's figure (uvm2_config_wizard_with) for TAIL/SCALE/BRIGHT; for ZERO it shows
  its own text sample with reference lines in the SDK font. **TRENCH WIDTH** shows instead
  of the circle a trench (cross sections toward the vanishing point), stretched as in the game.
- RELEARN STICK is a 3 s pass with a display (joystick in all directions, then release), the
  CONTROLS page shows center and range.
- Joystick self-calibrating, INVERT Y under CONTROLS; menu with button 1 in attract / buttons 3+4.
- SD card = folder `sdcard/` (the one place): `Star Wars.um2` (150 MHz) and `Star Wars 300.um2`, roms/, config/.
  Image 502 KB of 520 (2026-10-26); command list 12288.

## Measurements (host_cost.c, BALANCED, VERTICAL; 30000 cycles = 50 Hz)

| Page / phase | Average | Max | over 50 Hz |
|---|---|---|---|
| Logo (06) | 20k | 26k | 0 |
| Scroll text (06) | 13-30k | 33k | 5 % |
| Instructions (08, as scroll text) | 18.5k | 28k | 0 |
| High scores (0C), selection (0E) | 39-42k | 44k | always (~36 frames/s) |
| Space (20) | 27k (22k without guns) | 42k | 40 % |
| Surface (26) | 27k (21k) | 42k | 14 % |
| Trench wave 1 (30) | 30k (27k) | 44k | 49 % |
| Initials (0F/10), 3 or 4 lines | 23.8-26.7k (HORIZONTAL up to 29.3k) | 34k (transition only) | 3 frames |

## Known limitations and open questions

- Still open on the hardware: the sound at the jack, whether
  the catwalk occlusion and the three brightness levels look on the CRT as they do in the simulator
  (ratio 1.5: 256/168/112; the far level at BRIGHTNESS 96 is 42).
- 300 MHz: in the kit "tested on one console, optional"; the core then runs at 1.30 V, outside the
  specification of the RP2350 (150 MHz), more heat and current from the cartridge slot. Only use it if 150 is not
  enough.
- Sound only through the jack, not through the Vectrex speaker.
- Full text pages (high scores, Death Star selection) run at ~36 instead of 50 frames/s.
- Trench with catwalks (from wave 4) is at the budget on average; possible: simplify the catwalks themselves,
  draw panels only when close.
- Destruction of the bunkers (color 0) only checked in the code, not played.
- Whether the points (64 units) now hold steady on the CRT has to be checked on the hardware; if not, increase DOT_LEN
  in render.c.
- No intermediate frames.
- Browser: sound via ScriptProcessorNode (deprecated, works everywhere; AudioWorklet would be the replacement), 80 ms lead;
  whether the sound crackles in the browser has not been heard (no speaker in the test). Asyncify costs computing time, on the PC
  still 50 frames/s. Only over HTTP (file:// does not load .wasm). Screen orientation HORIZONTAL rotates in portrait as on the PC.
- Unresolved: the owner's message "84".
- User feedback 2026-10-26, still open: sound "at times scratchy" (not reproduced; check the sound board's clock
  under load, sound_wait/audio buffer in main.c). Straightening text: SCREEN, BEAM CALIBRATION, there
  ZERO (kit docs/12); whether that is enough on the user's drifting consoles is open (neg_rate_x/y exists
  only in the file).
- Initials entry (table, dimming, CENTERS/STAYS), trench preview and the wizard from the menu not yet played
  on the hardware; the wizard does not run in the simulator (stub).

## Tasks

1. On the hardware: frame rate (HUD F), catwalks, bunkers, explosion, sound, initials entry (STEER), DEPTH levels.
1a. Reproduce the scratchy sound (user feedback 2026-10-26).
2. Trench further: simpler catwalk model, panels by distance.
3. Sound through the Vectrex speaker (uvm2_smp) as a setting.
4. Intermediate frames (optional).
