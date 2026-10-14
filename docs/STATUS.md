# Stand

Stand: 2026-10-14 (dritter Durchgang nach dem zweiten Test des Besitzers; 150 MHz reichen am Geraet).
Architektur und Messwerte: [DESIGN.md](DESIGN.md), weitermachen: [RESUME.md](RESUME.md).

## Was laeuft

- Das ganze Spiel aus dem C-Port, Free Play, ROMs aus `roms/starwars.zip` per CRC.
- Ton: Soundplatine in C (Soundprogramm, vier POKEYs, TMS5220) ueber die Audio-Buchse der UVMC2 (32 kHz).
- Eigener AVG-Renderer mit **Strichpuffer**: alle Striche eines Bildes werden gesammelt, die Catwalks des
  Grabens verdecken, was hinter ihnen liegt (SOLID BARRIERS), und die Zuege werden gierig nach dem naechsten
  Ende geordnet (Gitter; Vorbild Vectorblade): Textseiten -18 %, Graben -14 %, Weltraum -16 % Buszyklen.
- Bildlage VERTICAL (unverzerrt, Hoehe fuellt, quer beschnitten; Seiten passen ganz) / HORIZONTAL (gedreht).
- Profile ARCADE / BALANCED (Standard) / SMOOTH / CUSTOM; einzeln: Sterne, Nase+Kanonen, Schild als Zahl,
  Attract kurz, Graben einfach (Innenleben ferner Paneele weg), Catwalks massiv, Budget, Helligkeit, Hz, Tempo.
- Attract kurz: Highscores Titel + Tabelle, Banner ohne Anzeigen, Logo in einer Helligkeit, Lauftext neu (gut drei
  Zeilen, Perspektive, Blenden), Anleitung auf drei Seiten zu zwei Punkten, jeder achte Stern; keine Muenzen,
  keine Testpunkte in den Ecken.
- Explosion des Todessterns auf hoechstens 8 Kreise je Bild (statt bis 63).
- **Tiefe durch Helligkeit** (DEPTH SHADING): Objekte in drei Stufen nach ihrer Groesse auf dem Schirm im
  vorigen Bild (nah = hell), die langen Grabenlinien in drei Stuecken zum Fluchtpunkt hin dunkler, Sterne
  gedimmt; die Catwalks stuft das Spiel selbst ab. Kostet rund 10 % (Z-Wechsel, geteilte Linien).
- Farbe 0 (schwarz am Automaten) ist unsichtbar: zerstoerte Bunker und Turmspitzen verschwinden.
- Knueppel selbstkalibrierend, INVERT Y unter CONTROLS; Menue Knopf 1 im Attract / Knoepfe 3+4.
- SD-Karte: `Star Wars.um2` (150 MHz) und `Star Wars 300.um2`. Image 514 KB von rund 520; Kommandoliste 12288.

## Messwerte (host_cost.c, BALANCED, VERTICAL; 30000 Zyklen = 50 Hz)

| Seite / Phase | Mittel | Max | ueber 50 Hz |
|---|---|---|---|
| Logo (06) | 19,6k | 26k | 0 |
| Lauftext (06) | 13-28k | 33k | 4 % |
| Anleitung (08, zwei Punkte je Seite) | 19k | 47k | 29 % |
| Highscores (0C), Auswahl (0E) | 35k | 36k | immer (~42 Bilder/s) |
| Initialen (3A) | 29k | 33k | 32 % |
| Weltraum (20) | 20k | 33k | 2 % |
| Oberflaeche (26) | 22k | 35k | 3 % |
| Graben Welle 1 (30) | 23k | 40k | 9 % |
| Graben Welle 4 mit Catwalks (30) | 32k | 47k | 52 % |
| Initialen (3A) | 30k | 35k | 58 % |

## Bekannte Grenzen und offene Fragen

- Am Geraet noch offen: die Rechenzeit von sb_flush (Sortierung) auf Kern 0, der Klang an der Buchse, ob
  die Catwalk-Verdeckung und die drei Helligkeitsstufen auf der Roehre so wirken wie im Simulator
  (Verhaeltnis 1,5: 256/168/112; die ferne Stufe bei BRIGHTNESS 96 ist 42).
- 300 MHz: im Kit "auf einer Konsole erprobt, freiwillig"; der Kern laeuft dann mit 1,30 V, ausserhalb der
  Spezifikation des RP2350 (150 MHz), mehr Waerme und Strom aus dem Modulschacht. Nur nehmen, wenn 150 nicht
  reichen.
- Ton nur ueber die Buchse, nicht ueber den Vectrex-Lautsprecher.
- Volle Textseiten (Highscores, Auswahl des Todessterns, Initialen) laufen mit ~42 statt 50 Bildern/s.
- Graben mit Catwalks (ab Welle 4) liegt im Mittel am Budget; moeglich: Catwalks selbst vereinfachen,
  Paneele nur nah zeichnen.
- Zerstoerung der Bunker (Farbe 0) nur im Code geprueft, nicht gespielt.
- Keine Zwischenbilder.
- Ungeklaert: Nachricht "84" des Besitzers.

## Aufgaben

1. Am Geraet: Bildrate (HUD F), Catwalks, Bunker, Explosion, Ton.
2. Graben weiter: Catwalk-Modell einfacher, Paneele nach Entfernung.
3. Ton ueber den Vectrex-Lautsprecher (uvm2_smp) als Einstellung.
4. Zwischenbilder (optional).
