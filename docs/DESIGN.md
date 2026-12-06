# Star Wars fuer Vectrex – Architektur und Entscheidungen

## Ziel (Vorgaben des Besitzers, 2026-10-14)

- Star Wars (Atari 1983) aus dem bereits nach C uebersetzten Spiel (Star Wars Enhanced) auf Vectrex + UVMC2,
  mit dem UVMC2 Starter Kit. Ein **unabhaengiger Port**: nichts aus den Enhanced-Erweiterungen.
- **Moeglichst flackerfrei** und fluessig. Kompromisse sind erlaubt, solange sie im Optionsmenue schaltbar sind.
  Wer will, spielt die Arcade-Fassung (alles gezeichnet) und nimmt das Flackern in Kauf.
- Zeichenroutinen und die grossen Textseiten des Attract anpassen, ueberladene Bilder entschaerfen.
- Steuerung wie im Enhanced-Build (Joch exakt durchgereicht, Ruhelage = Mitte), aber automatisch kalibriert.
- Kalibriermodus fuer Bildgroesse, Lage (je Konsole verschieden) und Lage der Anzeigen.
- Sparen: Schild nur als Zahl, Nase und Fluegel (Kanonen) optional, weniger Sterne.
- Attract (2026-10-14, im Lauf praezisiert): Highscore-Seite ohne alles ueber "PRINCESS LEIA'S REBEL FORCE" und
  unter der Tabelle; STAR-WARS-Bild ohne Punkte und Welle oben; beim Lauftext das Logo frueher ausblenden und
  die Sterne dahinter weg.
- Zwei Bildlagen als Einstellung: VERTICAL (Vectrex steht normal, Bild fuellt den hohen Schirm) und HORIZONTAL
  (Bild gedreht, Vectrex auf der Seite). Einstellungen im Attract mit Knopf 1.
- Starter Kit aktualisiert: frischer Klon (Kit b89ccd7, SDK 7698696, 2026-10-14) in `uvmc2-starter-kit/`.

## Aufbau

```
game/src/sw/        der Automat in C (Kopie aus F:\Star Wars New\src, Stand 90b1990)
  core/             Speicherbild sw_machine (RAM, VG-RAM, NOVRAM, Math Box, Eingaenge), Symbole, Tags
  game/             alle Routinen des Hauptprogramms (WSINT, WSMAIN, Phasen, Objekte, Graben, ...)
  mbox/             Math-Box-Programme (aus SWMP.MAC erzeugt)
  avg/              nur noch die Zeichenzeit des AVG (fuer GAME SPEED = LIKE 6809)
  rom/romset.h      ROM-Struktur (verkleinert, ab 0x6000)
game/src/vx/        der Vectrex-Teil
  main.c            Echtzeit -> 246-Hz-Interrupts des Spiels; je 50-Hz-Bild zeichnen
  render.c          AVG-Displayliste -> v_directDraw32; Tags, Kuerzungen, Budget, Drehung
  input.c           Knueppel -> Joch (selbstkalibrierend), Knoepfe -> Schalter
  menu.c            Optionsmenue, Kalibrierbild
  settings.c        config/STARWARS.CFG, config/STARWARS.NV (NOVRAM)
  romload.c         ROMs aus roms/starwars1.zip, starwars.zip, starwar1.zip (CRC)
  plat.c            SD, PSRAM, Zeit, HUD-Zeilen (nur UVMC2)
game/host/          Simulator (SDL), Kostenmessung (echter Strichgenerator), Plattform am PC
```

### Takt

Wie im Pi-Port: der 246,09-Hz-Interrupt (WSINT) laeuft nach Echtzeit (Haupttakt 12,096 MHz, 49152 Takte je
Interrupt), die Hauptschleife rechnet mit `steady_frames` im festen Takt ihrer Phase (13 bis 20 Runden je
Sekunde, Mittel des Automaten). Der Vectrex zeichnet unabhaengig davon 50-mal je Sekunde die Displayliste, die
gerade gilt (VG-RAM ab Adresse 0, wie der AVG). Das Bild steht also ruhig, auch wenn das Spiel langsamer rechnet;
Bewegungen springen im Takt des Spiels wie am Automaten (Zwischenbilder: offen, siehe STATUS).

### Renderer

Ganzzahliger AVG-Interpreter (Positionen in 1/256 AVG-Einheit). Jedes Wort des VG-RAM traegt einen Tag
(`core/tags.h`: welche Routine es schrieb). Darueber entscheidet `tag_hidden` je Bild:

| Einstellung | wirkt auf |
|---|---|
| STARS ALL/HALF/QUARTER/OFF | SW_TAG_STAR (Schluessel = Sternnummer) |
| NOSE AND GUNS ON/GUNS/NOSE/OFF | SW_TAG_PLANE (0 Nase, 1-4 Kanonen) |
| SHIELD GAUGE/NUMBER | SW_TAG_SCORE 3 (Titel und Balken); 4 die Ziffer, 5 SHIELDS GONE (Tags in gas.c) |
| ATTRACT TEXT FULL/SHORT | Highscore-, Banner-, Anleitungsseite (siehe unten) |
| BUDGET LIMIT | Tags nach Rang weglassen, bis das Bild ins Budget passt |

Clipping auf das Bild des Automaten (VGEDG: +-127,5 x -153..+150 AVG-Einheiten) passiert hier, das SDK schneidet
nicht. Abbildung: `size_x` = halbe Breite des Automatenbildes, `size_y` = halbe Hoehe, in Ablenkeinheiten
(v_directDraw32), je Lage (VERTICAL/HORIZONTAL) eine Kalibrierung. HORIZONTAL dreht bei der Ausgabe
(x, y) -> (y, -x), wie `uvm2_draw_rotate` des Kits.

### Budget (Messwerte 2026-10-14, `host_cost.c`)

- Ein 50-Hz-Bild hat 30000 Buszyklen. Gemessen mit dem Strichgenerator des Kits: **rund 46 Zyklen je Rampe**
  (Sample-and-Hold-Fenster, nicht die Laenge: halbe Bildgroesse spart nur 4 %). Ein Strich mit Sprung davor sind
  zwei Rampen.
- Text: die Schrift des Automaten ist im ROM schon bestmoeglich verkettet (Glyphen teilen sich Enden per JMPL);
  ein Textstrich kostet mit Sprung **rund 80 Zyklen**, also passen nur ~80 Zeichen in ein 50-Hz-Bild.
- **Raster-Schrift ueber das Schieberegister (wie das BIOS) gemessen und verworfen**: bei der Schriftgroesse des
  Automaten reicht die Rampengeschwindigkeit nicht fuer mehr als ein Zeichen je Rampe, jede Zeile zerfaellt in
  7 Rampen je Buchstabe (Highscore-Seite 120k statt 50k Zyklen).
- **Umsortieren der Glyphen** (Eulerwege, Verlaengern) gemessen: keine Ersparnis.
- Das Budget-Limit misst je Tag die Kosten (`vx_list_cycles` vor/nach) und laesst im naechsten Bild so viele Tags
  weg wie noetig: Sterne, Truemmer, Paneele des Grabens, Lauftext (ferne Zeilen zuerst), Textzeilen (aeltere
  zuerst), Highscore-Zeilen (untere zuerst), Logo. Nie: Schiffe, Tuerme, Graben, Laser, Schuesse, Fadenkreuz, Nase,
  Anzeigen, Todessterne. Weggelassene Tags behalten ihre letzten Kosten (kein Schaukeln). Budget 27000 bei 50 Hz,
  22500 bei 60 Hz (Rest fuer Recalibrate, Rahmen, Eingabe; noch nicht an der Konsole gemessen).
- Ergebnis Profil BALANCED, gespieltes Skript ueber 9000 Bilder: 97 % der Bilder unter 30000 Zyklen (beide
  Lagen); ARCADE: Attract bis 103k, Anleitung bis 127k Zyklen (8 bis 17 Bilder je Sekunde, starkes Flackern).

### Attract gekuerzt (ATTRACT TEXT = SHORT)

- Highscore-Seite (auch nach dem Spiel, Phase 0D/0E, erkannt an den HISCORE-Tags): nur "PRINCESS LEIA'S REBEL
  FORCE" und die Tabelle; Meldungen 0..0x0D (Copyright, GAME OVER, Muenzen, Credits, PULL TRIGGER) und
  Punkte/Welle weg. Titel und zehn Zeilen sind ~540 Striche: Plaetze 1-5 und 6-10 wechseln alle 3 s.
- STAR-WARS-Bild: Punkte und Welle weg (alle Attract-Phasen). Sobald Lauftext steht: Logo blendet in 0,8 s aus,
  Sterne weg.
- Anleitung (FLIGHT INSTRUCTIONS): nur der neueste der fuenf Punkte, ohne Titel und ohne PULL TRIGGER TO START
  (alle zusammen ~1550 Striche; zwei Seiten zu 2-3 Punkten waeren 650-740 Striche, doppelt zu viel; der laengste
  Punkt allein ~360). Gewuenscht waren zwei Seiten "oder was sinnvoll ist, damit es nicht flackert" (2026-10-14).
- Muenzen: alles ueber Muenzen und Credits (INSERT COINS, Preis, Credits) faellt IMMER weg, auch im Profil ARCADE;
  das Spiel laeuft immer als Free Play (Vorgabe 2026-10-14).

### Steuerung

Analoger Knueppel (`v_setAnalog(1)`, das SDK zieht die Ruhelage beim Einschalten ab). Dazu gelernt und
gespeichert: weitester Ausschlag je Richtung (Start 3/4 des Weges), Ruhelage (im Attract nach 2 s Stillstand).
Joch exakt durchgereicht (`sw_machine.yoke_exact`). Knoepfe 1-4 = linker Abzug, linker Daumen, rechter Daumen,
rechter Abzug (alle feuern). Free Play immer (Option COIN VALUE = 0 jedes Bild erzwungen).

### Menue

Attract: Knopf 1 oeffnet (startet dort kein Spiel; 2-4 starten). Jederzeit: Knoepfe 3+4 eine halbe Sekunde.
Seiten OPTIONS (Profil, PICTURE), GRAPHICS, CONTROLS, SCREEN (Kalibrierung mit Testbild), GAME (Optionen aus dem
NOVRAM). Knopf 1 waehlen, Knopf 4 zurueck/speichern. Strahlkalibrierung der Konsole bleibt beim Kit (2+3 beim Start).

## Zweiter Durchgang (2026-10-14, nach dem ersten Test)

Vorgaben: Ton fehlt; VERTICAL ohne Strecken (Hoehe fuellt, quer beschnitten); Nase wie Fluegel optional; keine
Highscore-Seiten im Wechsel, lieber Sterne weg; im ganzen Attract; das Logo zeigte nur "AR" (das Budget hatte
Teile weggelassen); "sachen fehlen"; Lauftext neu und sauber.

- Budget laesst nur noch Sterne und Truemmer weg (bt_rank). Inhalt bleibt immer; eine volle Seite wird eben
  langsamer.
- Logo: 243 Helligkeitswechsel je Bild (ZZ je Vektor) kosteten 14000 Zyklen und trennten die Ketten; mit ATTRACT
  SHORT in einer Helligkeit (40000 -> 26000 Zyklen, gleiche Striche).
- Lauftext (crawl_draw): eigene Zeitachse aus BN_CNT, acht Zeilen gleichmaessig durch ein perspektivisches Fenster,
  hoechstens gut drei sichtbar, Groesse 1/(1+1,5q), unten ein-, oben ausgeblendet, alle Zeilen gleich gross (die
  laengste fuellt 232/256 der Breite). Der Automat liess alle acht 6 s lang zugleich stehen (~700 Striche).
- **Rampen mit Luecken (v_directGapped) fuer Text gemessen und verworfen**: Waagrechte/senkrechte Segmente zu
  Rampen mit Luecken zusammengefasst: 72k statt 44k Zyklen auf der Highscore-Seite; der Strahl muss die Luecken
  durchfahren, und schon eine einzelne Luecken-Rampe kostet ~290 Zyklen gegen ~80 fuer einen normalen Strich.
- VERTICAL: siehe "Ganzer Schirm" unten (vierter Durchgang); Flug: Phasen 1D..3A und DX1..DX3, alles andere
  ist eine Seite (s_fit, nur noch fuer VISIBLE WIDTH von Bedeutung).
- Ton: sw/sound (aus dem Pi-Port, ganzzahlig, ohne 6809), 32 kHz, je Interrupt 6144 Takte der Platine; POKEY mit
  bitgepacktem 17-Bit-Zaehler, Resten statt 64-Bit-Modulo, stumme Kanaele in einem Schritt (am PC: Ton kostet
  ~260 ms je 180 s Spiel). Pegel 3x MAME-Mischung.

## Dritter Durchgang (2026-10-14, nach dem zweiten Test; 150 MHz reichen)

- **Strichpuffer** (render.c, sb_flush): Striche werden je Bild gesammelt (SB_MAX 1024, 14 Byte je Strich,
  Tag-Index fuer das Budget), dann verdeckt, zu Zuegen gefasst und gierig geordnet: Suche nach dem naechsten
  Anfang oder Ende ueber ein Gitter von 2048 Einheiten (Ring um die Zelle des Stifts, ein Ring Nachsehen).
  Gemessen mit host_cost.c: SW_SORT=1 (gierig, O(n^2)) = SW_SORT=5 (Gitter); Zickzack in Baendern
  (SW_SORT=4) und Zellensortierung (SW_SORT=2) brachten nichts. Gewinn: Spruenge ueber 24 Einheiten kosten
  im SDK eine Neuzentrierung (~211 Zyklen, PCR 66 -> 22 auf der Highscore-Seite), und Zuege, die sich
  beruehren, brauchen keinen Sprung (chained 175 -> 295). Platz: Kommandoliste 16384 -> 12288.
- **Catwalks** (Modell TDSWFF: dreiseitiges Prisma von der Wand zur Mitte, PANEL-Tags 2/3) massiv: konvexe
  Huelle der 8 Ecken, Cyrus-Beck-Schnitt fuer TRENCH- und PANEL-Striche; ein Catwalk verdeckt nur spaeter
  gezeichnete (pnvw: nah nach fern). Kosten im Catwalk-Graben 32,2k -> 30,4k (das Verdeckte faellt weg).
- **Farbe 0**: das Spiel zeichnet zerstoerte Bunker und Turmspitzen mit VGCOFF (Farbe 0 = schwarz), der
  Renderer kannte keine Farben. Jetzt unsichtbar.
- **Explosion des Todessterns**: dcircl/dring rufen VJBCR2 (28 Striche) bis 63-mal je Bild; der Renderer zaehlt
  die Aufrufe im Abschnitt vorab (xp_plan) und laesst jeden n-ten zu, hoechstens 8. VJBCR2 endet mit SCAL
  VGSCAL und CNTR, das wird beim Weglassen nachgebildet.
- Anleitung: drei Seiten zu zwei Punkten (bis 630 Striche, 47k Zyklen): Vorgabe. Lauftext-Fenster 300 -> 320
  (340 waren 4 Zeilen und 42k). Attract: jeder achte Stern. Testpunkte (VJINIT, Tag INIT) weg.
- TRENCH DETAIL SIMPLE: an Wandpaneelen und Geschuetzen Striche unter 2 AVG-Einheiten weg (Graben 29,4k -> 25,1k).
- **Tiefe durch Helligkeit** (Wunsch 2026-10-14, "ueberall gleich hell"): der Renderer kennt keine Entfernung,
  aber die Ausdehnung jedes Tags auf dem Schirm im vorigen Bild (bt_ent.ext, aus der Umgrenzung der Striche):
  ab 4000 Einheiten hell, ab 1600 mittel (168/256), darunter fern (112/256) - Stufen im Verhaeltnis 1,5. Gilt
  fuer OBJECT, SHOT, XPLD, PANEL und den Todesstern im Anflug (DSTAR 3). Die langen Grabenlinien (TRENCH 0-8)
  werden in drei Stuecke geteilt, das Ende naeher am Fluchtpunkt (Bildmitte des Spiels, VGOFFY) dunkler.
  Sterne fest 160/256. Kosten: Weltraum 18,0k -> 20,2k, Graben 21,6k -> 23,4k (jeder Z-Wechsel ~58 Zyklen,
  die geteilten Linien 16 Striche). Ausgabe nach Helligkeit gruppiert gemessen und verworfen (Graben 24,6k).
- **Sortierung verworfen** (2026-10-14, nach dem dritten Test): die gierige Reihenfolge der Zuege war auf der
  Konsole "komplett wobbly und durcheinander". Grund: das SDK zentriert den Strahl nach langen Spruengen neu
  und traegt die Rundungsschuld der Rampen entlang der Kette weiter; der Weg des Strahls ist damit Teil der
  Geometrie, und eine Reihenfolge, die sich mit jeder kleinen Bewegung aendert, zeichnet dieselbe Linie jedes
  Bild etwas anders. Das Kit sagt es in CLAUDE.md, Invariante 4 ("stroke reordering ... measured as a
  shimmer"). Der Puffer bleibt (Verdeckung, Kosten je Tag), die Reihenfolge ist die des Automaten. Lehre:
  nichts umsortieren, was von Bild zu Bild stabil sein muss; sparen nur, was wegbleiben darf.
- **Punkte und Feuerbaelle** (2026-10-14, vierter Test): Punkte (Laenge 0) waren auf der Roehre mal da, mal
  nicht: zu kurze Rampe. Jetzt Striche von DOT_LEN = 64 Einheiten; die Punktmuster des Todessterns (DSTAR 3,
  bis 260) nur jeder zweite nach Nummer (stabil, die Zahl je Bild ist konstant). Das Budget laesst Sterne
  nicht mehr weg (STAR aus bt_rank): das Weglassen je nach Bild war das "in and out of existence". Feuerbaelle
  (SHOT, 52 Striche): jeder zweite Strich, Helligkeit x 1,5, keine Tiefenstufe. RELEARN STICK als Durchgang
  mit Anzeige (input.c relearn_step): Reichweite ab +-32 waechst mit den Ausschlaegen, die Mitte ist die Lage
  beim Loslassen (wartet bis 10 s darauf).
- **Initialeneingabe** (2026-10-15, "ein Flicker-Fest": 977 Striche, 70k Zyklen; die Phase ist ENT/ENT+1,
  0F/10, nicht 3A - das ist der Tod im Graben): Meldungen und die neun fremden Zeilen weg (die Zeile des
  Spielers ist die weisse, s.color == 7), der Buchstabenrahmen um seine Mitte (Umgrenzung des vorigen Bildes,
  bt_ent.px*) um ENTRY_P in die Bildmitte vergroessert, die Buchstaben selbst um ENTRY_G (Deltas in den
  ROM-Routinen bei depth > 0), die Zeile um ENTRY_ROW, das Fadenkreuz mit dem Rahmen (es waehlt die
  Buchstaben). Ergebnis 186 Striche, 14,5k. Test: SW_FORCERAM=3000,0x485C,0x99 (Punktzahl 99 Mio.).
- **Nase und Kanonen in VERTICAL**: PLANE um die untere Bildmitte mit win_x/size_x verkleinert (0,65).
- **VERTICAL nativ** (2026-10-15; vorher beschnitten mit Sichtfenster, Seiten eingepasst, Nase/Kanonen extra
  verkleinert - "nicht nativ eingebunden": Laser kamen nicht aus den Kanonen, im Level-Select war das Cockpit
  doppelt verkleinert, Fadenkreuz und Schuesse konnten ausserhalb liegen): size 16500 x 12375, win_x 0, keine
  Sonderbehandlung mehr. Eine Abbildung fuer alles; der Preis ist die kleinere Darstellung (85 % der
  HORIZONTAL-Groesse). hud_y 3500 nutzt den Platz ueber dem Spielfeld. cfgver in der Einstellungsdatei, damit
  alte Dateien angepasst werden.
- **Schild als Striche** (shield_bars in render.c): S.GAS Striche von 700 Einheiten, 450 auseinander, oben in der
  Mitte auf der Hoehe der Punkteanzeige (Umgrenzung des SCORE-Tags im vorigen Bild); Titel, Balken und Ziffer
  des Automaten weg, SHIELDS GONE bleibt.

## Vierter Durchgang (2026-10-15): VERTICAL auf dem ganzen Schirm, Kommentare Englisch

- **Vorgabe**: "Stell dir vor, wir wuerden 1983 das Spiel auf Vectrex portieren, muessen aber den Vectrex-Schirm
  benutzen: nichts abschneiden, die einzelnen Objekte an den Schirm anpassen, das Gameplay bleibt gleich, aber
  auf dem gesamten Schirm." Das 4:3-Bild auf der Breite (dritter Durchgang) nutzte nur 12375 von rund 20500
  Einheiten Hoehe; Fadenkreuz und Kanonen wirkten abgeschnitten.
- **Zwei Abbildungen** (render.c, Kopf, map_pos/map_obj): POSITIONEN fuellen den Schirm, x auf size_x
  (16500), y auf size_y (19500, von +-20500 gemessen im Kit, docs/08/12); FORMEN behalten die Proportionen des
  Automaten (y-Massstab 3/4 der Breite, ky0). Jedes Objekt (OBJECT, SHOT, XPLD, SITE, PLANE, DSTAR, COUNT,
  MESS, HISCORE, ALPHABET, BANNER, SCORE) wird um seinen Anker mit der Formabbildung gezeichnet, nur der Anker
  nimmt die gestreckte Position: Objekte sind unverzerrt, nur anders verteilt. Linien ueber das Bild (TRENCH,
  PANEL, STAR, LASER) nehmen die Positionsabbildung an jedem Punkt: der Graben wird hoeher, die Catwalks mit
  ihm (sie haengen an den Waenden). Mit size_y = 3/4 size_x (HORIZONTAL) fallen beide zusammen: das reine
  Automatenbild, dort aendert sich nichts.
- **Anker** = Mitte der Umgrenzung des Tags in DIESEM Bild (bt_ent.bx*, in x256/4). Darum bildet der
  Strichpuffer erst in sb_flush ab (die Striche liegen bis dahin in Automatenkoordinaten, x256/4, int16); vorher
  wurde beim Sammeln abgebildet. Ausnahmen: PLANE (Nase, Kanonen) ankert am Punkt der Umgrenzung, der der
  Bildmitte am naechsten liegt - die Spitze, wo der Laser (eine Linie, Positionsabbildung) beginnt; so passen
  Laser und Kanone exakt. Das Fadenkreuz bei der Initialeneingabe ankert mit dem Buchstabenrahmen (ALPHABET),
  damit es ueber seinem Buchstaben bleibt. Der Lauftext (SPMESS) ankert fest in der Bildmitte: seine
  Perspektive ist fuer das 4:3-Fenster gesetzt, ueber die ganze Hoehe gestreut standen die Zeilen zu weit
  auseinander (geprueft 2026-10-15).
- Gameplay: die Abbildung ist eine Bijektion; Fadenkreuz und Gegner ankern beide dort, wo sie stehen, also
  bleibt das Fadenkreuz ueber dem Ziel. Bei grossen Objekten (Todesstern im Anflug) weicht ein Punkt abseits der
  Mitte um (ky - ky0) * Abstand ab; dort wird nicht gezielt.
- Entry-Transformation und Schildstriche nutzen jetzt die Umgrenzung dieses Bildes (keine Verzoegerung mehr);
  Tiefe (ext) wird am Bildende aus der x256-Umgrenzung mit kx/ky0 berechnet. Punkte: Erkennung in x256
  (DOT_LEN/kx), Verlaengerung nach der Abbildung.
- Kosten (host_cost, BALANCED): praktisch unveraendert (Weltraum 21,7k, Oberflaeche 19,8k, Graben Welle 1 27,5k
  Mittel / 48k Max, Highscores 43,7k, Anleitung 22,4k / 54,9k Max; 3A-3C sind der Tod im Graben, 36k).
- **Bildgroesse aus dem Fenster der Konsole** (noch am 2026-10-15: auf dem Geraet des Besitzers verliess das
  Fadenkreuz bei +-16500 x +-19500 das Bild - sein Glas zeigt offenbar weniger als das eine vermessene; am
  Automaten bleibt das Fadenkreuz immer im Bild, es reicht bis 112 von 127,5 Einheiten): size_x/size_y = 0
  heisst "das Fenster des Kits" (uvm2_screen_win_x/y, uvm2_config.h; Wizard Knoepfe 2+3, WIN X / WIN Y auf den
  Rand des Glases; unkalibriert 15500 quadratisch) minus 1/32 (render.c vx_pic_size). Der ASPECT des Kits
  (aspect_q8) wird in out() auf die Geraete-x-Achse angewandt (256 = nichts). HORIZONTAL: Automatenbreite auf
  der langen Achse, 4:3, soweit die kurze reicht. Am PC: SW_WIN="x,y", sonst 18000,20500. cfgver 4: alte
  Dateien bekommen fuer beide Lagen 0 (auto). Nase und Kanonen in BALANCED/SMOOTH wieder an (das "raus wie
  die Fluegel" vom 2026-10-14 war eine Beschwerde, kein Wunsch). Solange das Kit unkalibriert ist (15500
  quadratisch, kein Roehrenformat), gelten feste 14500 x 17500.
- **Spielobjekte auf die Hoehe** (Besitzer, noch am 2026-10-15: "Backtracks-Screen ist vertikal, 3:4, du musst
  das mit den einzelnen Objekten einpassen"): die Formabbildung der 3-D-Objekte (OBJECT, SHOT, XPLD, SITE,
  PLANE, DSTAR 3/4; SB_BIG) ist kx * ky/ky0 quer und ky hoch, also die Hoehe des Schirms massgebend; die Handlung
  spielte sich sonst in einem Band von 63 % der Hoehe ab (Fadenkreuzbereich des Automaten +-96 von 151,5
  y-Einheiten). Text, Logo, Anzeigen, die Todessterne der Auswahlseite bleiben auf die Breite skaliert (eine
  Zeile fuellt sie). Was ueber den Rahmen reicht (Kanonen in den Ecken), schneidet clip_dev in Ablenkeinheiten.
- **NOSE AND GUNS = SIMPLE** (Standard): VWPLAN (gmath.c) setzt Haube und vier Kanonen als JSRL auf
  VJSTBM/VJSTTL/TR/BL/BR, verschoben mit dem Fadenkreuz (+-5,5 bzw. +-4 Raster); 25 + 4 x 39..44 = 191 Striche,
  11000 Zyklen. SIMPLE haelt je Routine eine feste Maske ueber den Strichindex (plane_keep in render.c; die
  rechten Routinen sind Spiegel mit gleicher Reihenfolge): Haube 0-8 und 17-23, obere Kanonen 0, 6, 14-27,
  34-37, untere 0, 5, 17-29, 37-41 = 96 Striche, rund 6000 Zyklen (viele Spruenge). Geometrie mit
  Scratchpad-Skripten gun.py/gunpic.py aus dem Vektor-ROM gezeichnet (shots/v3/guns*.png).
- Menue SCREEN auf SIZE X/Y, POSITION X/Y, HUD X/Y, DEFAULTS gekuerzt ("viel zu ueberladen, doppelte Optionen").

## Fuenfter Durchgang (2026-10-15): Texte, Geschuetze, Anleitung, Logo und Lauftext

- Meldungen im Flug, gemessen mit SW_MESSDUMP (Texte) und Tag-Dumps je Phase: Weltraum 4C SHOOT FIREBALLS, 4D
  SHOOT TIE FIGHTERS; Graben 4C, 4F USE THE FORCE, 4E AVOID CATWALKS, 0E SHIELD GONE; Oberflaeche 40 POINTS NEXT
  TOWER, 41 TOWERS, am Ende 42 CLEARED ALL LASER TOWERS, 43 50,000 FOR SHOOTING ALL TOWERS. Einstellung `hints`
  (HINT TEXTS) blendet 4C/4D/4E/4F/40/41 aus (bis 110 Striche je Zeile), die Wellenend-Meldungen bleiben.
- Geschuetze (PANEL 4/5, TDSWGA, 16 Punkte, 25 Kanten, SW_MODELDUMP=12): die Kanten 16-24 sind der Lauf (16..64
  Modelleinheiten), der Koerper 128..512. Ein fester Kantenindex ist unsicher (mehrere Geschuetze je Tag, bjbclp
  laesst Kanten aus), darum nach Bildschirmlaenge: TURRET_MIN 8 Einheiten (Paneele 3). Details erscheinen erst nah.
- Anleitung, dritter Anlauf (zwei Seiten zu zwei Punkten, dann stehende Seiten 1-3 / 4-5 mit 963 Strichen und
  22 Bildern/s: "flimmert immer noch"; Besitzer: "scrollen wie den Logo-Text, oben ausblenden"): derselbe
  Lauftext wie der Titeltext (crawl_setup/crawl_draw, eine Zeilenliste s_cl je Phase): Titel, Leerzeile, die
  fuenf Punkte mit Leerzeilen dazwischen, Schildzahl ("6".."9", FLZ+1..FLZ+4, welche in der Liste steht) in der
  Luecke von Zeile 3 (line_text); Zeit aus PH_TIM (200h abwaerts, gemessen 32,4 s je Phase, INS_RATE_Q8 4045),
  u = 200h - PH_TIM. 18,5k im Mittel, Max 27,6k. Die Zeilen des Spiels (FLI..FLZ+4) und PULL TRIGGER sind aus.
- Logo im Titel-Lauftext (Besitzer: "Logo und Schrift im gleichen Tempo nach oben; erst schneller und dann der
  Text hinterher ist nicht gut"): das Logo ist das erste Element des Lauftexts. Beim Alarm (TSPMAL) steht es
  an der Stelle einer Zeile bei LOGO_Q0 57/256 des Fensters (seine Mitte liegt gemessen 46 Einheiten unter der
  Bildmitte); danach q = LOGO_Q0 + u/win, Hoehe crawl_y(q) - crawl_y(LOGO_Q0) relativ zu seiner Lage, Groesse
  crawl_f(q)/crawl_f(LOGO_Q0) um seinen Anker (sb_map), Ausblenden ab q > 150 wie eine Zeile, weg ab 256. Der
  Text wartet LOGO_LEAD 55/256 des Fensters (gut eine Sekunde), bis seine erste Zeile unten einlaeuft: mit 38
  Vorsprung (erster Versuch) holte sie das Logo sofort ein (Halbhoehe 60 Einheiten, die Perspektive drueckt oben
  zusammen). Ab LOGO_FRONT_Q 150 nur die Vorderkanten (zz 7: 103 von 544 Strichen, 5k statt 25k), sonst passte
  der Text nicht daneben (Rechnung: Budget 30k, halbe Zeile 3,5k). 20-29k im Lauf.
- Seite aus der Liste (page_scan): laeuft die aktuelle Liste ab Adresse 0 (JMPL in den Puffer, bis HALT, JSRL
  nicht hinein) und sammelt die Abschnitte: BANNER/SPMESS = Titelseite, HISCORE (< 3FE) = Tabelle, ALPHABET =
  Eingabe, MESS FLI..FLZ+4 = Anleitung (dazu die Schildzahl), MESS SCR..SCZ = Scoring. phase_banner/ins/
  entry/hiscore/attract fragen nur noch diese Bits. Nicht ueber vgtag[] als Ganzes: Tags hinter dem Ende
  kuerzerer Listen bleiben stehen (das hatte ins_scan uebersehen). Dazu die Phase der Liste (s_phase) statt der
  RAM-Phase: eine neue Liste (m->frames) stammt aus der Phase, die beim vorigen Bild galt; nur noch fuer s_fit.
  Gemessen: nach Startdruck im Lauftext blieben die Striche bei 320 statt 421 (Sterne, Punkte) fuer zehn Bilder.
- Initialeneingabe, zweiter Anlauf: ALPHABET und SITE werden in sb_map mit dem festen Anker (0, ENTRY_CY) und
  der Formabbildung (nicht gross) abgebildet, die Entry-Transformation schiebt diesen Punkt in die Bildmitte und
  skaliert um ENTRY_P; die Zeile des Spielers um ihre Mitte (ENTRY_ROW). Das Fadenkreuz: seine Mitte (Umgrenzung
  des SITE-Tags, gleich transformiert) wird in den Rahmen minus ENTRY_EDGE geklemmt, der Versatz auf den Strich.
  Simulator-Test: SW_FORCERAM=6500,0x485C,0x99 mit dem Spielskript, Phase 10 ab Bild 7382; Skriptpuffer am PC
  jetzt 16 KB (das Spielskript hat 8000 Zeichen, angehaengte Eingaben waren vorher abgeschnitten).
- TRENCH WIDTH: vx_pic.trench_w (Promille, 0 = 1000), in sb_map fuer die Linienklasse TRENCH/PANEL x um off_x
  gestreckt; die Catwalk-Huellen folgen (sie entstehen nach der Abbildung). Objekte im Graben bleiben.
- BRIGHTNESS: bright_of skaliert i (0..255) mit bright/128; bei 96 ist ein normaler Strich (lum 80h, i 128) 96
  und ein Feuerball 1,5x = 144 -> 127: kaum heller. Standard jetzt 72 (normal 72, Feuerball 2x = 127); cfgver 5
  stellt Dateien mit 96 um.
- Trefferzone (Besitzer: "ein bisschen groesser, aber nicht viel"): sw_machine.hit_fudge (0 = Automat), in
  shipview.c zum Fadenkreuzradius 10 der Schiffe und in ground.c zu dem der Bunker und Tuerme addiert;
  SW_HIT_FUDGE 6 bei HIT BOX = WIDER (GAME, Standard). Markiert "(Vectrex port: plus hit_fudge)"; die einzige
  Aenderung am Spielzustand gegenueber dem Automaten.
- Lauftext: Zeilen ueber 16 Zeichen am Leerzeichen nahe der Mitte geteilt (crawl_lines, bis 16 Halbzeilen),
  Fenster 6,4 Halbzeilen (CRAWL_WIN 640): doppelt so grosse Schrift bei gleichen Strichen (23k im Mittel).
- **Kommentare im Quelltext auf Englisch** (Vorgabe des Besitzers 2026-10-15), per Skript geprueft, dass sich
  dabei nur Kommentare aenderten (Code ohne Kommentare gehasht, vorher/nachher gleich; Ausnahme die fuenf
  Dateien des Layouts). Doku und Commits bleiben Deutsch.

## Sechster Durchgang (2026-10-26): Nutzer-Feedback

- **DEPTH SHADING in Stufen** 0..4 (OFF/LOW/MEDIUM/HIGH/FULL): depth_mix mischt jeden Faktor der Tiefenstufen
  linear Richtung 256 (256 - (256 - f) * depth / 4). Kosten gleich FULL. cfgver 7: `depth 1` wird 4.
- **Initialeneingabe, dritter Anlauf** (render.c, Kopf von s_entry): ALPHABET-Positionen in sb_map um die
  Zielmitte entlang arcade-y mit s_entry_ky gestreckt (ENTRY_KY_V 416, ENTRY_KY_H 352), die Glyphen in ihren
  Deltas um 256/ky ausgeglichen (sdy * ENTRY_G / ky); das Fadenkreuz wird als Ganzes mit seiner gestreckten
  Mitte verschoben, nicht selbst gestreckt. Die Zeile des Spielers: Nummer aus UPDFLG ((UPDFLG - INITLS) / 3), Anker aus der Vereinigung ihrer
  drei Tags (row_anchor). Gewaehlter Buchstabe (Farbe 7 im ALPHABET) Helligkeit x 2 bis 127. RF1 und HSZ
  entfallen. Tabelle: s_row_slot[] je Zeile (Plaetze 0..ENTRY_TOP-1 und die des Spielers, in halben
  Zeilenabstaenden), entry_rows_plan in sb_flush misst den Abstand der Zeilen 0 und 1 und die gemeinsame
  x-Mitte; jede Zeile um ihre y-Mitte und diese x-Mitte mit ENTRY_ROW skaliert und in ihren Platz im Block
  gesetzt (Abstand x ENTRY_ROW x ENTRY_ROW_GAP/256). Die Verschiebung nach unten (s_entry_dy) ist wieder raus.
  Deckung geprueft mit festen Stellungen (entry_steer 0): Fadenkreuz ueber Z bzw. N waehlt Z bzw. N.
- **INITIALS SIGHT = STEER** (input.c steer_axis): in den Phasen 0F/10 mit UPDFLG gueltig (main.c in_entry)
  wird der normierte Ausschlag (-1024..1024) ueber STEER_DEAD 96 zu einem Tempo (linear 192/1024 plus
  Quadrat / 2500, in 1/16), integriert und begrenzt; jede Eingabe beginnt in der Mitte. Nur das, was das Spiel
  als Joch liest, aendert sich; der Kern bleibt bit-genau.
- **Nachtrag (2026-10-26, Vorgaben des Besitzers):** INITIALS SIGHT Standard wieder CENTERS (entry_steer 0,
  cfgver 8). Gewaehlter Buchstabe: alpha_hl_target sucht beim Oeffnen des ALPHABET-Tags im Display-Puffer die
  JSRLs auf Tiefe 0 (A..Z, Unterstrich, RUB, END, bei Wahl eines Buchstabens die weisse Kopie: 34) und merkt
  sich das Ziel der letzten; die rote Kopie mit demselben Ziel unter den ersten 27 wird nicht gezeichnet
  (s_alpha_skip), alle nicht weissen Striche im ALPHABET mit ENTRY_DIM. SCREEN: BEAM CALIBRATION ruft
  vx_beam_wizard (plat.c: uvm2_config_wizard; Host: leer), danach vx_input_hold; trench_pattern zeichnet fuenf
  offene Querschnitte (Waende, Boden) um VANISH_Y mit den Laengslinien, x um off_x mit trench_w gestreckt.
- BEAM CALIBRATION mit Referenz: menu.c beam_pattern (Linie oben, Linie links, vier Zeilen vx_text in
  Geraeteeinheiten in der oberen Haelfte, weil die Feldliste des Wizards unten steht); vx_beam_wizard(figure)
  ruft uvm2_config_wizard_with(figure). Der Wizard zeichnet bei ZERO und bei ASPECT/WIN X/WIN Y immer seine
  eigenen Bilder, die Figur des Spiels nur bei den anderen Feldern (oder AUTO).

## Browser-Fassung (2026-11-05)

- `host/host_wasm.c`: v_directDraw32 -> Module.sw.line (JS), v_WaitRecal -> present + emscripten_sleep (Asyncify;
  main.c behaelt seine Schleife, wie im sdk_host.c des Kits), v_readButtons/v_readJoystick1Analog -> Module.sw.*,
  Ton ueber sw_host_audio_* (host_plat.c vx_audio_*) in einen Float32-Ring der Seite, Web Audio (32 kHz,
  lineares Resampling, wenn der Kontext anders laeuft). vectrexinit setzt SW_SD=/sdcard, host_plat.c liest wie am PC
  ueber stdio (MEMFS). Die Kostenschaetzung (vx_list_cycles) wie host_sdl.c.
- Seite `host/wasm/index.html`: Canvas 720x900, Ausschnitt +-18000 x +-22500 wie der PC-Simulator; Tasten mit
  Schnappschuss je Bild (ein Tipp unter 20 ms zaehlt einmal); Gamepad standard mapping (A B X Y = 1-4, Start = 3+4,
  Trigger = 1/4); localStorage: sw.rom (Base64 des Zips, nur im Browser des Nutzers), sw.cfg, sw.nv (alle 25 Bilder
  verglichen und gesichert, beim Laden nach /sdcard/config/ zurueck).
- Makefile `wasm`: emcc als Python des emsdk auf emcc.py mit EM_CONFIG (mingw32-make und Git-Bash-Rezepte einigen
  sich nicht auf eine PATH-Form); -sASYNCIFY, 1 MB Stack, 64 MB Speicher wachsend, MODULARIZE createStarWars,
  INVOKE_RUN=0 (die Seite ruft callMain, wenn das ROM im Dateisystem liegt).
