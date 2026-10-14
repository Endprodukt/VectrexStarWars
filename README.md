# Star Wars fuer Vectrex (UVMC2)

Star Wars (Atari 1983) auf der Vectrex mit der Ultimate Vectrex Multicart 2. Das Spiel ist der von Hand nach C
portierte Automat (aus Star Wars Enhanced), kein Emulator; gezeichnet wird mit dem UVMC2 Starter Kit, moeglichst
flackerfrei.

## Auf die Karte

```
Star Wars.um2          aus game/build_uvm2/sd/ (mingw32-make sd)
roms/starwars.zip      der eigene MAME-Satz (starwars1; auch starwars1.zip + starwars.zip oder starwar1.zip)
```

## Bedienung

| | |
|---|---|
| Knueppel | Fadenkreuz (hoch = hoch; im Menue umkehrbar). Mitte und Reichweite lernt das Spiel selbst |
| Knoepfe 1-4 | Feuer (am Automaten: linker Abzug, linker Daumen, rechter Daumen, rechter Abzug) |
| Attract: Knopf 2, 3 oder 4 | Spiel starten (Free Play) |
| Attract: Knopf 1 | Optionsmenue |
| Knoepfe 3+4 halten | Optionsmenue, jederzeit (das Spiel steht) |
| Menue | Knueppel hoch/runter waehlen, links/rechts aendern, Knopf 1 oeffnen, Knopf 4 zurueck / speichern |
| Knoepfe 2+3 beim Start | Strahlkalibrierung der Konsole (Kit) |
| Knoepfe 1+4 zwei Sekunden | Diagnose-Anzeige des Kits |

Profile: **ARCADE** (alles wie am Automaten, flackert), **BALANCED** (Standard: halbe Sterne, nur die Nase, Schild
als Zahl, gekuerzter Attract, Budget-Limit), **SMOOTH** (noch weniger). Bildlage **VERTICAL** (Vectrex steht,
Bild fuellt den Schirm) oder **HORIZONTAL** (gedreht, Vectrex auf der Seite), je mit eigener Kalibrierung unter
SCREEN CALIBRATION.

Bauen, Messen, Stand: [CLAUDE.md](CLAUDE.md), [docs/RESUME.md](docs/RESUME.md), [docs/STATUS.md](docs/STATUS.md).
