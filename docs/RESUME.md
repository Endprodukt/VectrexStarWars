# Resume

## Setup (once)

```
git clone --recurse-submodules https://github.com/tullulah/uvmc2-starter-kit.git uvmc2-starter-kit
cp -r F:/VectrexDeepSeaHorror/uvmc2-starter-kit/third_party/pico-sdk uvmc2-starter-kit/third_party/   # pico-sdk 2.2.0
mkdir -p sdcard/roms sdcard/config && cp D:/Mame/roms/starwars.zip sdcard/roms/                      # ROMs for the PC
cp C:/msys64/mingw64/bin/SDL2.dll game/build/                                                       # after the first build
```

## Building and measuring (Git Bash)

```
source tools/env.sh && cd game
mingw32-make host cost uvm2 < /dev/null
```

Simulator: `build/sw_host.exe` (keys: arrows, Y/Z/space = button 1, X, C, V = 2-4, M = 3+4; F2 screenshot).

Browser (WebAssembly, `mingw32-make wasm`, emsdk in `C:/Users/ocare/emsdk`, emcc 6.0.13): serve `build_wasm/` over
HTTP (`python -m http.server 8765 --directory game/build_wasm`); the page asks once for starwars.zip and keeps the ROM
and config/ in the browser's localStorage. NEVER copy the ROM into build_wasm/ and serve it (it was there briefly for
testing in the built-in browser; `.claude/launch.json` starts the server). Distribution: `game/starwars_wasm.zip`
(index.html, starwars.js, starwars.wasm; gitignored, repack it).

Without a window (screenshots to `../shots/`, gitignored):
```
SW_HEADLESS=1 SW_NOSAVE=1 SW_LAST=2500 SW_FRAMES=300,1100 SW_OUT=../shots/a ./build/sw_host.exe
```

Cost (bus cycles per frame, per phase, with the real stroke generator):
```
SW_NOSAVE=1 SW_LAST=2500 ./build/sw_cost.exe                       # attract
SW_IN="$(cat ../shots/play.txt)" SW_NOSAVE=1 SW_LAST=9000 ./build/sw_cost.exe   # played
```
Generate a play script (button 4 starts; button 1 opens the menu in attract mode!):
```
python -I -c "import random;random.seed(3);p=['300-305:b=8','400-405:b=8','450-455:b=8'];f=500
while f<9000:
  n=random.randint(20,60);p.append('%d-%d:jx=%d,jy=%d,b=%d'%(f,f+n-1,random.choice([-100,-60,0,60,100]),random.choice([-90,-40,0,40,90]),8 if random.random()<0.6 else 0));f+=n
open('../shots/play.txt','w').write(';'.join(p))"
```

More switches: `SW_WIN=15500,15500` (console window as if uncalibrated; default 18000,20500),
`SW_SET="profile 0,orient 1"` (settings as in the file; a profile overrides
its levels, so `profile 3,...` for individual values), `SW_TAGDUMP=frame,...` (strokes per tag), `SW_REGDUMP=frame`
(cycles per VIA register, sw_cost only), `SW_CSV=1` (one line per frame), `SW_RCDUMP=round` (routine cache of the
font), `SW_MODELDUMP=id,...` (object models), `SW_FORCEPHASE=frame,phase` (e.g. `2700,0x11`: explosion of the
Death Star in flight), `SW_FORCERAM=frame,address,value` (e.g. `2560,0x4B15,4`: wave 4 before the trench, then
catwalks appear), `SW_SORT=0..5` (sw_cost only: sorting experiments; the renderer sorts by itself),
`SW_WAV=file` (record the sound), `SW_MESSDUMP=1` (all message texts with their number). Initials entry in the
simulator: `SW_FORCERAM=6500,0x485C,0x99` with the play script, phase 10 from frame ~9300 (as of 2026-10-26); append
your own inputs at the end (`;9300-9330:jy=-100;9350-9352:b=1`), the last matching entry wins. Default
INITIALS SIGHT = CENTERS (position = location); with `SW_SET="entry_steer 1"` the deflection is a speed.
Own row further down in the table: `SW_FORCERAM=6500,0x485D,0x60` (place 7).

## On the card

`mingw32-make sd < /dev/null` -> `sdcard/Star Wars.um2` and `sdcard/Star Wars 300.um2`. The folder `sdcard/` IS the
card (roms/, config/, images): copy it whole. Only this one place (requirement 2026-10-15). The game writes
`config/STARWARS.CFG` and `config/STARWARS.NV` itself.

## Next steps

See `docs/STATUS.md`, "Tasks". On the hardware, first the kit's wizard (buttons 2+3 at start): WIN X / WIN Y
to the edge of the glass; the game takes its picture size from that (SIZE X/Y = 0 in the SCREEN menu). Then the HUD
(hold buttons 1+4 for two seconds): F = frame rate, C = bus cycles per frame, D = dropped commands (must be 0),
plus S/B/L/P of this game.
