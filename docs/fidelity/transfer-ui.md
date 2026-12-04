# Transfer progress dialog

The `ExplorerTransferDialog` presentation is a subclass of the real
`Fm::FileOperationDialog` class; it neither creates nor replaces the GIO engine. Registration is
opt-in: the integrator may call `Fm::FileOperation::setDialogFactory(&createExplorerTransferDialog)`
before starting operations and must restore `nullptr` when there are no jobs.
The integration registers that factory at application start-up; the dialog and the controller belong to the production target.

The visual layer hides the original widgets, without destroying them, and adds the
summary, current name, bar and details section to the existing layout. The virtual setters
used by libfm-qt receive percentages/bytes/counts/estimate from the
engine itself. Details only show bytes that were really transferred and an
estimate supplied by libfm-qt. No speed is made up. The section starts
collapsed; cancelling uses the overridden `reject()` (see "Cancelando" (Cancelling) below), which
asks the backend to cancel. Conflicts and errors stay in the base handlers and in the same dialog.

The reference `20261031T0003-0300/paste_2s.png` shows the 2 GiB copy in the collapsed
state: summary with source/destination, percentage in the title, green bar,
"Mais detalhes" (More details) and the cancel button. The image was sampled at 2.984 s and was no longer
visible at 6.259 s; this does not determine the precise completion time.
The look of this implementation is a Qt approximation, not pixel-for-pixel
parity. The Windows controls were not exercised. Upstream libfm-qt 2.4.0 offers
no pause, but the private overlay adds a cooperative checkpoint only to
the Copy of a single native local regular file. The button waits for the job's ACK before
showing "Retomar" (Resume); other modes do not announce the capability.

## Verification in this stream

`transferDialogFactoryBuildsCollapsedRealProgressUi` instantiates the factory and the
real widget with a small local 10-byte fixture (deliberately only
to check setters/layout; the manually assigned percentage is a fixture, not
proof of an operation). The same test then registers the opt-in factory, runs a real
`FileOperation` to copy those bytes and compares the destination's content.
The existing transfer suite also exercises a real 2 GiB copy/hash,
cancellation, a conflict with a `SKIP` answer and an error through the real `FileOperation` and a
probe factory. In the 2026-10-31 integration,
`liveOperationPauseButtonWaitsForBackendAck` also materialised 4 GiB, started a real
`Fm::FileOperation::Copy`, clicked the visible button, waited for the ACK/"Retomar",
checked a partial size stable for 300 ms and resumed up to the final size.
The capture `.state/final-proof/paused-real-xcb.png` was taken in Xephyr `:15`
during that real operation, using the production dialog class under QtTest.
It is not an E2E pause test on the standalone executable nor a test of Windows controls.
The old setters/layout captures remain static fixtures;
they must not be confused with this live capture. The display delay of
1,000 ms was not removed. See `integration.md` for the full gate.

## Phase 3: alignment with the measured Windows reference

Measurements and names of the frames used: `transfer-dialog-measurements.md`. The
behavioural table is in `transfer-controls-reference.md`.

Implemented in `ExplorerTransferDialog` (without touching the engine/`patches/`):
- **Titles** (window and percentage line): `N% concluído` (N% complete);
  `Pausado - N% concluído` (Paused - N% complete) only after a real ACK from the backend
  (`State::Paused`, or `Pausing` with `paused` true); `Cancelando - N%
  concluído` (Cancelling - N% complete) as soon as cancellation is requested. The dialog is **not**
  hidden on cancel: `reject()` is overridden (the base one hides
  immediately). It asks the controller to cancel (`cancel()` returns whether the
  backend accepted it) or the job (`requestCancellation()`); it only enters
  "Cancelando" if the request was accepted. With nothing to cancel (job already finished
  or detached), it falls back to `QDialog::reject()` and the dialog can be closed. The
  `FileOperation` destroys it when the job really finishes (`onJobFinish`).
  Move/trash/delete also stay in "Cancelando" until the job ends; there is no
  way out if GIO hangs (known gap).
- **Bar**: light blue `#60CDFF` while running, yellow `#FCE100` when paused or
  cancelling (values read from the pixels; the old green `#16833b` was removed).
- **Inline button** ⏸/▶ to the left of the ✕ (glyphs drawn with `QPainter`, no
  Microsoft font/resource; `accessibleName`/tooltip carry "Pausar" (Pause), "Pausando…" (Pausing…),
  "Retomar"). `Pausando…` stays disabled: no "Retomar" before the ACK. It only
  appears if the job announces `supportsPause()`; without the capability the button is hidden
  (including Move/Trash/Delete). Cancelling: ▶ dimmed `#797979`.
- **Cancel without confirmation**, also while paused (the controller wakes the
  worker; see `liveDialogCancelWhilePausedShowsCancellingWithoutConfirmation`).
- **Details**: speed graph (`SpeedSample{fraction, bytesPerSecond, intervalSeconds}`; ≤512 samples by
  decimation that preserves the bytes)
  fed only by `recordSpeedSample(bytes, total, ms)`, called from
  `setDataTransferred` (real libfm bytes). No data = background and grid, no
  curve. Intervals with no new bytes (pause, stall) do not generate a made-up zero
  sample nor advance the baseline clock: the next rate is the honest
  average of the whole interval. On resume the baseline restarts; counters that
  go backwards rebase; a different total discards the series.
  Rows `Nome:` (Name:), `Tempo restante:` (Time remaining:) ("Calculando…" (Calculating…) until libfm reports an
  estimate > 0) and `Itens restantes: N (tamanho)` (Items remaining: N (size)).
- **File names are hostile input**: control characters, line breaks and
  formatting/bidi characters (U+202A–202E, U+2066–2069, U+200E/F…) become U+FFFD
  before any display (BMP only: astral tag characters, U+E0000…, are not handled; ZWJ/ZWNJ U+200C/200D are preserved because they are legitimate in composed emoji and Persian/Indic scripts); the text is escaped for the summary (RichText) and
  the tooltips are `<span>` with the escaped text (Qt treats a ToolTip as rich
  text if it looks like HTML, regardless of `setTextFormat`). Test:
  `transferDialogToolTipsAndLabelsNeutraliseHostileFileNames`.
- **Sizes** (Qt client, DPR 1, 96 DPI): 449×165 collapsed, 449×287
  expanded; centres of the ⏸/▶ and ✕ at (366; 72.5) and (413; 72.5) in both states.

### Qt approximations (not pixel-for-pixel parity)
- The measured Windows size is the visible DWM rectangle, which includes the title
  bar (≈32 px, covered by the VM banner; height not measured). Here the Qt
  client is 449×165/287 and the decoration comes from the window manager, so
  the client's top strip is empty spacing and the whole window with
  decoration is larger than the Windows one.
- Running graph (blue), summary text colour, typography (no Segoe UI),
  button hover and the vertical scale of the curve were not measured; the blue
  drawing uses the same construction observed in yellow.
- "Itens restantes" uses the number of source items when libfm does not send a
  file count (a size-based copy does not call `setFilesProcessed`).
- The format of "Tempo restante" (`1 min 15 s`) was not observed on Windows.

- Review cycle 1 (summary): the summary's `#D0D0D0` was chosen (not measured); graph X axis = fraction of bytes, not
  time; elided names (summary and "Nome:") instead of word-wrap, tooltip with the full text; keyboard focus
  drawn only with Tab; Esc/✕ cancel without confirmation (Esc not observed on Windows); dark theme forced;
  reference frames outside Git (measurements not reproducible without the VM); `grafico_cor_curva` stayed
  `diferente` (different) because of the "no plateau on the left" rule (first sample at 5%), not because of a rendering regression; blue graph
  not measured.
- Backend gap: cooperative pause only confirms the ACK after glib finishes each `copy_file_range` (up to
  2 GiB−4 KiB; smaller files only at the end) — a backend limitation, not the dialog's; Windows confirmed in ≤ ~610 ms.

### Not verified
Cancelling without pausing on Windows; speed text with the copy active;
behaviour at real 5–8 fps; DPI ≠ 96; E2E with real input on the executable
(no automated input was used in this stream).

### Tests
`tests/tst_explorer.cpp`: `transferDialog*` (static offscreen dialog; the list
grows, consult the file instead of counting here). `tests/transfer/tst_explorertransfercontroller.cpp`: the existing
live test now uses `accessibleName()`/glyph/title instead of the button text
(the button is now icon-only) and
`liveDialogCancelWhilePausedShowsCancellingWithoutConfirmation` was added.
