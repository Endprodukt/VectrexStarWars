# Style and conventions

- Source comments: ALWAYS English (requirement 2026-10-15), including the markers "(Vectrex port: ...)" in the
  game core. Documentation and commit messages: English as well (requirement 2026-12-06; before that German).
  Visible texts in the game: English, in capital letters (the arcade machine's font only has those).
- The game core `game/src/sw/` stays as close as possible to the Pi port and to the 1983 source. Every change
  to it carries the note "(Vectrex port: ...)" and must not change the game state.
- Constants with their origin: measured (with what, when) or derived (from what). Measurements are in docs/DESIGN.md.
- Integer only, no floating point (soft-float on the UVMC2). Large buffers `static` (4 KB stack).
- Whatever can fail is counted (vx_rstats.list_full, vx_budget_dropped, vx_rc_misses).

## Presentation

- Menu and test pictures in the arcade machine's font (`vx_text`), values on the right in one column, the selected
  row bright (120) with a bar in front, the others dimmed (55). Few rows per page: every text stroke costs ~80 cycles.
- Brightness: a normal line of the arcade machine (intensity 128) = setting BRIGHTNESS (default 96).
