# Stand

Stand: 2026-10-15 (vierter Durchgang: VERTICAL auf dem ganzen Schirm, Code auf Englisch kommentiert; 150 MHz
reichen am Geraet).
Architektur und Messwerte: [DESIGN.md](DESIGN.md), weitermachen: [RESUME.md](RESUME.md).

## Was laeuft

- Das ganze Spiel aus dem C-Port, Free Play, ROMs aus `roms/starwars.zip` per CRC.
- Ton: Soundplatine in C (Soundprogramm, vier POKEYs, TMS5220) ueber die Audio-Buchse der UVMC2 (32 kHz).
- Eigener AVG-Renderer mit **Strichpuffer**: alle Striche eines Bildes werden gesammelt, die Catwalks des
  Grabens verdecken, was hinter ihnen liegt (SOLID BARRIERS); ausgegeben wird in der Reihenfolge des Spiels.
  **Eine Sortierung der Zuege (gierig im Gitter, -15 % Zyklen am PC) war auf der Konsole "komplett wobbly"
  (Besitzer, 2026-10-14) und ist wieder raus**: die Reihenfolge bestimmt den Strahlweg, und eine, die sich
  mit jeder Bewegung aendert, verschiebt die Linien von Bild zu Bild. Das Kit warnt davor (Invariante 4).
- **Bildgroesse aus dem kalibrierten Fenster der Konsole** (2026-10-15): SIZE X/Y stehen auf 0 = "das Fenster, das
  das Kit fuer diese Konsole kennt" (uvm2.cfg WIN X / WIN Y / ASPECT, Wizard mit Knoepfen 2+3 beim Start;
  solange das Kit nicht kalibriert ist (15500 quadratisch) feste 14500 x 17500), minus 1/32 Rand. So liegt das
  ganze Spielfeld samt Fadenkreuz auf dem Glas
  (am Automaten verlaesst das Fadenkreuz nie das Bild). **Am Geraet also einmal den Wizard des Kits laufen lassen
  und WIN X / WIN Y auf den Rand des Glases setzen**; danach passt jedes Spiel. SIZE X/Y im Menue SCREEN
  ueberschreiben das bei Bedarf; DEFAULTS setzt zurueck auf das Fenster.
- Nase und Kanonen sind in allen Profilen an: "Schnauze genau so raus wie die Fluegel" war eine Beschwerde ueber
  das abgeschnittene Bild, keine Anweisung (Missverstaendnis 2026-10-14, bereinigt 2026-10-15). Die vollen
  ROM-Routinen kosten 191 Striche (11000 Zyklen, ein Drittel des Bildes); BALANCED/SMOOTH nehmen **NOSE AND GUNS =
  SIMPLE** (Aussenkontur, Lauf, zwei Fluegelkanten: 96 Striche, rund 6000 Zyklen). Weltraum damit 28k, Graben 34k
  im Mittel (ohne Kanonen 22k / 27k); ON ist waehlbar.
- **Spielobjekte auf die Hoehe skaliert** (2026-10-15, "mit den einzelnen Objekten an den 3:4-Schirm anpassen"):
  Schiffe, Schuesse, Fadenkreuz, Nase/Kanonen, Todesstern im Anflug und Explosion, Truemmer sind um ihren Anker
  ky/ky0-mal groesser als auf einem 4:3-Bild gleicher Breite (bei 14500 x 17500: 1,6-fach); Text, Logo und
  Anzeigen bleiben auf die Breite skaliert. Was ueber den Rahmen reicht, wird dort beschnitten (clip_dev).
- Menue SCREEN entruempelt: nur SIZE X/Y, POSITION X/Y, HUD X/Y, DEFAULTS (VISIBLE WIDTH und HUD-Massstab
  bleiben in der Datei, ohne Zeile).
- **Fuenfter Durchgang (2026-10-15, nach dem Test mit richtiger Datei):**
  - HINT TEXTS (GRAPHICS, in BALANCED/SMOOTH aus): SHOOT FIREBALLS, SHOOT TIE FIGHTERS, AVOID CATWALKS, USE THE
    FORCE und der Turmzaehler ueber der Oberflaeche (POINTS NEXT TOWER / TOWERS) entfallen; CLEARED ALL LASER
    TOWERS, der Bonus und alles, was einmal am Wellenende steht, bleibt.
  - Geschuetze im Graben (PANEL 4/5) einfacher: Striche unter 8 Einheiten weg (die 9 Detailkanten des Modells),
    bis das Geschuetz nah ist. Graben Welle 1 damit 30k im Mittel (war 34k).
  - Anleitung als LAUFTEXT wie der Titeltext (stehende Seiten mit drei Punkten flimmerten mit 22 Bildern/s):
    Titel, fuenf Punkte mit Leerzeile, Schildzahl in Zeile 3, als halbe Zeilen durch dasselbe perspektivische
    Fenster, Zeit aus PH_TIM der Phase (32 s). 18,5k im Mittel, Max 27,6k, nie ueber dem Budget.
  - Titeltext in halben Zeilen (am Leerzeichen nahe der Mitte geteilt), doppelt so grosse Schrift (23k im
    Mittel). Das Logo ist das erste Element des Lauftexts: es steht beim Start ein Stueck vor der ersten Zeile
    und bewegt sich von da an genau wie eine Zeile an dieser Stelle (gleiches Tempo, perspektivisch kleiner,
    oben ausgeblendet, dann weg); ab einem Viertel des Fensters nur noch seine Vorderkanten (103 statt 544
    Striche), damit der Text daneben ins Budget passt (Spitze 36k fuer wenige Bilder).
  - Trefferzone der Gegner etwas groesser (GAME, HIT BOX = WIDER, Standard): im Spielkern (shipview.c, ground.c)
    der Fadenkreuzradius 10 plus 6 Einheiten bei Schiffen, Bunkern und Tuermen; ARCADE waehlbar. Das ist die
    einzige Abweichung vom bit-genauen Kern (Vorgabe des Besitzers 2026-10-15).
  - Auf der Oberflaeche auch "50,000 FOR SHOOTING ALL TOWERS" weg (HINT TEXTS aus); CLEARED ALL LASER TOWERS
    bleibt.
  - Seitenerkennung aus der Liste (page_scan): die Attract-Regeln (Sterne, Punkte, Copyright, Anleitung, Eingabe)
    haengen an den Tags der gezeigten Liste, nicht mehr an der RAM-Phase. Vorher blitzte nach dem Startdruck und
    beim Verlassen der Initialeneingabe die alte Seite einmal ungekuerzt auf (die Phasen SG1/SDS zeichnen sie noch
    einmal, unter neuer Phase).
  - Initialeneingabe: Rahmen und Fadenkreuz mit EINEM festen Anker (Rahmenmitte des Automaten, -66 Einheiten)
    und gleichem Massstab; das Fadenkreuz stand sonst weit unter seinem Buchstaben (eigener Anker, grosser
    Massstab), und der Rahmen sprang, wenn der gewaehlte Buchstabe groesser gezeichnet wurde ("Sprung beim O").
    Das Fadenkreuz wird am Bildrand festgehalten (es reicht 1,4-mal so weit wie der Rahmen).
  - TRENCH WIDTH (SCREEN, je Bildlage; HORIZONTAL 1150, VERTICAL 1000): nur Grabenlinien, Paneele, Catwalks und
    Geschuetze quer um die Bildmitte gestreckt, sonst nichts.
  - BRIGHTNESS Standard 72 statt 96 (alte Dateien mit 96 werden umgestellt, cfgver 5): mit 96 war ein normaler
    Strich schon fast am Maximum 127, die Feuerbaelle konnten nicht heller sein ("der Schuss sieht nicht heller
    aus"). Feuerbaelle jetzt doppelt so hell wie der Rest (bis 127).
- Bildlage **VERTICAL auf dem ganzen Schirm** (2026-10-15, "als haetten wir 1983 fuer die Vectrex portiert"):
  die Positionen fuellen die hohe Roehre (das Fenster der Konsole), jedes Objekt (Schiff, Fadenkreuz, Schuss, Textzeile,
  Logo) behaelt um seinen Anker die Proportionen des Automaten; Linien ueber das Bild (Graben, Sterne, Laser,
  Paneele) gehen mit den Positionen. Nichts wird abgeschnitten, das Fadenkreuz ueber einem Gegner bleibt
  darueber, die Laser beginnen an den Kanonenspitzen. Dafuer bildet der Strichpuffer erst am Bildende ab
  (render.c, Kopf). HORIZONTAL: das reine 4:3-Bild, gedreht, entlang der langen Achse des Fensters. Alte
  Einstellungsdateien (cfgver < 4) werden beim Laden auf die neuen Werte gesetzt.
- **Browser-Fassung (WebAssembly, 2026-11-05)**: dieselben Quellen mit `host/host_wasm.c` (der Vertrag des Kits mit
  Emscripten, Asyncify in v_WaitRecal) und `host/host_plat.c`; die Seite `host/wasm/index.html` ist Roehre (Canvas
  mit Phosphor), Knueppel (Tastatur wie der PC-Simulator, Gamepad), Ton (32 kHz ueber Web Audio, Start erst nach
  Klick oder Taste, wie Browser es verlangen) und SD-Karte (ROM-Zip und config/ im localStorage, einmal waehlen).
  Geprueft im eingebauten Browser: 50,0 Bilder/s, Menue, Spielstart, Speichern und Wiederherstellen der
  Einstellungen. 404 KB .wasm. Tastendruecke kuerzer als ein Bild werden festgehalten (Schnappschuss je Bild).
- Kommentare im Quelltext sind Englisch (Vorgabe 2026-10-15); Doku und Commits Deutsch.
- Schild als **Striche** (SHIELD = BARS, Standard): je Schild ein senkrechter Strich oben in der Mitte.
- Profile ARCADE / BALANCED (Standard) / SMOOTH / CUSTOM; einzeln: Sterne, Nase+Kanonen, Schild als Zahl,
  Attract kurz, Graben einfach (Innenleben ferner Paneele weg), Catwalks massiv, Budget, Helligkeit, Hz, Tempo.
- Attract kurz: Highscores Titel + Tabelle, Banner ohne Anzeigen, Logo in einer Helligkeit, Lauftext neu (gut drei
  Zeilen, Perspektive, Blenden), Anleitung auf drei Seiten zu zwei Punkten, jeder achte Stern; keine Muenzen,
  keine Testpunkte in den Ecken.
- Explosion des Todessterns auf hoechstens 8 Kreise je Bild (statt bis 63).
- **Tiefe durch Helligkeit** (DEPTH SHADING): Objekte in drei Stufen nach ihrer Groesse auf dem Schirm im
  vorigen Bild (nah = hell), die langen Grabenlinien in drei Stuecken zum Fluchtpunkt hin dunkler, Sterne
  gedimmt; die Catwalks stuft das Spiel selbst ab. Kostet rund 10 % (Z-Wechsel, geteilte Linien).
  Staerke in fuenf Stufen OFF/LOW/MEDIUM/HIGH/FULL (Nutzerwunsch 2026-10-26: auf dunklen Roehren waren die
  Tuerme in Welle 2 kaum zu sehen); die Zwischenstufen mischen die Abdunklung linear Richtung voll hell, FULL
  ist das alte ON (cfgver 7 migriert `depth 1` nach 4).
- Farbe 0 (schwarz am Automaten) ist unsichtbar: zerstoerte Bunker und Turmspitzen verschwinden.
- Feuerbaelle der Gegner: jeder zweite Strich, anderthalbmal so hell, nie gedimmt. Punkte (Sterne, Muster auf
  dem Todesstern) als Striche von 64 Einheiten, damit sie auf der Roehre sicher leuchten; auf dem Todesstern
  nur jeder zweite. Das Budget laesst keine Sterne mehr weg (sie blinkten sonst), nur noch Truemmer;
  BALANCED hat ein Viertel der Sterne.
- Initialeneingabe neu gesetzt (ATTRACT SHORT): der Buchstabenrahmen (1,4-fach, Buchstaben 1,9-fach), darin
  die ersten drei Plaetze und die Zeile des Spielers als Block (1,5-fach) und das Fadenkreuz; alle Meldungen und
  die uebrigen Zeilen fallen weg. **Dritter Anlauf (2026-10-26, Nutzer-Feedback: "cluttered and hard to select the
  letters", "some text fades in and out")**:
  - Rahmen entlang der kurzen Seite (A-I, V-Z) gestreckt (VERTICAL 1,63, HORIZONTAL 1,38), die Buchstaben selbst
    nicht; vorher beruehrten sie sich. Rahmen, Zeile und Fadenkreuz ein Stueck weg von der Ueberschrift.
  - Alle Buchstaben gedimmt (ENTRY_DIM 150/256), der gewaehlte (am Automaten weiss statt rot) normal hell und
    nur EINMAL gezeichnet: die rote Kopie darunter faellt weg, doppelt gezeichnet sah er doppelt aus
    (Vorgabe des Besitzers 2026-10-26, ersetzt "doppelt so hell" vom selben Tag).
  - Plaetze 1-3 und die eigene Zeile (Vorgabe des Besitzers: "mindestens 3 Highscores und unsere Eingabe"):
    als Block mittig im Rahmen, die eigene Zeile ab Platz 5 mit anderthalbfachem Abstand darunter. Dafuer faellt
    auch SHOOT YOUR INITIALS weg (mit Ueberschrift bis 35k in HORIZONTAL); Rahmen wieder mittig.
  - Zeile des Spielers um ihre gemeinsame Mitte vergroessert (Nummer, Initialen, Punktzahl liefen ineinander)
    und per Nummer statt Farbe erkannt: die aktuelle Initiale blinkt nicht mehr ganz an und aus.
  - INITIALS SIGHT (CONTROLS): Standard CENTERS wie am Automaten (Knueppel stellt das Fadenkreuz, losgelassen
    zentriert es sich; Vorgabe des Besitzers 2026-10-26); STAYS: der Ausschlag ist ein Tempo, losgelassen bleibt
    es stehen. cfgver 8 setzt alte Dateien auf CENTERS.
  - PRINCESS LEIA'S REBEL FORCE faellt weg (HORIZONTAL lag mit dem breiteren Rahmen knapp ueber 30k).
  - Kosten mit vier Zeilen: 23,8-26,7k (VERTICAL), 26,0-29,3k (HORIZONTAL) im Mittel; nur die drei
    Uebergangsbilder darueber. Vorher (nur eigene Zeile, zwei Ueberschriften) 26,5k / 29,9k. Graben: Striche unter 3 Einheiten an Paneelen weg (war 2).
- SCREEN: **BEAM CALIBRATION** oeffnet den Kalibrier-Wizard des Kits (uvm2_config_wizard; ZERO stellt
  schiefen Text gerade, TAIL schliesst Formen, SCALE Groesse; speichert config/uvm2.cfg fuer alle Spiele, Knopf 4
  zurueck). Vorher nur mit 2+3 beim Start erreichbar (Nutzer-Feedback 2026-10-26). Die Zeile zeigt eine
  Referenz (Vorgabe des Besitzers): lange gerade Linie oben und links, darunter vier Zeilen in der Spielschrift,
  wie das Spiel sie zeichnet; Hinweis "ROWS PARALLEL TO THE TOP LINE / IF NOT: BUTTON 1, ADJUST ZERO". Dasselbe
  Bild bekommt der Wizard als Figur des Spiels (uvm2_config_wizard_with) fuer TAIL/SCALE/BRIGHT; bei ZERO zeigt
  er seine eigene Textprobe mit Referenzlinien in der SDK-Schrift. **TRENCH WIDTH** zeigt statt
  des Kreises einen Graben (Querschnitte zum Fluchtpunkt), gestreckt wie im Spiel.
- RELEARN STICK ist ein Durchgang von 3 s mit Anzeige (Knueppel in alle Richtungen, dann loslassen), die
  Seite CONTROLS zeigt Mitte und Reichweite.
- Knueppel selbstkalibrierend, INVERT Y unter CONTROLS; Menue Knopf 1 im Attract / Knoepfe 3+4.
- SD-Karte = Ordner `sdcard/` (der eine Ort): `Star Wars.um2` (150 MHz) und `Star Wars 300.um2`, roms/, config/.
  Image 502 KB von 520 (2026-10-26); Kommandoliste 12288.

## Messwerte (host_cost.c, BALANCED, VERTICAL; 30000 Zyklen = 50 Hz)

| Seite / Phase | Mittel | Max | ueber 50 Hz |
|---|---|---|---|
| Logo (06) | 20k | 26k | 0 |
| Lauftext (06) | 13-30k | 33k | 5 % |
| Anleitung (08, als Lauftext) | 18,5k | 28k | 0 |
| Highscores (0C), Auswahl (0E) | 39-42k | 44k | immer (~36 Bilder/s) |
| Weltraum (20) | 27k (22k ohne Kanonen) | 42k | 40 % |
| Oberflaeche (26) | 27k (21k) | 42k | 14 % |
| Graben Welle 1 (30) | 30k (27k) | 44k | 49 % |
| Initialen (0F/10), 3 oder 4 Zeilen | 23,8-26,7k (HORIZONTAL bis 29,3k) | 34k (nur Uebergang) | 3 Bilder |

## Bekannte Grenzen und offene Fragen

- Am Geraet noch offen: der Klang an der Buchse, ob
  die Catwalk-Verdeckung und die drei Helligkeitsstufen auf der Roehre so wirken wie im Simulator
  (Verhaeltnis 1,5: 256/168/112; die ferne Stufe bei BRIGHTNESS 96 ist 42).
- 300 MHz: im Kit "auf einer Konsole erprobt, freiwillig"; der Kern laeuft dann mit 1,30 V, ausserhalb der
  Spezifikation des RP2350 (150 MHz), mehr Waerme und Strom aus dem Modulschacht. Nur nehmen, wenn 150 nicht
  reichen.
- Ton nur ueber die Buchse, nicht ueber den Vectrex-Lautsprecher.
- Volle Textseiten (Highscores, Auswahl des Todessterns) laufen mit ~36 statt 50 Bildern/s.
- Graben mit Catwalks (ab Welle 4) liegt im Mittel am Budget; moeglich: Catwalks selbst vereinfachen,
  Paneele nur nah zeichnen.
- Zerstoerung der Bunker (Farbe 0) nur im Code geprueft, nicht gespielt.
- Ob die Punkte (64 Einheiten) auf der Roehre jetzt stehen, ist am Geraet zu pruefen; wenn nicht, DOT_LEN
  in render.c erhoehen.
- Keine Zwischenbilder.
- Browser: Ton ueber ScriptProcessorNode (veraltet, laeuft ueberall; AudioWorklet waere der Ersatz), 80 ms Vorlauf;
  ob der Ton im Browser kratzt, ist nicht gehoert (kein Lautsprecher im Test). Asyncify kostet Rechenzeit, am PC
  trotzdem 50 Bilder/s. Nur ueber HTTP (file:// laedt kein .wasm). Bildlage HORIZONTAL dreht wie am PC im Hochformat.
- Ungeklaert: Nachricht "84" des Besitzers.
- Nutzer-Feedback 2026-10-26, noch offen: Ton "at times scratchy" (nicht nachgestellt; Takt der Soundplatine
  unter Last pruefen, sound_wait/Audio-Puffer in main.c). Text gerade stellen: SCREEN, BEAM CALIBRATION, dort
  ZERO (Kit docs/12); ob das auf den driftenden Konsolen des Nutzers reicht, ist offen (neg_rate_x/y gibt es
  nur in der Datei).
- Initialeneingabe (Tabelle, Dimmung, CENTERS/STAYS), Grabenvorschau und der Wizard aus dem Menue am Geraet
  noch nicht gespielt; der Wizard laeuft im Simulator nicht (Stub).

## Aufgaben

1. Am Geraet: Bildrate (HUD F), Catwalks, Bunker, Explosion, Ton, Initialeneingabe (STEER), DEPTH-Stufen.
1a. Kratzender Ton (Nutzer-Feedback 2026-10-26) nachstellen.
2. Graben weiter: Catwalk-Modell einfacher, Paneele nach Entfernung.
3. Ton ueber den Vectrex-Lautsprecher (uvm2_smp) als Einstellung.
4. Zwischenbilder (optional).
