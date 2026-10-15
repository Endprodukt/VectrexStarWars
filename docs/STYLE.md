# Stil und Konventionen

- Kommentare im Quelltext: IMMER Englisch (Vorgabe 2026-10-15), auch die Marker "(Vectrex port: ...)" im
  Spielkern. Doku und Commits: Deutsch (ASCII-Umschreibung ae/oe/ue/ss).
  Sichtbare Texte im Spiel: Englisch, in Grossbuchstaben (die Schrift des Automaten kennt nur diese).
- Der Spielkern `game/src/sw/` bleibt so nah am Pi-Port und an der Quelle von 1983 wie moeglich. Jede Aenderung
  daran traegt den Vermerk "(Vectrex-Port: ...)" und darf den Spielzustand nicht veraendern.
- Konstanten mit Herkunft: gemessen (womit, wann) oder abgeleitet (woraus). Messwerte stehen in docs/DESIGN.md.
- Ganzzahlig, keine Gleitkommazahlen (soft-float auf der UVMC2). Grosse Puffer `static` (4 KB Stack).
- Was fehlschlagen kann, zaehlt mit (vx_rstats.list_full, vx_budget_dropped, vx_rc_misses).

## Darstellung

- Menue und Testbilder in der Schrift des Automaten (`vx_text`), Werte rechts in einer Spalte, die gewaehlte Zeile
  hell (120) mit Strich davor, andere gedimmt (55). Wenige Zeilen je Seite: jeder Textstrich kostet ~80 Zyklen.
- Helligkeit: eine normale Linie des Automaten (Intensitaet 128) = Einstellung BRIGHTNESS (Standard 96).
