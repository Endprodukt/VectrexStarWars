# Weitermachen

## Einrichten (einmal)

```
git clone --recurse-submodules https://github.com/tullulah/uvmc2-starter-kit.git uvmc2-starter-kit
cp -r F:/VectrexDeepSeaHorror/uvmc2-starter-kit/third_party/pico-sdk uvmc2-starter-kit/third_party/   # pico-sdk 2.2.0
mkdir -p sdcard/roms sdcard/config && cp D:/Mame/roms/starwars.zip sdcard/roms/                      # ROMs fuer den PC
cp C:/msys64/mingw64/bin/SDL2.dll game/build/                                                       # nach dem ersten Bau
```

## Bauen und messen (Git Bash)

```
source tools/env.sh && cd game
mingw32-make host cost uvm2 < /dev/null
```

Simulator: `build/sw_host.exe` (Tasten: Pfeile, Y/Z/Leer = Knopf 1, X, C, V = 2-4, M = 3+4; F2 Foto).

Browser (WebAssembly, `mingw32-make wasm`, emsdk unter `C:/Users/ocare/emsdk`, emcc 6.0.13): `build_wasm/` per HTTP
ausliefern (`python -m http.server 8765 --directory game/build_wasm`), die Seite fragt einmal nach starwars.zip und
behaelt ROM und config/ im localStorage des Browsers. ROM NIE nach build_wasm/ kopieren und ausliefern (zum Testen im
eingebauten Browser lag es kurz dort; `.claude/launch.json` startet den Server). Weitergabe: `game/starwars_wasm.zip`
(index.html, starwars.js, starwars.wasm; gitignored, neu packen).

Ohne Fenster (Fotos nach `../shots/`, gitignored):
```
SW_HEADLESS=1 SW_NOSAVE=1 SW_LAST=2500 SW_FRAMES=300,1100 SW_OUT=../shots/a ./build/sw_host.exe
```

Kosten (Buszyklen je Bild, je Phase, mit dem echten Strichgenerator):
```
SW_NOSAVE=1 SW_LAST=2500 ./build/sw_cost.exe                       # Attract
SW_IN="$(cat ../shots/play.txt)" SW_NOSAVE=1 SW_LAST=9000 ./build/sw_cost.exe   # gespielt
```
Ein Spielskript erzeugen (Knopf 4 startet, Knopf 1 oeffnet im Attract das Menue!):
```
python -I -c "import random;random.seed(3);p=['300-305:b=8','400-405:b=8','450-455:b=8'];f=500
while f<9000:
  n=random.randint(20,60);p.append('%d-%d:jx=%d,jy=%d,b=%d'%(f,f+n-1,random.choice([-100,-60,0,60,100]),random.choice([-90,-40,0,40,90]),8 if random.random()<0.6 else 0));f+=n
open('../shots/play.txt','w').write(';'.join(p))"
```

Weitere Schalter: `SW_WIN=15500,15500` (Fenster der Konsole wie unkalibriert; Standard 18000,20500),
`SW_SET="profile 0,orient 1"` (Einstellungen wie in der Datei; ein Profil ueberschreibt
seine Stufen, also `profile 3,...` fuer Einzelwerte), `SW_TAGDUMP=bild,...` (Striche je Tag), `SW_REGDUMP=bild`
(Zyklen je VIA-Register, nur sw_cost), `SW_CSV=1` (eine Zeile je Bild), `SW_RCDUMP=runde` (Routinen-Cache der
Schrift), `SW_MODELDUMP=id,...` (Objektmodelle), `SW_FORCEPHASE=bild,phase` (z. B. `2700,0x11`: Explosion des
Todessterns im Flug), `SW_FORCERAM=bild,adresse,wert` (z. B. `2560,0x4B15,4`: Welle 4 vor dem Graben, dann
kommen Catwalks), `SW_SORT=0..5` (nur sw_cost: Sortier-Experimente; der Renderer sortiert selbst),
`SW_WAV=datei` (Ton mitschreiben), `SW_MESSDUMP=1` (alle Meldungstexte mit Nummer). Initialeneingabe im
Simulator: `SW_FORCERAM=6500,0x485C,0x99` mit dem Spielskript, Phase 10 ab Bild ~9300 (Stand 2026-10-26); eigene
Eingaben hinten anhaengen (`;9300-9330:jy=-100;9350-9352:b=1`), der letzte passende Eintrag gilt. Standard
INITIALS SIGHT = CENTERS (Stellung = Ort); mit `SW_SET="entry_steer 1"` ist der Ausschlag ein Tempo.
Eigene Zeile weiter unten in der Tabelle: `SW_FORCERAM=6500,0x485D,0x60` (Platz 7).

## Auf die Karte

`mingw32-make sd < /dev/null` -> `sdcard/Star Wars.um2` und `sdcard/Star Wars 300.um2`. Der Ordner `sdcard/` IST die
Karte (roms/, config/, Images): ganz kopieren. Nur dieser eine Ort (Vorgabe 2026-10-15). `config/STARWARS.CFG` und `config/STARWARS.NV` schreibt das Spiel selbst.

## Naechste Schritte

Siehe `docs/STATUS.md`, "Aufgaben". Am Geraet zuerst den Wizard des Kits (Knoepfe 2+3 beim Start): WIN X / WIN Y
auf den Rand des Glases, davon nimmt das Spiel seine Bildgroesse (SIZE X/Y = 0 im Menue SCREEN). Dann das HUD
(Knoepfe 1+4 zwei Sekunden halten): F = Bildrate, C = Buszyklen je Bild, D = verworfene Befehle (muss 0 sein),
dazu S/B/L/P dieses Spiels.
