# Stand

Stand: 2026-10-14 (zweiter Durchgang nach erstem Test des Besitzers). Architektur und Messwerte:
[DESIGN.md](DESIGN.md), weitermachen: [RESUME.md](RESUME.md).

## Was laeuft (im Simulator und in der Kostenmessung)

- Das ganze Spiel aus dem C-Port: Attract, Start (Free Play), Wahl des Todessterns, Weltraum, Oberflaeche,
  Graben, Highscores, Optionen im NOVRAM. ROMs aus `roms/starwars.zip` (bzw. starwars1.zip/starwar1.zip) per CRC.
- **Ton**: die Soundplatine in C (Soundprogramm SNDAUD/SNDPM/SNDSPK, vier POKEYs, Sprachchip TMS5220) ueber die
  Audio-Buchse der UVMC2 (32 kHz). Menue: SOUND, VOLUME. Am PC ueber SDL, `SW_WAV` schreibt mit.
- Eigener ganzzahliger AVG-Renderer: Sparstufen nach Tags, Clipping, Lage der Anzeigen, Drehung, Sichtfenster.
- Bildlage **VERTICAL**: unverzerrt (4:3), die Hoehe fuellt die Roehre, links/rechts beschnitten (VISIBLE WIDTH);
  die Anzeigen ruecken quer nach innen; Seiten (Attract, Highscores, Auswahl, Initialen) werden so verkleinert,
  dass sie ganz zu sehen sind. **HORIZONTAL**: gedreht, ganzes Bild. Je Lage eigene Kalibrierung.
- Profile ARCADE / BALANCED (Standard: halbe Sterne, Nase und Kanonen aus, Schild als Zahl, Attract kurz,
  Budget) / SMOOTH / CUSTOM; alles einzeln im Menue.
- Attract kurz: Highscores nur Titel + Tabelle (alle zehn Zeilen), Banner ohne Score/Wave, Logo in einer
  Helligkeit und beim Lauftext ausgeblendet, **Lauftext neu** (drei Zeilen, Perspektive, weiche Blenden, synchron
  zum Spiel), Anleitung Punkt fuer Punkt, keine Sterne. Muenz- und Credit-Anzeigen immer weg.
- Budget laesst nur noch Sterne und Truemmer weg, nie Inhalt.
- Knueppel selbstkalibrierend; Menue mit Knopf 1 im Attract oder Knoepfen 3+4.
- SD-Karte: `Star Wars.um2` (150 MHz) und `Star Wars 300.um2` (UVM2_SYS_MHZ=300).
- Image 507 KB (Grenze rund 512); Kommandoliste 16384 Befehle.

## Messwerte (host_cost.c, BALANCED, VERTICAL; Budget 30000 Zyklen = 50 Hz)

| Seite / Phase | Mittel | Max | ueber 50 Hz |
|---|---|---|---|
| Logo (06, vor dem Lauftext) | 26k | 26k | 0 |
| Lauftext (06) | 13-28k | 30k | < 1 % |
| Anleitung (08) | 14k | 34k | 2 Bilder |
| Highscores (0C, 0E) | 41-44k | 44k | immer (~34 Bilder/s) |
| Initialen (3A) | 44k | 51k | immer |
| Weltraum (20) | 21k | 36k | 5 % |
| Oberflaeche (24/26) | 12-24k | 36k | 0-5 % |
| Graben (30) | 29k | 50k | 41 % |

## Bekannte Grenzen und offene Fragen

- **Am Geraet noch offen**: Rechenzeit auf Kern 0 (Spiel, Ton, Liste bauen; daher zusaetzlich das 300-MHz-Image),
  wirkliche Bildrate (Kit-HUD: Knoepfe 1+4 zwei Sekunden, F), Klang und Pegel an der Buchse, Budget 27000.
- **Ton nur ueber die Buchse der UVMC2**, nicht ueber den Lautsprecher der Vectrex. Ein Weg dorthin waere der
  4-Bit-Sample-Pfad des Kits (uvm2_smp, Lautstaerkeregister des PSG, ~8-12 kHz) als fortlaufender Ring.
- **Volle Textseiten flimmern leicht** (~34 Bilder/s): Highscores (Titel + 10 Zeilen), Initialen-Eingabe. Text
  kostet auf dem Vectrex ~80 Buszyklen je Strich; gemessen und verworfen: Raster-Schrift (Schieberegister) und
  Rampen mit Luecken (v_directGapped) waren beide teurer (DESIGN.md).
- **Graben**: Mittel 29k, Spitzen 50k (viele kleine ferne Paneele). Moeglich: Detailstufe fuer winzige ferne
  Striche.
- Keine Zwischenbilder: das Spiel rechnet 13-20 Runden je Sekunde, Bewegungen springen wie am Automaten.
- Arcade-Profil: die ungekuerzte Anleitung braucht bis 21000 Befehle, die Liste hat 16384; der Rest wird
  weggelassen (vx_rstats.list_full), nicht halb gezeichnet.
- HORIZONTAL: Drehrichtung wie das Kit (im Uhrzeigersinn); am Geraet zu bestaetigen.
- Ungeklaert: Nachricht "84" des Besitzers (2026-10-14).

## Aufgaben

1. Am Geraet: 150 oder 300 MHz, Bildrate, Ton, Steuerung, Speichern; Budget nachmessen.
2. Ton auch ueber den Vectrex-Lautsprecher (Ring ueber uvm2_smp), als Einstellung.
3. Graben: Detailstufe fuer ferne Paneele; Highscores/Initialen ruhiger.
4. Zwischenbilder (optional), falls Rechenzeit bleibt.
