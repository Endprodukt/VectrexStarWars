# Projektkontext fuer Claude Code

Star Wars (Atari 1983) fuer Vectrex + UVMC2 (Ultimate Vectrex Multicart 2, RP2350). Kein Emulator: das Spiel ist der
von Hand nach C portierte Automat aus `F:\Star Wars New` (Star Wars Enhanced, `src/game`, `src/mbox`, `src/core`),
hier als eigenstaendige Kopie in `game/src/sw/`. Die Enhanced-Erweiterungen (enhance.c, Dogfight, Verdeckung,
Zwischenbilder) gehoeren NICHT hierher (Vorgabe des Besitzers 2026-10-14: unabhaengiger Port).
Sprache: **Kommentare im Quelltext IMMER Englisch** (Vorgabe des Besitzers 2026-10-15; gilt fuer game/, host/,
Makefile, tools/). Doku (docs/, README, CLAUDE.md) und Commits: Deutsch. Sichtbare Texte im Spiel: Englisch.
Aenderungen am kopierten Spielkern sind mit "(Vectrex port: ...)" markiert.

Lies zuerst `docs/STATUS.md` (Stand, Fehler, Aufgaben), dann `docs/RESUME.md` (so geht es weiter) und
`docs/DESIGN.md` (Architektur, Messwerte, Entscheidungen). Stil: `docs/STYLE.md`.

## Regeln
- Das UVMC2 Starter Kit (`uvmc2-starter-kit/`, nicht eingecheckt; `git clone --recurse-submodules
  https://github.com/tullulah/uvmc2-starter-kit.git`, pico-sdk 2.2.0 nach `third_party/pico-sdk`) ist die technische
  Referenz: `docs/09-source-map.md` dort zuerst. Kein Eingriff in dessen `sdk/`.
- Spielcode nur in `game/src/`, ganzzahlig (kein float; soft-float auf der UVMC2). Der Spielkern (`src/sw/`) bleibt
  bit-genau das Original: Sparen, Kuerzen, Umsortieren passiert im Renderer (`src/vx/render.c`) ueber die Tags der
  Displayliste, nie im Spiel. Ausnahme: reine Tags (z. B. gas.c, Schild als Zahl) aendern nichts am Spielzustand.
  Einzige gewollte Abweichung im Spielzustand: `sw_machine.hit_fudge` (Trefferzone, Vorgabe 2026-10-15), als
  Option HIT BOX schaltbar, 0 = Automat.
- Strahlbudget in BUSZYKLEN: 30000 je 50-Hz-Bild. Gemessen: rund 46 Zyklen je Rampe, die Laenge zaehlt kaum; ein
  Textstrich kostet mit seinem Sprung rund 80. Nach jeder Aenderung am Zeichnen `mingw32-make cost` und ein Lauf von
  `build/sw_cost.exe` (Attract und gespieltes Skript, docs/RESUME.md). `dropped` muss 0 bleiben.
- NIE die Reihenfolge der Striche aendern (keine Sortierung, kein Umdrehen von Zuegen): auf der Konsole wackelt dann
  alles (gemessen 2026-10-14; Kit CLAUDE.md, Invariante 4). Der Strahlweg ist Teil der Geometrie.
- RAM: das Image liegt ganz im SRAM (520 KB). Stand 2026-10-14: 500 KB (`arm-none-eabi-size
  build_uvm2/pico/starwars.elf`) - es ist VOLL. Die Kommandoliste hat 12288 Befehle, der Strichpuffer 1024 Striche
  (render.c). Neue grosse Felder nur mit Ersatz (PSRAM ueber den ungecachten Alias, siehe plat.c).
- Nie Inhalt weglassen, um Budget zu sparen (Vorgabe 2026-10-14): nur Sterne und Truemmer duerfen fallen.
- Kern-Stack 4 KB: grosse Felder `static` (`-fstack-usage`, groesster Rahmen 384 Byte).
- Quellen mit Edit/Write bearbeiten, nicht per Shell-Heredoc: Backslashes (`\n`) gehen dabei kaputt (mehrfach passiert).
  Python-Hilfsskripte in den Scratchpad schreiben und mit `python -I datei` starten.
- `mingw32-make` immer mit `< /dev/null`; vorher `source tools/env.sh`.
- ROMs (MAME-Satz starwars1 bzw. starwars.zip) nie einchecken oder weitergeben; zum Testen liegt eine Kopie in
  `sdcard/roms/` (gitignored).

## Bauen
```
source tools/env.sh
cd game
mingw32-make host  < /dev/null   # Simulator build/sw_host.exe (SDL2.dll aus C:/msys64/mingw64/bin daneben)
mingw32-make cost  < /dev/null   # Kostenmessung build/sw_cost.exe (echter Strichgenerator des Kits)
mingw32-make uvm2  < /dev/null   # build_uvm2/starwars.um2
mingw32-make wasm  < /dev/null   # Browser: build_wasm/ (index.html, starwars.js, .wasm); emsdk unter ~/emsdk; per HTTP ausliefern
mingw32-make sd    < /dev/null   # beide Images nach ../sdcard/ (DER eine Ort: roms/, config/, Images; ganz auf die Karte)
```
Simulator und Messung ohne Fenster: Umgebungsvariablen in `game/host/host_sdl.c` (Kopf) und `docs/RESUME.md`.
