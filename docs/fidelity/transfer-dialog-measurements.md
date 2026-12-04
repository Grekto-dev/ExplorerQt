# Copy dialog measurements (Windows 11 pt-BR, dark theme, 96 DPI)

Source: frames from the round `controls-20261113T235224Z` (VM, 1440×900; artefacts
outside Git in `.state/fidelity/reference/phase2/`). Only numbers measured with PIL
appear here; no Microsoft pixel/resource was copied into the repository.
Coordinates are relative to the top-left corner of the window's visible (DWM)
rectangle, which sits at screen (496,152) in the frames. Measured: collapsed 449×165,
expanded 449×287.

## Frames used
| Label | Frame | State |
|---|---|---|
| A | `A_1794614114758.png` (and neighbours) | copy running, collapsed, no clicks (79%) |
| B-pausa | `B_1794614304648.png` | paused 32%, collapsed |
| B-exp | `B_1794614319274.png` | paused 32%, expanded |
| B-ret | `B_post_cmd3_1794614338821.png` | resumed |
| C-pausa | `C_1794614481415.png` | paused before cancelling |
| C-canc | `C_post_cmd1_1794614487559.png` | "Cancelando - 53% concluído" (Cancelling - 53% complete) |

## Colours (RGB read from the pixels)
| Element | RGB | Frame |
|---|---|---|
| Body background | 44,44,44 (#2C2C2C) | A |
| Window border | 61,61,61 (#3D3D3D) | A |
| Footer separator | 77,77,77 (#4D4D4D), 1 px; extent: see "Comparison" (reference x 1..447, ours 3..445) | A, B-pausa |
| Bar track | 56,56,56 (#383838) | A, B-pausa |
| Bar border | 87,87,87 (#575757) | A, B-pausa |
| Fill while running | 96,205,255 (#60CDFF) | A |
| Fill when paused/cancelling | 252,225,0 (#FCE100) | B-pausa, C-canc |
| Link (source/destination) | ≈96,205,255 (same colour as the fill) | A |
| Percentage text, active ⏸/▶ glyphs | 255,255,255 | A, B-pausa |
| Dimmed ▶ glyph (Cancelling) | 121,121,121 (#797979) | C-canc |
| Graph: background | 44,44,44 | B-exp |
| Graph: area up to the progress (paused) | 75,71,37 (= yellow at 15% over the background) | B-exp |
| Graph: filled curve (paused) | 252,225,0 | B-exp |
| Graph: grid lines | 60,58,40 (vertical) / 89,83,34 (horizontal over the tinted area) | B-exp |

**Recorded divergence (contract, gap 2):** the old code used green
`#16833b` (reference of 31/10). The frames of this round show a
**light blue #60CDFF** bar while running; the decision followed the pixels. The reason for the
change between the two captures was not investigated.

## Geometry (px, relative to the DWM corner)
| Element | Measurement |
|---|---|
| Summary text ("Copiando 1 item de src para dst1", i.e. Copying 1 item from src to dst1) | x 28.., text lines y 46..57 (body ≈12 px) |
| Percentage line ("32% concluído", i.e. 32% complete) | x 28.., y 66..76 (≈14 px) |
| ⏸/▶ glyph | box x 362..370, y 69..76/77 → centre (366; 72.5) |
| ✕ glyph | box x 409..417, y 69..76 → centre (413; 72.5) |
| Bar (incl. border) | x 27..421 (395 px), y 90..104 (15 px); interior y 91..103 |
| Fill proportion | 125 px of 393 px ≈ 31.8% (percentage 32) |
| Separator (collapsed / expanded) | y 120 / y 242 |
| Footer "Mais/Menos detalhes" (More/Fewer details) | chevron x 32..40, text x 52..121, vertical centre = separator + 22 |
| Window base | bottom border at y 163..164 (collapsed), 286 (expanded) |
| Graph (expanded) | x 27..421, y 90..169 (395×80); vertical grid every ≈39.5 px (10 divisions); horizontal every 15 px from y 92 |
| Detail rows | "Nome:" (Name:) y 183..194; "Tempo restante:" (Time remaining:) y 199..210; "Itens restantes:" (Items remaining:) y 215..225 (16 px pitch), x 28.. |
| Height expanded − collapsed | 122 px |

Pause/✕ do not change position when expanding (verified in B-pausa × B-exp).

## Not measured / gaps
- Height of the title bar and its content (covered by the VM banner in the frames).
- Colour of the non-link summary text (the cursor/banner halo overlaps the region).
- Running (non-paused) graph, behaviour of the vertical axis and format
  of the "Tempo restante" text with a real estimate — only
  "Calculando…" (Calculating…) was observed with the copy paused.
- Cancelling without pausing; dialog icon; other versions/themes.

### Recorded decisions and limits (dialog review, cycle 1)
- Summary colour `#D0D0D0`: **chosen, not measured** (the halo/banner covers the region).
- Graph X axis: **fraction of bytes** copied, not time.
- Long names are **elided** (middle, width 393 px, tooltip with the full text) instead of line-wrapped;
  Windows was not observed with long names.
- Keyboard focus: a drawn indicator (1 px white) only with focus by Tab/Backtab/shortcut; at rest the measured
  look does not change. Drawn buttons are not `default`/`autoDefault` (Enter does not trigger them).
- Esc and ✕ cancel **without confirmation** (behaviour of `QDialog::reject()`); **Esc was not observed on Windows**.
- Dark theme forced (the dialog does not follow the system's light theme).
- "Itens restantes" falls back to the source item count when libfm does not send a file count.
- The reference frames are **outside Git** (`.state/`); the measurements are not reproducible without the VM.
- The comparator's `grafico_cor_curva` region went to `diferente` (different) because of the "no plateau on the left" rule
  with a fixture whose first sample is at 5%, **not** because of a rendering regression.
- The blue (running) state of the graph was **not measured**.
- **Cooperative pause: the ACK is only confirmed after glib finishes each `copy_file_range` call (up to
  2 GiB−4 KiB; smaller files only confirm at the end). This is a backend limitation, not the dialog's; Windows
  confirmed in ≤ ~610 ms.**

## Comparison (Qt capture × Windows frames)

How to reproduce (none of this writes to Git; frames and outputs stay in `.state/`):

```bash
source .deps/env.sh
export LD_LIBRARY_PATH=$PWD/.state/libfm-overlay-prefix/lib:$LD_LIBRARY_PATH
EXPLORER_TEST_ARTIFACTS=$PWD/.state/capture-run QT_QPA_PLATFORM=offscreen \
  .state/build/tests/tst_explorer transferDialogCapturesMeasuredStatesWhenArtifactsRequested
/usr/bin/python3 tools/fidelity/compare_transfer_dialog.py --ours .state/capture-run/transfer-dialog
```

The test case writes (`grab()`, DPR 1, offscreen) `running-79.png`, `paused-32.png`,
`paused-32-expanded.png` (with simulated speed samples via `recordSpeedSample`, the same
route as the real counters) and `cancelling-53.png`. Without `EXPLORER_TEST_ARTIFACTS` it writes nothing.
The script crops the VM frames at (496,152) with 449×165/449×287, excludes the title strip
(y<32; in the pixel statistics, y<40 because of the VM banner's glow) and the text
regions, and writes `comparison.json`, `side_by_side_*.png` and `diff_*.png` into
`.state/fidelity/transfer-dialog-compare/<UTC>/` with the sha256 of each input.
Classes: `igual` (equal) (≤2 px and ΔRGB≤4), `proxima` (close) (≤2 px, ΔRGB 4–8), `diferente` (different) (>2 px or ΔRGB>8),
`ausente` (absent) (not measurable on one side). There is no "pass/fail" threshold.

Final run (post-fixes): `…/transfer-dialog-compare/20261114T004639Z/`, `comparison.json`
sha256 `bd5517b8…cfab`. Count per state (equal/close/different/absent):
andamento-79 25/0/4/0 · pausado-32 23/0/2/2 · pausado-32-expandido 29/1/2/0 · cancelando-53 23/0/4/2.
Fraction of non-text pixels with ΔRGB>8 (includes the cursor halo, the curve's shape and the banner's glow;
it is not a fidelity metric): 6.6% / 10.7% / 12.6% / 12.2%.

### Deviations fixed (RED→GREEN test and a commit per deviation)
1. **Content with height 0 when opening collapsed** (found by the capture itself): `transferContent`
   came out 449×0 until "Mais detalhes" was toggled, leaving the dialog grey and blank; the layout inherited
   from libfm (hidden) squeezed it. Now the inherited layout is disabled and the geometry uses the constants.
2. **Inner ring of the graph**: the reference frame has, inside the #575757 border, a 1 px ring
   #383838 on all four sides (ΔRGB 12–19 against ours); it is now drawn.
3. **Horizontal grid of the graph**: the reference has 4 inner lines at y=107/122/138/153 (local
   17/32/48/63); the code drew 6 lines every 15 px (extras at local y 2 and 77, ΔRGB 14–17).

### Deviations that stay only in the report
- **Bar fill × percentage**: in the reference frame the bar ends at x=327 for the text "79%"
  (76.3% of the interior), at x=224 for "53%" (47.8%, in both C frames), and at x=152 for "32%" (31.8%, equal to ours).
  Our bar is exactly the percentage. It is not known whether Windows animates the bar or uses another counter; without more
  measurement the logic is not changed.
- **Peak colour of the ✕ glyph**: reference 229 × ours 241 (ΔRGB 12) at the lightest pixel. It is an antialiasing peak of
  a ≈1 px stroke; centre (≤0.72 px) and box match. Integrated ink: reference ≈20–21 px² (clean frames)
  × ours 25.8 px² — ambiguous (stroke width), not fixed.
- **Rounded bottom corners**: the reference has 5 columns "outside the window" on the last row, ours is
  rectangular. The rounding is from DWM/WM, not from the widget.
- **Bottom border**: ≈#373737–#393939 in the reference × #3D3D3D ours (ΔRGB 4–6, `proxima`).
- **Separator extent**: reference x 1..447, ours 3..445 (2 px on each side, limit of `igual`);
  corrects the earlier note "x 3..445" on this page, which does not match the current reading of the frames.
- **Vertical grid lines**: reference 185/224/263/302/342/381, ours 185/225/264/304/343/383
  (≤2 px, `igual`). The reference corresponds to 28+39.2·k; ours uses 27+39.5·k. Not changed (≤2 px).

- **Graph — curve with no plateau on the left (review C4, difference recorded)**: the curve now starts at the first
  REAL sample (nothing is drawn to its left). The Windows reference has the curve filled from the bottom-left
  corner; in the `paused-32-expanded` capture the `grafico_cor_curva` region (bottom-left
  corner pixel) went from `igual` (252,225,0) to `diferente` (ours 75,71,37 = tinted area), because the first
  sample of the fixture is at 5% (the observation at 2% is only the baseline). A deliberate effect of the contract (no made-up
  series); the rest of the comparison stayed identical (fraction of pixels dRGB>8 unchanged: 6.55 / 10.66 /
  12.56 / 12.22%). Not reverted.
- **Grid colours (review H)**: measured paused vertical 60,58,40 / horizontal over the tinted area 89,83,34.
  No single `blend` alpha reproduces (60,58,40) (R requires a<0.0793, B requires a>0.0795), so the paused state
  uses the measured colours literally; the running (blue) state has no measurement and keeps the `blend` (0.08/0.22).

### Measured equal
Background colour (#2C2C2C), window border (#3D3D3D, 1 px), separator (y 120/242, #4D4D4D), bar border/track/
fill (exact colours; x 27..421, y 90..104; fill y 91..103), centre of the glyphs
⏸/▶/✕ (≤0.95 px), colour of the dimmed ▶ (121,121,121), footer chevron (≤0.85 px), border/tinted area/curve
of the graph (exact colours, tinted area ending at x=153).

### Limitations
- Fonts: Segoe UI × Qt font; all text (summary, percentage, details, "Mais detalhes") was excluded.
- Title: the top strip (≈32 px) does not exist in the Qt client (WM decoration) and only appears without the banner in the
  supplementary frame `B_pre_cmd2_1794614329586.png`, also used as the graph reference because the key frame
  `B_1794614319274.png` has the cursor halo over the left side of the graph. Title bar not compared.
- The VM's halo/cursor covers the ▶ in the pausado-32 frame, the ✕ in the cancelando-53 frame and the right side of the bar
  in those two frames: those readings stay `ausente` (the ▶ comes from the expanded frame, the ✕ from frames A/B-exp).
- Only 96 DPI, DPR 1; no hover/pressed; no running state of the graph; the curve's shape is not compared
  (our samples are simulated, the reference's are from a real copy).
- Offscreen capture: no decoration, shadows or DWM corners; it proves neither pixel-for-pixel parity nor the look on a real X11.
