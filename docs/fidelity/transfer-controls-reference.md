# Copy dialog controls — measured Windows reference (2026-11-13)

Evidence (outside Git, on the developer's machine):
`.state/fidelity/reference/phase2/controls-20261113T235224Z/` (manifest with
the sha256 of 504 artifacts; `input_events.json` with the 18 input events;
473 PNG frames) and the calibration `calib-20261113T225654Z/`. Operator scripts
are on a local branch of the developer's machine that is not part of the
published history.

Environment: Windows VM (build 26300 reported), pt-BR, 1440×900, 96 DPI, dark
theme, copy of a task-owned 3 GiB file, ~245 MiB/s. Input sent through
Windows-MCP (SendInput), not through the QEMU keyboard. The latencies below are
**upper bounds** (they include ~0.6 s of the MCP call).

## Dialog identity
- Class `OperationStatusWindow`, hosted by the **shell** Explorer (no
  `/factory`), never by the process of the open folder. The HWND is permanent
  and stays hidden between operations (the title can go stale).
- During the copy the window title is the progress: `NN% concluído` (NN%
  complete), `Pausado - NN% concluído` (Paused - NN% complete),
  `Cancelando - NN% concluído` (Canceling - NN% complete).
- Visible size (DWM): collapsed 449×165; expanded 449×287. `GetWindowRect` is
  larger by 7/0/7/7 px (L/T/R/B).

## Observed states
| Action | Observed |
|---|---|
| In progress | light-blue bar, ⏸ glyph to the left of the ✕; body "Copiando 1 item de src para dst1" (Copying 1 item from src to dst1) |
| Pause (click on ⏸) | title `Pausado - 32% concluído`, yellow bar, ▶ glyph; percentage stalled for 45.6 s (copy B) and 15.4 s (C); ACK ≤ ~610 ms |
| More details (paused) | expands to 449×287: speed graph (yellow area when paused), `Nome`, `Tempo restante: Calculando…`, `Itens restantes: 1 (2,03 GB)`; the button becomes "Menos detalhes" (Fewer details) |
| Fewer details | back to the collapsed size |
| Resume (▶) | title `39% concluído`, blue bar, ⏸ glyph; ≤ ~427 ms; progress up to 100%; sha256 destination = source |
| Cancel (✕) while paused | title `Cancelando - 53% concluído`, dimmed ▶ glyph; **no confirmation dialog**; window disappears ~1.4 s later; the partial destination was removed by Explorer (empty folder) |

The pause/✕ controls do not change position on expansion (centers at about
(862,224) and (909,224) in screen coordinates in the measured window).

## Not verified
- Cancel without pausing; speed as text with the copy active and details
  expanded; dialog icon; why the percentage went from 50% to 53% between pause
  and cancel; behavior at the real update rate (captures ~5–8 fps); other
  Windows versions/themes.
- The color of the in-progress bar in this capture is light blue; the
  2026-10-31 reference described a green bar. The reason was not investigated.

## Known gaps in `ExplorerTransferDialog` (Linux), to be addressed
Not yet compared frame by frame. Points to check against the table: title
`Pausado - N% concluído` and `Cancelando - N% concluído`; yellow bar when
paused; inline pause button next to the ✕ with ⏸/▶ glyphs; speed graph and the
three detail lines; no confirmation on cancel; dimensions 449×165/449×287;
"Cancelando" without closing before the job ends.
