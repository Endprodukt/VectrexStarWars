# Star Wars fuer Vectrex (UVMC2)

Star Wars (Atari 1983) auf der Vectrex mit der Ultimate Vectrex Multicart 2. Das Spiel ist der von Hand nach C
portierte Automat (aus Star Wars Enhanced), kein Emulator; gezeichnet wird mit dem UVMC2 Starter Kit, moeglichst
flackerfrei.

## Auf die Karte

```
Star Wars.um2          aus sdcard/ (mingw32-make sd legt beide Images dort ab; der Ordner ist die Karte)
Star Wars 300.um2      dasselbe mit 300 MHz Kerntakt (falls die 150-MHz-Fassung ruckelt)
roms/starwars.zip      der eigene MAME-Satz (starwars1; auch starwars1.zip + starwars.zip oder starwar1.zip)
```

## Bedienung

| | |
|---|---|
| Knueppel | Fadenkreuz (hoch = hoch; umkehren: CONTROLS, INVERT Y). Mitte und Reichweite lernt das Spiel selbst |
| Knoepfe 1-4 | Feuer (am Automaten: linker Abzug, linker Daumen, rechter Daumen, rechter Abzug) |
| Attract: Knopf 2, 3 oder 4 | Spiel starten (Free Play) |
| Attract: Knopf 1 | Optionsmenue |
| Knoepfe 3+4 halten | Optionsmenue, jederzeit (das Spiel steht) |
| Menue | Knueppel hoch/runter waehlen, links/rechts aendern, Knopf 1 oeffnen, Knopf 4 zurueck / speichern |
| Knoepfe 2+3 beim Start | Strahlkalibrierung der Konsole (Kit) |
| Knoepfe 1+4 zwei Sekunden | Diagnose-Anzeige des Kits |

Ton: ueber die Audio-Buchse der UVMC2 (Kopfhoerer oder Verstaerker); im Menue unter GAME OPTIONS SOUND und VOLUME.

Profile: **ARCADE** (alles wie am Automaten, flackert), **BALANCED** (Standard: halbe Sterne, Nase und Kanonen
aus, Schild als Zahl, gekuerzter Attract, Graben einfacher, Catwalks massiv, Tiefe durch Helligkeit, Budget-Limit), **SMOOTH** (noch
weniger). Jede Stufe einzeln unter GRAPHICS. Bildlage **VERTICAL**
(Vectrex steht, Bild unverzerrt, die Hoehe fuellt den Schirm, links und rechts etwas weniger Sicht) oder
**HORIZONTAL** (gedreht, Vectrex auf der Seite), je mit eigener Kalibrierung unter SCREEN CALIBRATION.

Bauen, Messen, Stand: [CLAUDE.md](CLAUDE.md), [docs/RESUME.md](docs/RESUME.md), [docs/STATUS.md](docs/STATUS.md).
