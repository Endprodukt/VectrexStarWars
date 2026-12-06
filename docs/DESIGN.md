# Star Wars for Vectrex – Architecture and Decisions

## Goal (owner's requirements, 2026-10-14)

- Star Wars (Atari 1983) from the game already translated to C (Star Wars Enhanced) on Vectrex + UVMC2,
  with the UVMC2 Starter Kit. An **independent port**: nothing from the Enhanced extensions.
- **As flicker-free as possible** and smooth. Compromises are allowed as long as they can be toggled in the options
  menu. Whoever wants to can play the arcade version (everything drawn) and accept the flicker.
- Adapt the drawing routines and the large text pages of the attract mode, defuse overloaded frames.
- Controls as in the Enhanced build (yoke passed through exactly, rest position = center), but calibrated
  automatically.
- Calibration mode for picture size, position (different for each console) and position of the displays.
- Savings: shield only as a number, nose and wings (guns) optional, fewer stars.
- Attract (2026-10-14, refined along the way): high score page without everything above "PRINCESS LEIA'S REBEL
  FORCE" and below the table; STAR WARS picture without score and wave at the top; during the crawl, fade out the
  logo earlier and remove the stars behind it.
- Two screen orientations as a setting: VERTICAL (Vectrex stands normally, picture fills the tall screen) and
  HORIZONTAL (picture rotated, Vectrex on its side). Settings in the attract mode with button 1.
- Starter kit updated: fresh clone (kit b89ccd7, SDK 7698696, 2026-10-14) in `uvmc2-starter-kit/`.

## Structure

```
game/src/sw/        the arcade machine in C (copy from F:\Star Wars New\src, state 90b1990)
  core/             memory image sw_machine (RAM, VG-RAM, NOVRAM, Math Box, inputs), symbols, tags
  game/             all routines of the main program (WSINT, WSMAIN, phases, objects, trench, ...)
  mbox/             Math Box programs (generated from SWMP.MAC)
  avg/              only the drawing time of the AVG left (for GAME SPEED = LIKE 6809)
  rom/romset.h      ROM structure (reduced, from 0x6000)
game/src/vx/        the Vectrex part
  main.c            real time -> 246 Hz interrupts of the game; draw once per 50 Hz frame
  render.c          AVG display list -> v_directDraw32; tags, reductions, budget, rotation
  input.c           joystick -> yoke (self-calibrating), buttons -> switches
  menu.c            options menu, calibration picture
  settings.c        config/STARWARS.CFG, config/STARWARS.NV (NOVRAM)
  romload.c         ROMs from roms/starwars1.zip, starwars.zip, starwar1.zip (CRC)
  plat.c            SD, PSRAM, time, HUD lines (UVMC2 only)
game/host/          simulator (SDL), cost measurement (real stroke generator), platform on the PC
```

### Timing

As in the Pi port: the 246.09 Hz interrupt (WSINT) runs in real time (master clock 12.096 MHz, 49152 clocks per
interrupt), the main loop computes with `steady_frames` at the fixed rate of its phase (13 to 20 rounds per
second, the arcade machine's average). Independently of that, the Vectrex draws the display list that is
currently valid 50 times per second (VG-RAM from address 0, like the AVG). So the picture stays steady even when
the game computes more slowly; movements jump at the game's rate as on the arcade machine (in-between frames: open,
see STATUS).

### Renderer

Integer AVG interpreter (positions in 1/256 AVG unit). Every word of the VG-RAM carries a tag
(`core/tags.h`: which routine wrote it). Based on that, `tag_hidden` decides per frame:

| Setting | affects |
|---|---|
| STARS ALL/HALF/QUARTER/OFF | SW_TAG_STAR (key = star number) |
| NOSE AND GUNS ON/GUNS/NOSE/OFF | SW_TAG_PLANE (0 nose, 1-4 guns) |
| SHIELD GAUGE/NUMBER | SW_TAG_SCORE 3 (title and bar); 4 the digit, 5 SHIELDS GONE (tags in gas.c) |
| ATTRACT TEXT FULL/SHORT | high score, banner, instructions page (see below) |
| BUDGET LIMIT | drop tags by rank until the frame fits into the budget |

Clipping to the arcade machine's picture (VGEDG: +-127.5 x -153..+150 AVG units) happens here, the SDK does not
clip. Mapping: `size_x` = half width of the arcade picture, `size_y` = half height, in deflection units
(v_directDraw32), one calibration per orientation (VERTICAL/HORIZONTAL). HORIZONTAL rotates on output
(x, y) -> (y, -x), like the kit's `uvm2_draw_rotate`.

### Budget (measurements 2026-10-14, `host_cost.c`)

- A 50 Hz frame has 30000 bus cycles. Measured with the kit's stroke generator: **about 46 cycles per ramp**
  (sample-and-hold window, not the length: half the picture size saves only 4 %). A stroke with a jump before it is
  two ramps.
- Text: the arcade machine's font is already chained as well as possible in the ROM (glyphs share ends via JMPL);
  a text stroke with its jump costs **about 80 cycles**, so only ~80 characters fit into a 50 Hz frame.
- **Raster font via the shift register (like the BIOS) measured and rejected**: at the arcade machine's font size
  the ramp speed is not enough for more than one character per ramp, every line breaks up into
  7 ramps per letter (high score page 120k instead of 50k cycles).
- **Reordering the glyphs** (Euler paths, extending) measured: no savings.
- The budget limit measures the cost per tag (`vx_list_cycles` before/after) and drops as many tags in the next
  frame as necessary: stars, debris, trench panels, crawl (distant lines first), text lines (older
  first), high score lines (lower first), logo. Never: ships, towers, trench, lasers, shots, crosshair, nose,
  displays, Death Stars. Dropped tags keep their last cost (no oscillation). Budget 27000 at 50 Hz,
  22500 at 60 Hz (rest for Recalibrate, frame, input; not yet measured on the console).
- Result profile BALANCED, played script over 9000 frames: 97 % of frames below 30000 cycles (both
  orientations); ARCADE: attract up to 103k, instructions up to 127k cycles (8 to 17 frames per second, heavy
  flicker).

### Attract shortened (ATTRACT TEXT = SHORT)

- High score page (also after the game, phase 0D/0E, detected by the HISCORE tags): only "PRINCESS LEIA'S REBEL
  FORCE" and the table; messages 0..0x0D (copyright, GAME OVER, coins, credits, PULL TRIGGER) and
  score/wave removed. Title and ten lines are ~540 strokes: places 1-5 and 6-10 alternate every 3 s.
- STAR WARS picture: score and wave removed (all attract phases). As soon as the crawl is up: logo fades out in
  0.8 s, stars removed.
- Instructions (FLIGHT INSTRUCTIONS): only the newest of the five points, without title and without PULL TRIGGER
  TO START (all together ~1550 strokes; two pages of 2-3 points would be 650-740 strokes, twice too many; the
  longest point alone ~360). What was asked for was two pages "or whatever makes sense so it does not flicker"
  (2026-10-14).
- Coins: everything about coins and credits (INSERT COINS, price, credits) is ALWAYS removed, also in profile
  ARCADE; the game always runs as Free Play (requirement 2026-10-14).

### Controls

Analog joystick (`v_setAnalog(1)`, the SDK subtracts the rest position at power-on). In addition, learned and
saved: widest deflection per direction (start 3/4 of the travel), rest position (in attract after 2 s standstill).
Yoke passed through exactly (`sw_machine.yoke_exact`). Buttons 1-4 = left trigger, left thumb, right thumb,
right trigger (all fire). Free Play always (option COIN VALUE = 0 forced every frame).

### Menu

Attract: button 1 opens it (does not start a game there; 2-4 start). At any time: buttons 3+4 for half a second.
Pages OPTIONS (profile, PICTURE), GRAPHICS, CONTROLS, SCREEN (calibration with test picture), GAME (options from the
NOVRAM). Button 1 selects, button 4 back/save. Beam calibration of the console stays with the kit (2+3 at startup).

## Second pass (2026-10-14, after the first test)

Requirements: sound missing; VERTICAL without stretching (height fills, cropped horizontally); nose optional like
the wings; no alternating high score pages, rather remove stars; in the entire attract; the logo only showed "AR"
(the budget had dropped parts); "things are missing"; crawl new and clean.

- Budget now drops only stars and debris (bt_rank). Content always stays; a full page simply gets
  slower.
- Logo: 243 brightness changes per frame (ZZ per vector) cost 14000 cycles and split the chains; with ATTRACT
  SHORT in one brightness (40000 -> 26000 cycles, same strokes).
- Crawl (crawl_draw): own timeline from BN_CNT, eight lines evenly through a perspective window,
  at most a good three visible, size 1/(1+1.5q), faded in at the bottom, out at the top, all lines the same size
  (the longest fills 232/256 of the width). The arcade machine left all eight up at once for 6 s (~700 strokes).
- **Ramps with gaps (v_directGapped) for text measured and rejected**: horizontal/vertical segments combined into
  ramps with gaps: 72k instead of 44k cycles on the high score page; the beam has to traverse the gaps,
  and even a single gap ramp costs ~290 cycles versus ~80 for a normal stroke.
- VERTICAL: see "Full screen" below (fourth pass); flight: phases 1D..3A and DX1..DX3, everything else
  is a page (s_fit, now only relevant for VISIBLE WIDTH).
- Sound: sw/sound (from the Pi port, integer, without 6809), 32 kHz, 6144 board clocks per interrupt; POKEY with
  bit-packed 17-bit counter, remainders instead of 64-bit modulo, silent channels in one step (on the PC: sound
  costs ~260 ms per 180 s of play). Level 3x MAME mix.

## Third pass (2026-10-14, after the second test; 150 MHz is enough)

- **Stroke buffer** (render.c, sb_flush): strokes are collected per frame (SB_MAX 1024, 14 bytes per stroke,
  tag index for the budget), then occluded, combined into runs and ordered greedily: search for the nearest
  start or end over a grid of 2048 units (ring around the pen's cell, one ring of look-ahead).
  Measured with host_cost.c: SW_SORT=1 (greedy, O(n^2)) = SW_SORT=5 (grid); zigzag in bands
  (SW_SORT=4) and cell sorting (SW_SORT=2) brought nothing. Gain: jumps over 24 units cost
  a recentering in the SDK (~211 cycles, PCR 66 -> 22 on the high score page), and runs that
  touch need no jump (chained 175 -> 295). Space: command list 16384 -> 12288.
- **Catwalks** (model TDSWFF: three-sided prism from the wall to the center, PANEL tags 2/3) solid: convex
  hull of the 8 corners, Cyrus-Beck clipping for TRENCH and PANEL strokes; a catwalk occludes only strokes drawn
  later (pnvw: near to far). Cost in the catwalk trench 32.2k -> 30.4k (the occluded parts disappear).
- **Color 0**: the game draws destroyed bunkers and tower tops with VGCOFF (color 0 = black), the
  renderer knew no colors. Now invisible.
- **Death Star explosion**: dcircl/dring call VJBCR2 (28 strokes) up to 63 times per frame; the renderer counts
  the calls in the section beforehand (xp_plan) and lets every n-th through, at most 8. VJBCR2 ends with SCAL
  VGSCAL and CNTR, which is reproduced when dropping.
- Instructions: three pages of two points (up to 630 strokes, 47k cycles): requirement. Crawl window 300 -> 320
  (340 was 4 lines and 42k). Attract: every eighth star. Test points (VJINIT, tag INIT) removed.
- TRENCH DETAIL SIMPLE: on wall panels and turrets, strokes below 2 AVG units removed (trench 29.4k -> 25.1k).
- **Depth through brightness** (request 2026-10-14, "equally bright everywhere"): the renderer knows no distance,
  but it knows the extent of each tag on the screen in the previous frame (bt_ent.ext, from the bounding box of the
  strokes): from 4000 units bright, from 1600 medium (168/256), below that far (112/256) - steps in the ratio 1.5.
  Applies to OBJECT, SHOT, XPLD, PANEL and the approaching Death Star (DSTAR 3). The long trench lines (TRENCH 0-8)
  are split into three pieces, the end closer to the vanishing point (game's picture center, VGOFFY) darker.
  Stars fixed at 160/256. Cost: space 18.0k -> 20.2k, trench 21.6k -> 23.4k (each Z change ~58 cycles,
  the split lines 16 strokes). Output grouped by brightness measured and rejected (trench 24.6k).
- **Sorting rejected** (2026-10-14, after the third test): the greedy order of the runs was "completely wobbly and
  jumbled" on the console. Reason: the SDK recenters the beam after long jumps and carries the rounding debt of
  the ramps along the chain; the beam path is therefore part of the geometry, and an order that changes with
  every small movement draws the same line slightly differently every frame. The kit says so in CLAUDE.md,
  invariant 4 ("stroke reordering ... measured as a shimmer"). The buffer stays (occlusion, cost per tag), the
  order is that of the arcade machine. Lesson: reorder nothing that must be stable from frame to frame; save only
  on what may be left out.
- **Dots and fireballs** (2026-10-14, fourth test): dots (length 0) were sometimes there on the CRT, sometimes
  not: ramp too short. Now strokes of DOT_LEN = 64 units; the dot patterns of the Death Star (DSTAR 3,
  up to 260) only every second one by number (stable, the count per frame is constant). The budget no longer drops
  stars (STAR out of bt_rank): dropping them depending on the frame was the "in and out of existence". Fireballs
  (SHOT, 52 strokes): every second stroke, brightness x 1.5, no depth step. RELEARN STICK as a pass
  with display (input.c relearn_step): range from +-32 grows with the deflections, the center is the position
  on release (waits up to 10 s for it).
- **Initials entry** (2026-10-15, "a flicker fest": 977 strokes, 70k cycles; the phase is ENT/ENT+1,
  0F/10, not 3A - that is the death in the trench): messages and the nine other lines removed (the player's
  line is the white one, s.color == 7), the letter frame enlarged around its center (bounding box of the previous
  frame, bt_ent.px*) by ENTRY_P into the picture center, the letters themselves by ENTRY_G (deltas in the
  ROM routines at depth > 0), the line by ENTRY_ROW, the crosshair with the frame (it selects the
  letters). Result 186 strokes, 14.5k. Test: SW_FORCERAM=3000,0x485C,0x99 (score 99 million).
- **Nose and guns in VERTICAL**: PLANE shrunk around the lower picture center with win_x/size_x (0.65).
- **VERTICAL native** (2026-10-15; previously cropped with a view window, pages fitted, nose/guns shrunk
  separately - "not integrated natively": lasers did not come out of the guns, in the level select the cockpit was
  shrunk twice, crosshair and shots could lie outside): size 16500 x 12375, win_x 0, no
  special handling any more. One mapping for everything; the price is the smaller display (85 % of the
  HORIZONTAL size). hud_y 3500 uses the space above the playfield. cfgver in the settings file, so that
  old files are adjusted.
- **Shield as strokes** (shield_bars in render.c): S.GAS strokes of 700 units, 450 apart, at the top in the
  center at the height of the score display (bounding box of the SCORE tag in the previous frame); title, bar and
  digit of the arcade machine removed, SHIELDS GONE stays.

## Fourth pass (2026-10-15): VERTICAL on the full screen, comments in English

- **Requirement**: "Imagine we were porting the game to the Vectrex in 1983, but have to use the Vectrex
  screen: cut nothing off, fit the individual objects to the screen, the gameplay stays the same, but
  on the whole screen." The 4:3 picture across the width (third pass) used only 12375 of about 20500
  units of height; crosshair and guns looked cut off.
- **Two mappings** (render.c, header, map_pos/map_obj): POSITIONS fill the screen, x to size_x
  (16500), y to size_y (19500, of +-20500 measured in the kit, docs/08/12); SHAPES keep the proportions of the
  arcade machine (y scale 3/4 of the width, ky0). Every object (OBJECT, SHOT, XPLD, SITE, PLANE, DSTAR, COUNT,
  MESS, HISCORE, ALPHABET, BANNER, SCORE) is drawn around its anchor with the shape mapping, only the anchor
  takes the stretched position: objects are undistorted, only distributed differently. Lines across the picture
  (TRENCH, PANEL, STAR, LASER) take the position mapping at every point: the trench gets taller, the catwalks with
  it (they hang on the walls). With size_y = 3/4 size_x (HORIZONTAL) both coincide: the pure
  arcade picture, nothing changes there.
- **Anchor** = center of the tag's bounding box in THIS frame (bt_ent.bx*, in x256/4). That is why the
  stroke buffer maps only in sb_flush (until then the strokes are in arcade coordinates, x256/4, int16);
  previously mapping happened while collecting. Exceptions: PLANE (nose, guns) anchors at the point of the bounding
  box closest to the picture center - the tip, where the laser (a line, position mapping) begins; so
  laser and gun match exactly. The crosshair during initials entry anchors with the letter frame (ALPHABET),
  so that it stays above its letter. The crawl (SPMESS) anchors fixed at the picture center: its
  perspective is set for the 4:3 window; spread over the full height the lines stood too far
  apart (checked 2026-10-15).
- Gameplay: the mapping is a bijection; crosshair and enemies both anchor where they are, so
  the crosshair stays over the target. For large objects (approaching Death Star) a point away from the
  center deviates by (ky - ky0) * distance; nobody aims there.
- Entry transformation and shield strokes now use the bounding box of this frame (no delay any more);
  depth (ext) is computed at the end of the frame from the x256 bounding box with kx/ky0. Dots: detection in x256
  (DOT_LEN/kx), extension after the mapping.
- Cost (host_cost, BALANCED): practically unchanged (space 21.7k, surface 19.8k, trench wave 1 27.5k
  average / 48k max, high scores 43.7k, instructions 22.4k / 54.9k max; 3A-3C are the death in the trench, 36k).
- **Picture size from the console's window** (still on 2026-10-15: on the owner's unit the crosshair left the
  picture at +-16500 x +-19500 - his glass apparently shows less than the one that was measured; on the
  arcade machine the crosshair always stays in the picture, it reaches up to 112 of 127.5 units): size_x/size_y = 0
  means "the kit's window" (uvm2_screen_win_x/y, uvm2_config.h; wizard buttons 2+3, WIN X / WIN Y to the
  edge of the glass; uncalibrated 15500 square) minus 1/32 (render.c vx_pic_size). The kit's ASPECT
  (aspect_q8) is applied in out() to the device x axis (256 = nothing). HORIZONTAL: arcade width on
  the long axis, 4:3, as far as the short one reaches. On the PC: SW_WIN="x,y", otherwise 18000,20500. cfgver 4: old
  files get 0 (auto) for both orientations. Nose and guns on again in BALANCED/SMOOTH (the "out like
  the wings" of 2026-10-14 was a complaint, not a request). As long as the kit is uncalibrated (15500
  square, no CRT format), fixed 14500 x 17500 apply.
- **Game objects to the height** (owner, still on 2026-10-15: "Backtracks screen is vertical, 3:4, you have to
  fit that with the individual objects"): the shape mapping of the 3-D objects (OBJECT, SHOT, XPLD, SITE,
  PLANE, DSTAR 3/4; SB_BIG) is kx * ky/ky0 across and ky in height, so the screen height is decisive; the action
  otherwise took place in a band of 63 % of the height (crosshair range of the arcade machine +-96 of 151.5
  y units). Text, logo, displays, the Death Stars of the selection page stay scaled to the width (one
  line fills it). What reaches beyond the frame (guns in the corners) is clipped by clip_dev in deflection units.
- **NOSE AND GUNS = SIMPLE** (default): VWPLAN (gmath.c) places the canopy and four guns as JSRL to
  VJSTBM/VJSTTL/TR/BL/BR, shifted with the crosshair (+-5.5 or +-4 grid steps); 25 + 4 x 39..44 = 191 strokes,
  11000 cycles. SIMPLE keeps a fixed mask over the stroke index per routine (plane_keep in render.c; the
  right-hand routines are mirrors with the same order): canopy 0-8 and 17-23, upper guns 0, 6, 14-27,
  34-37, lower 0, 5, 17-29, 37-41 = 96 strokes, about 6000 cycles (many jumps). Geometry drawn with
  scratchpad scripts gun.py/gunpic.py from the vector ROM (shots/v3/guns*.png).
- Menu SCREEN cut down to SIZE X/Y, POSITION X/Y, HUD X/Y, DEFAULTS ("far too overloaded, duplicate options").

## Fifth pass (2026-10-15): texts, turrets, instructions, logo and crawl

- Messages in flight, measured with SW_MESSDUMP (texts) and tag dumps per phase: space 4C SHOOT FIREBALLS, 4D
  SHOOT TIE FIGHTERS; trench 4C, 4F USE THE FORCE, 4E AVOID CATWALKS, 0E SHIELD GONE; surface 40 POINTS NEXT
  TOWER, 41 TOWERS, at the end 42 CLEARED ALL LASER TOWERS, 43 50,000 FOR SHOOTING ALL TOWERS. Setting `hints`
  (HINT TEXTS) hides 4C/4D/4E/4F/40/41 (up to 110 strokes per line), the end-of-wave messages stay.
- Turrets (PANEL 4/5, TDSWGA, 16 points, 25 edges, SW_MODELDUMP=12): edges 16-24 are the barrel (16..64
  model units), the body 128..512. A fixed edge index is unreliable (several turrets per tag, bjbclp
  skips edges), hence by screen length: TURRET_MIN 8 units (panels 3). Details appear only up close.
- Instructions, third attempt (two pages of two points, then standing pages 1-3 / 4-5 with 963 strokes and
  22 frames/s: "still flickers"; owner: "scroll like the logo text, fade out at the top"): the same
  crawl as the title text (crawl_setup/crawl_draw, one line list s_cl per phase): title, blank line, the
  five points with blank lines in between, shield number ("6".."9", FLZ+1..FLZ+4, whichever is in the list) in the
  gap of line 3 (line_text); time from PH_TIM (200h downwards, measured 32.4 s per phase, INS_RATE_Q8 4045),
  u = 200h - PH_TIM. 18.5k on average, max 27.6k. The game's lines (FLI..FLZ+4) and PULL TRIGGER are off.
- Logo in the title crawl (owner: "logo and text moving up at the same speed; first faster and then the
  text following behind is not good"): the logo is the first element of the crawl. At the alarm (TSPMAL) it stands
  in the place of a line at LOGO_Q0 57/256 of the window (its center lies, as measured, 46 units below the
  picture center); after that q = LOGO_Q0 + u/win, height crawl_y(q) - crawl_y(LOGO_Q0) relative to its position,
  size crawl_f(q)/crawl_f(LOGO_Q0) around its anchor (sb_map), fade-out from q > 150 like a line, gone from 256. The
  text waits LOGO_LEAD 55/256 of the window (a good second) until its first line comes in at the bottom: with 38
  lead (first attempt) it caught up with the logo immediately (half height 60 units, the perspective compresses
  at the top). From LOGO_FRONT_Q 150 only the front edges (zz 7: 103 of 544 strokes, 5k instead of 25k), otherwise
  the text did not fit next to it (calculation: budget 30k, half line 3.5k). 20-29k while running.
- Page from the list (page_scan): walks the current list from address 0 (JMPL into the buffer, until HALT, JSRL
  not entered) and collects the sections: BANNER/SPMESS = title page, HISCORE (< 3FE) = table, ALPHABET =
  entry, MESS FLI..FLZ+4 = instructions (plus the shield number), MESS SCR..SCZ = scoring. phase_banner/ins/
  entry/hiscore/attract now only query these bits. Not via vgtag[] as a whole: tags behind the end of
  shorter lists remain (ins_scan had overlooked that). In addition, the phase of the list (s_phase) instead of the
  RAM phase: a new list (m->frames) comes from the phase that was valid in the previous frame; now only for s_fit.
  Measured: after pressing start in the crawl, the strokes stayed at 320 instead of 421 (stars, score) for ten
  frames.
- Initials entry, second attempt: ALPHABET and SITE are mapped in sb_map with the fixed anchor (0, ENTRY_CY) and
  the shape mapping (not big), the entry transformation moves this point into the picture center and
  scales by ENTRY_P; the player's line around its center (ENTRY_ROW). The crosshair: its center (bounding box
  of the SITE tag, transformed the same way) is clamped into the frame minus ENTRY_EDGE, the offset applied to the
  stroke. Simulator test: SW_FORCERAM=6500,0x485C,0x99 with the game script, phase 10 from frame 7382; script buffer
  on the PC now 16 KB (the game script has 8000 characters, appended inputs were cut off before).
- TRENCH WIDTH: vx_pic.trench_w (per mille, 0 = 1000), in sb_map x stretched around off_x for the line class
  TRENCH/PANEL; the catwalk hulls follow (they are created after the mapping). Objects in the trench stay.
- BRIGHTNESS: bright_of scales i (0..255) by bright/128; at 96 a normal stroke (lum 80h, i 128) is 96
  and a fireball 1.5x = 144 -> 127: hardly brighter. Default now 72 (normal 72, fireball 2x = 127); cfgver 5
  converts files with 96.
- Hit zone (owner: "a little bigger, but not much"): sw_machine.hit_fudge (0 = arcade machine), added in
  shipview.c to the crosshair radius 10 of the ships and in ground.c to that of the bunkers and towers;
  SW_HIT_FUDGE 6 with HIT BOX = WIDER (GAME, default). Marked "(Vectrex port: plus hit_fudge)"; the only
  change to the game state compared with the arcade machine.
- Crawl: lines over 16 characters split at the space near the middle (crawl_lines, up to 16 half lines),
  window 6.4 half lines (CRAWL_WIN 640): font twice as large with the same strokes (23k on average).
- **Source comments in English** (owner's requirement 2026-10-15), checked by script that only comments
  changed (code without comments hashed, same before/after; exception the five
  files of the layout). Documentation and commit messages are English (owner's requirement 2026-12-06); source
  comments remain English.

## Sixth pass (2026-10-26): user feedback

- **DEPTH SHADING in steps** 0..4 (OFF/LOW/MEDIUM/HIGH/FULL): depth_mix blends each factor of the depth steps
  linearly towards 256 (256 - (256 - f) * depth / 4). Cost same as FULL. cfgver 7: `depth 1` becomes 4.
- **Initials entry, third attempt** (render.c, header of s_entry): ALPHABET positions in sb_map stretched around the
  target center along arcade y by s_entry_ky (ENTRY_KY_V 416, ENTRY_KY_H 352), the glyphs compensated in their
  deltas by 256/ky (sdy * ENTRY_G / ky); the crosshair is moved as a whole with its stretched
  center, not stretched itself. The player's line: number from UPDFLG ((UPDFLG - INITLS) / 3), anchor from the union of its
  three tags (row_anchor). Selected letter (color 7 in ALPHABET) brightness x 2 up to 127. RF1 and HSZ
  are dropped. Table: s_row_slot[] per line (places 0..ENTRY_TOP-1 and the player's, in half
  line spacings), entry_rows_plan in sb_flush measures the spacing of lines 0 and 1 and the common
  x center; each line scaled around its y center and this x center by ENTRY_ROW and placed in its slot in the block
  (spacing x ENTRY_ROW x ENTRY_ROW_GAP/256). The downward shift (s_entry_dy) is out again.
  Coverage checked with fixed positions (entry_steer 0): crosshair over Z or N selects Z or N respectively.
- **INITIALS SIGHT = STEER** (input.c steer_axis): in phases 0F/10 with UPDFLG valid (main.c in_entry)
  the normalized deflection (-1024..1024) above STEER_DEAD 96 becomes a speed (linear 192/1024 plus
  square / 2500, in 1/16), integrated and limited; each entry starts in the center. Only what the game
  reads as the yoke changes; the core stays bit-exact.
- **Addendum (2026-10-26, owner's requirements):** INITIALS SIGHT default back to CENTERS (entry_steer 0,
  cfgver 8). Selected letter: alpha_hl_target, when the ALPHABET tag is opened, searches the display buffer for the
  JSRLs at depth 0 (A..Z, underscore, RUB, END, when a letter is chosen the white copy: 34) and remembers
  the target of the last one; the red copy with the same target among the first 27 is not drawn
  (s_alpha_skip), all non-white strokes in ALPHABET with ENTRY_DIM. SCREEN: BEAM CALIBRATION calls
  vx_beam_wizard (plat.c: uvm2_config_wizard; host: empty), then vx_input_hold; trench_pattern draws five
  open cross sections (walls, floor) around VANISH_Y with the longitudinal lines, x stretched around off_x by
  trench_w.
- BEAM CALIBRATION with reference: menu.c beam_pattern (line at the top, line at the left, four lines of vx_text in
  device units in the upper half, because the wizard's field list is at the bottom); vx_beam_wizard(figure)
  calls uvm2_config_wizard_with(figure). The wizard always draws its own pictures for ZERO and for ASPECT/WIN X/WIN Y,
  the game's figure only for the other fields (or AUTO).

## Browser version (2026-11-05)

- `host/host_wasm.c`: v_directDraw32 -> Module.sw.line (JS), v_WaitRecal -> present + emscripten_sleep (Asyncify;
  main.c keeps its loop, as in the kit's sdk_host.c), v_readButtons/v_readJoystick1Analog -> Module.sw.*,
  sound via sw_host_audio_* (host_plat.c vx_audio_*) into a Float32 ring of the page, Web Audio (32 kHz,
  linear resampling if the context runs at a different rate). vectrexinit sets SW_SD=/sdcard, host_plat.c reads as on
  the PC via stdio (MEMFS). The cost estimate (vx_list_cycles) as in host_sdl.c.
- Page `host/wasm/index.html`: canvas 720x900, view +-18000 x +-22500 like the PC simulator; keys with
  a snapshot per frame (a tap under 20 ms counts once); gamepad standard mapping (A B X Y = 1-4, Start = 3+4,
  triggers = 1/4); localStorage: sw.rom (Base64 of the zip, only in the user's browser), sw.cfg, sw.nv (compared
  and saved every 25 frames, restored to /sdcard/config/ on load).
- Makefile `wasm`: emcc as the emsdk's Python on emcc.py with EM_CONFIG (mingw32-make and Git Bash recipes do not
  agree on a PATH form); -sASYNCIFY, 1 MB stack, 64 MB memory growing, MODULARIZE createStarWars,
  INVOKE_RUN=0 (the page calls callMain once the ROM is in the file system).
