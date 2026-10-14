# Stand

Stand: 2026-10-14. Architektur und Messwerte: [DESIGN.md](DESIGN.md), weitermachen: [RESUME.md](RESUME.md).

## Was laeuft (im Simulator und in der Kostenmessung; AN DER KONSOLE NOCH NICHT GESEHEN)

- Das ganze Spiel aus dem C-Port: Attract, Start (Free Play), Wahl des Todessterns, Weltraum, Oberflaeche,
  Graben, Highscores, Optionen im NOVRAM. ROMs aus `roms/starwars.zip` (bzw. starwars1.zip/starwar1.zip) per CRC.
- Eigener ganzzahliger AVG-Renderer mit Sparstufen nach Tags, Clipping, HUD-Lage und -Groesse, Drehung.
- Profile ARCADE / BALANCED (Standard) / SMOOTH / CUSTOM; einzeln: Sterne, Nase und Kanonen, Schild als Zahl,
  Attract kurz, Budget-Limit, Helligkeit, 50/60 Hz, Spieltempo (wie 6809 / Automat / 20 je s).
- Bildlage VERTICAL / HORIZONTAL mit je eigener Kalibrierung (Groesse, Lage); Anzeigen getrennt skalier- und
  verschiebbar; Testbild mit Rand, Kreis, Mittelkreuz und Musteranzeigen.
- Knueppel selbstkalibrierend (Ruhelage, Reichweite, gespeichert), Y umkehrbar, Empfindlichkeit, neu lernen.
- Menue: Knopf 1 im Attract, Knoepfe 3+4 jederzeit.
- Immer Free Play; Muenz- und Credit-Anzeigen sind immer ausgeblendet.
- Attract gekuerzt (SHORT): Highscores nur Titel + Tabelle (1-5 / 6-10 im Wechsel), Banner ohne Score/Wave,
  Logo blendet beim Lauftext aus, Sterne dahinter weg, Anleitung Punkt fuer Punkt.
- Einstellungen `config/STARWARS.CFG`, NOVRAM `config/STARWARS.NV` (geschrieben nur im Attract).
- Diagnose im Kit-HUD (Knoepfe 1+4 zwei Sekunden): S Striche, B weggelassene Tags, L volle Liste, P Phase.
- Image 455 KB von rund 500 KB; Kommandoliste 20480 Befehle.

## Messwerte (host_cost.c, Profil BALANCED, 9000 Bilder gespielt + Attract)

| Phase | Mittel | Max | ueber 50 Hz |
|---|---|---|---|
| Attract (05-0C) | 20-26k | 34k | < 1 % |
| Weltraum (20) | 24,6k | 40k | 11 % |
| Oberflaeche (24/26) | 17-28k | 41k | 0-8 % |
| Graben (30) | 24,5k | 36k | 0,6 % |
| alle | | | 3 % (beide Lagen) |

ARCADE (alles): Attract bis 103k, Anleitung bis 127k Zyklen: flackert stark, wie gewollt nur auf Wunsch.

## Bekannte Grenzen und offene Fragen

- **Nicht an der Konsole getestet.** Offen: Rechenzeit auf Kern 0 (Spielrunde + Liste bauen; notfalls
  `UVM2_SYS_MHZ=300`), wirkliche Bildrate (HUD: F), Budget 27000 als Annahme fuer den Rest des 20-ms-Rahmens,
  Lage und Groesse auf der Roehre, Helligkeitsstufen, ob das Schreiben auf die Karte (NOVRAM, Einstellungen,
  nur im Attract) sichtbar ruckelt. (`uvm2_sd_write` legt `config/` selbst an, `make_parents` in uvm2_sd.c.)
- **Kein Ton.** Das Soundprogramm (SNDAUD/SNDPM/SNDSPK) gibt es im Pi-Port in C, dazu POKEY- und TMS5220-Nachbau;
  ueber den Audio-Ausgang der UVMC2 (PT8211, `uvm2_jack`) waere es moeglich. Noch nicht portiert.
- **Keine Zwischenbilder**: das Spiel rechnet 13-20 Runden je Sekunde, Bewegungen springen wie am Automaten. Der
  Pi-Port rechnet Zwischenbilder aus dem Spielzustand (`game/subframe.c`); braeuchte Kopien der Maschine (PSRAM)
  und Rechenzeit.
- Dichte Weltraumszenen (viele TIE-Fighter, Vader) liegen in 11 % der Bilder ueber Budget: Schiffe sind geschuetzt.
  Moeglich: Detailstufe fuer ferne Objekte.
- Das Budget reagiert ein Bild spaet: das erste Bild einer neuen Seite kann einmal ueber Budget liegen.
- Text ist teuer (~80 Zyklen je Strich); Raster-Schrift und Glyphen-Umsortierung gemessen und verworfen (DESIGN.md).
- Wahl des Todessterns: das Budget laesst die Kopfzeilen (SELECT A DEATH STAR, FIRE LASER ...) weg, die Schilder
  der drei Todessterne bleiben.
- 60-Hz-Budget (22500) ist geschaetzt.
- HORIZONTAL: Drehrichtung wie das Kit (im Uhrzeigersinn). Ob die Konsole dafuer links- oder rechtsherum liegt,
  ist am Geraet zu bestaetigen.

## Aufgaben (Reihenfolge)

1. An der Konsole: Bild, Flackern, Bildrate (HUD), Steuerung, Speichern pruefen; Budget anpassen.
2. Ton ueber den Audio-Ausgang (Soundprogramm, POKEY, TMS5220 aus dem Pi-Port).
3. Detailstufe fuer ferne Schiffe im Weltraum.
4. Zwischenbilder (optional, Einstellung), falls Rechenzeit und RAM reichen.
