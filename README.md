# Star Wars for Vectrex (UVMC2)

Star Wars (Atari 1983) on the Vectrex with the Ultimate Vectrex Multicart 2. The game is the arcade machine ported
to C by hand (from Star Wars Enhanced), not an emulator; drawing is done with the UVMC2 Starter Kit, as flicker-free
as possible.

## On the card

```
Star Wars.um2          from sdcard/ (mingw32-make sd puts both images there; the folder is the card)
Star Wars 300.um2      the same with a 300 MHz core clock (in case the 150 MHz version stutters)
roms/starwars.zip      your own MAME set (starwars1; also starwars1.zip + starwars.zip or starwar1.zip)
```

## Controls

| | |
|---|---|
| Joystick | Crosshair (up = up; to invert: CONTROLS, INVERT Y). The game learns center and range by itself |
| Buttons 1-4 | Fire (on the arcade machine: left trigger, left thumb, right thumb, right trigger) |
| Attract: button 2, 3 or 4 | Start game (free play) |
| Attract: button 1 | Options menu |
| Hold buttons 3+4 | Options menu, at any time (the game pauses) |
| Menu | Joystick up/down to select, left/right to change, button 1 to open, button 4 back / save |
| Buttons 2+3 at start | Beam calibration of the console (kit) |
| Buttons 1+4 for two seconds | Diagnostic display of the kit |

Sound: through the audio jack of the UVMC2 (headphones or amplifier); in the menu under GAME OPTIONS, SOUND and VOLUME.

Profiles: **ARCADE** (everything as on the arcade machine, flickers), **BALANCED** (default: half the stars, nose and
guns off, shield as bars, shortened attract mode, simpler trench, solid catwalks, depth through brightness, budget
limit), **SMOOTH** (even less). Every step can be set individually under GRAPHICS. Screen orientation **VERTICAL**
(Vectrex upright, the whole playfield scaled down undistorted to the width, displays above it) or
**HORIZONTAL** (rotated, Vectrex on its side), each with its own calibration under SCREEN CALIBRATION.

Building, measuring, status: [CLAUDE.md](CLAUDE.md), [docs/RESUME.md](docs/RESUME.md), [docs/STATUS.md](docs/STATUS.md).
