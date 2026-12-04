# Copy / move dialog — speed graph, light and dark, conflict and error (Wave 5, item D)

Measured on the Windows 11 VM (pt-BR, 100 % physical, a single operator session) on 2026-11-25 (wave 5) and the evening of 2026-11-25 (wave 6: conflict list, delete/Recycle Bin, remaining time in minutes/hours, persistence; evidence in `.state/p8/w6c-ref/`, `shots/` = frames, `logs/` = initial/final state, incident, `tools/` = scripts). Raw evidence (frames, events, logs, OCR,
measurement tools): `.state/p8/copydlg-ref/` (`MANIFEST.md` with SHA-256, `REPORT.md`). This page complements
`transfer-dialog-measurements.md` (phase 3, dark, geometry and fonts) and `transfer-controls-reference.md` (pause/cancel).
Everything that was **not** observed is marked **NOT MEASURED** — there is no guessed value behind those lines.

Windows pt-BR strings are quoted as measured; the English meaning follows in parentheses where needed.

Code: `pcmanfm/explorertransferdialog.{h,cpp}` (window and states), `explorerspeedgraph.{h,cpp}` (graph), `explorertransferformat.{h,cpp}` (texts),
`explorerdialogchrome.{h,cpp}` (corners, shadow, theme), `explorerconflictdialog.{h,cpp}` (conflict/error). Tests: `tests/transferdlg/`
(`explorer-transferdlg`, and the same graph at DPR 1.5 and 2), `tests/textfit/` (`transferDialog`: compact and expanded with long name/counts, conflict of one and of several files, and error, light and dark, fonts 1×/1.2×/1.5×, DPR 1/1.5/2), `tests/tst_explorer.cpp` (phase 3 dark contract).

## 1. Window

| Item | Measured (physical px, DPR 1) |
|---|---|
| Fewer details | 449 × 165 (footer separator at y = 120) |
| More details | 449 × 287 (separator at y = 242) |
| Bar / graph | x = 27, width 395; bar y = 90, 15 px; graph y = 90, 80 px |
| Body | dark `#2C2C2C`, light `#FFFFFF`; 1 px window border (dark `#383838`) |
| Window | standalone, no system frame, rounded corners (radius 8), title `NN% concluído` (NN% complete), minimize/maximize/close buttons of 46 × 30 |
| Initial position | VM (1440 × 900 screen): corner at (496, 152), horizontally centered (496 + 449/2 = 720). **NOT MEASURED:** the full rule; the app centers horizontally on the available screen and opens simultaneous operations in a 32 px cascade (app decision) |
| Preference | **Registry (wave 6, read in the guest):** `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\OperationStatusManager`, value `EnthusiastMode` (REG_DWORD). It was `0x0` (Fewer details); after clicking “More details” (Mais detalhes) it read `0x1` and the following operations opened already expanded; the `0x1` **survived a guest reboot** — it is per user and persistent across sessions/logons. The return to `0` on clicking “Fewer details” (Menos detalhes) was not observed in the registry (the value was restored by hand). The app stores the choice in `transfer-dialog.conf` (application config; between operations and runs) and the default is Fewer details — it **replicates the confirmed persistence** (test `detailsPreferenceIsRememberedBetweenWindowsAndRuns`) |

Text lines (dark, offsets from the window origin): title (28, 6–28); summary (24, 44–60); percentage (24, 62–82);
speed label (300–420, 118–137, expanded mode only); `Nome:` (Name:) (24, 180–196); `Tempo restante:` (Time remaining:) (24, 196–212); `Itens restantes:` (Items remaining:) (24, 212–228).

## 2. Texts (pt-BR, observed)

* Before the list exists: `Descobrindo itens` (Discovering items). Afterwards: `Copiando 1 item de <origem> para <destino>` (Copying 1 item from <source> to <destination>) (source and destination are links), `Copiando 4.021 itens de …`,
  `Movendo …` (Moving …) for move (moving within the same drive shows no window; **NOT MEASURED** the text of a long move). Delete/Recycle Bin (wave 6): `Reciclando 20.000 itens de bin1` (Recycling 20,000 items from bin1) and `Excluindo 20.000 itens de perm1` (Deleting 20,000 items from perm1) (below).
* Title and bar line: `NN% concluído`; when pausing: `Pausando - NN% concluído` (Pausing - NN% complete) until the confirmation, then `Pausado - NN% concluído` (Paused - NN% complete);
  when cancelling: `Cancelando - NN% concluído` (Cancelling - NN% complete) (the graph stays blue; the `Tempo restante:` line empties).
* `Nome: <arquivo>`; `Tempo restante: Calculando…` (Calculating…) → `Tempo restante: Cerca de 15 segundos` (About 15 seconds) → `Cerca de 5 segundos`;
  `Itens restantes: 1 (2,28 GB)` … `0 (0 bytes)`; label `Velocidade: 212 MB/s` (Speed).
* Sizes and speeds: base 1024, three significant digits **truncated** (not rounded), decimal comma:
  `97,6 KB` (100000 B), `2,50 GB`, `11,4 MB/s`, `120 MB`, `0 bytes`, `1 byte`, `1023 bytes`.
* Remaining time (wave 6: copy with the guest disk limited by QEMU `blkdeviotune` to 6 MiB/s … 30 KiB/s, and deletion of 20,000 files). Windows shows the time on a **coarsening grid** (EXACT values seen; `5 segundos` stays to the end, never 0):
  `5, 10, 15, 20, 25, 30` seconds (`segundos`, step 5) · `45 segundos` · `60 segundos` (never “1 minuto”) · `1 minuto e 15 segundos`, `1 minuto e 30 segundos`, `1 minuto e 45 segundos`, `2 minutos`,
  `2 minutos e 15 segundos`, `2 minutos e 30 segundos`, `2 minutos e 45 segundos`, `3 minutos` (15 s step up to 3 min) · `3 minutos e 30 segundos`, `5 minutos e 30 segundos`, `6 minutos e 30 segundos` (30 s step)
  · `14 minutos`, `30 minutos` (whole minutes, no seconds) · `2 horas e 25 minutos` (hours + minutes, step 5). (`minuto(s)` = minute(s), `hora(s)` = hour(s), `e` = and.) The value changes slowly (about once every 15 s above 1 min). The app's rule
  (`explorertransferformat::remaining`, rounds the engine's number UP): ≤ 30 s step 5 · ≤ 60 s step 15 · ≤ 3 min step 15 · ≤ 10 min step 30 · < 1 h whole minutes · ≥ 1 h step of 5 min (`1 hora`, `N horas`, `N horas e M minutos`).
  **NOT MEASURED:** the exact boundary between the 30 s step and whole minutes (10 min in the app), `1 hora`/exact hours (the app uses the standard plural/singular) and whether Windows rounds up or to the nearest (the app rounds up). The app shows the value libfm estimates (not Windows'): only the **formatting** is the measured one.
* Delete / Recycle Bin (wave 6, 20,000 files of 4 KB): **the same window** with different text. Discovery phase: title `Descoberto N itens (S)...` (Discovered N items (S)...) (e.g. `Descoberto 6.316 itens (24,6 MB)...`), summary `Preparando-se para reciclar de bin1` (Preparing to recycle from bin1) / `Preparando-se para excluir de perm1` (Preparing to delete from perm1), indeterminate bar (sliding blocks), pause and close dimmed at the start, graph with a sliding glow; then `NN% concluído`, summary `Reciclando 20.000 itens de bin1` / `Excluindo 20.000 itens de perm1` (the folder is a link). Expanded: graph in **items per second** (`Velocidade: 123 itens/s`, `96 itens/s`, `582 itens/s`), `Nome: d04897.txt`, `Itens restantes: 15.112 (59,0 MB)` … `0 (0 bytes)`, `Tempo restante: Cerca de 2 minutos e 15 segundos` (the Recycle Bin took ≈ 3 min for 20,000 items; permanent deletion ≈ 50 s). Deleting 40 small files (sc21, 43 frames analyzed): **no dialog** (finished in under ≈ 1 s). Permanent deletion (Shift+Del): besides the progress window, a classic `Sim`/`Não` (Yes/No) confirmation (not replicated here; it belongs to libfm/the app's Settings).
* Thousands with a dot: `4.021 itens`.

## 3. Speed graph (More details)

Outer rectangle 395 × 80: 1 px border (dark `#575757`, light `#BCBCBC`), 1 px ring just inside (dark `#383838`, light `#E6E6E6`),
plot area of 391 × 76 (at y = 244…319 on screen).

* **x axis = fraction of bytes already copied** (not time): the tinted area ends at the percentage (82 % → 327 px of 395). After the progress there is only background and grid.
* **y axis = rate**, automatically scaled. The first curve rises to ~50 % of the height; when the peak passes ~70 %, **the whole profile is redrawn smaller**
  (observed: heights × 0.69…0.71 between two frames). Observed peaks: 38–55 px of 76.
* **Curve** filled (dark `#60CDFF`, light `#06B025`) over the tinted area (dark `#3C5C6B`, light `#A6E590`). It touches the left edge at the height of the first sample.
* **Grid:** 9 verticals at x = 1 + 39.2 k (dark over the area `#3F6476`, after the progress `#30383C`; light `#8EDD7B` / `#CDEFD3`) and 4 horizontals every 15 px (y = 17, 32, 48, 63).
* **Current-speed line:** 1 px, white in dark and black in light, at the height of the instantaneous reading; label `Velocidade: N` just above, right-aligned
  (flips below the line when the line is at the top). Paused: the line and the label **disappear** and the colors turn yellow (dark `#FCE100`, area `#4B4725`;
  light `#B09800`, area `#F1E997`). Cancelling: keeps the running colors.
* **Sampling:** one reading per second (the same cadence as libfm's 1 s `onUiTimeout`); circular buffer of 512 samples, merging pairs when full
  (bytes and time conserved). No smoothing of its own: Windows connects the points (the measured curve is polygonal).
* **Live data:** libfm reports only the files already finished, but the percentage includes the file in progress; the dialog uses the larger of the two values
  (the percentage is `floor`, never overestimates). That way a single large file draws a curve and does not stay at 0 bytes.
* **Accessibility:** `QAccessible::Graphic`, name “Gráfico de velocidade da transferência” (Transfer speed graph), value `Velocidade: N` (or `Pausado`).

Compact bar: dark fill `#60CDFF`, paused `#FCE100`, track `#383838`, border `#575757`; light `#0F7B0F`, track `#E6E6E6`, border `#BCBCBC`.

## 4. Conflict and error (pages of `ExplorerConflictDialog`) — texts transcribed from the frames

* **Substituir ou Ignorar Arquivos** (Replace or Skip Files) (only the X button active; clock icon): summary `Copiando 1 item de src para dst1`; `O destino já tem um arquivo chamado "grande-2g5.bin"` (The destination already has a file named "grande-2g5.bin");
  options of 395 × 40 at x = 27, y = 103 / 144 / 185, the first focused on Windows (blue highlight; **the app opens with focus on `Ignorar`**, see §8): `Substituir o arquivo no destino` (Replace the file in the destination) (✓), `Ignorar este arquivo` (Skip this file) (↶), `Comparar informações para ambos os arquivos` (Compare info for both files) (⇄).
  Several: `Copiando 40 itens de small para dst1`, `O destino tem 40 arquivos com os mesmos nomes` (The destination has 40 files with the same names), `Substituir os arquivos no destino`, `Ignorar estes arquivos`, `Deixe-me decidir para cada arquivo` (Let me decide for each file).
  Gray footer “Mais detalhes”/“Menos detalhes”: **inert** in the captures (sc5: the click changed nothing). Closing with the X or Cancel cancels the whole operation (sc7, sc8, sc19).
* **Conflito de Arquivo 1 / N Conflitos de arquivo no Total** (File Conflict 1 / N File conflicts in Total) (wave 6, 12 files measured; it is **the same page** for 1 and for several files — “Deixe-me decidir” and “Comparar informações” open the SAME list): window 528 × 525 (x 456..983, y 160..684), only the ✕ button; title `Conflito de Arquivo 1` or `12 Conflitos de arquivo no Total` (thousands with a dot); `Quais arquivos você deseja manter?` (Which files do you want to keep?) (15 px, link color), `Se você selecionar as duas versões, um número será adicionado ao nome do arquivo copiado.` (If you select both versions, a number will be added to the copied file's name.) (12 px, 2 lines); two header boxes, `Arquivos de <origem>` (Files from <source>) (x 26) and `Arquivos já em <destino>` (Files already in <destination>) (x 268), with **three states** (empty, partial “–”, checked); scrollable list of **one row per file** (104 px step, 1 px `#4D4D4D` separator at y 144, 248, 352, 456 and 481 in the footer; gray 12 px file name; two 13 × 13 `#AAAAAA` boxes at x 26 / 268, y +30; 42 × 55 page icon at x 56 / 298; date `20/11/2026 10:00` and size `1,01 MB` beside it) with **bold** on the newer date and the larger size of each pair (when the texts differ; on both sides); mouse wheel: 3 notches = 92 px; thin scrollbar (3 px stroke) on the right. Footer (`#202020` strip): box `Ignorar N arquivos com mesma data e tamanho` (Skip N files with the same date and size) (N = identical pairs, fixed plural “1 arquivos”) and `Continuar` (Continue) (x 326, 91 × 24) / `Cancelar` (Cancel) (x 425, 91 × 24).
  Measured behavior: the header box checks/unchecks the column of ALL visible rows (partial → checks all); `Ignorar N…` **hides** the identical pairs from the list (unchecking brings them back, keeping the checks) and they are not touched; `Continuar` is always enabled. Result on disk of the measured run (3 checked source only → replaced; 4 destination only → kept; 5 both → the destination stays and the copy becomes `arq-05 (2).dat`; 7 and 11 with no box → kept (**nothing checked = skip**, the operation continues); 9 source only → replaced; 12 destination only → kept). `Esc` in the list **returns to the three-option page** (and `Esc` there cancels the operation); `Cancelar` and the ✕ cancel the whole operation. The app: `ExplorerConflictListDialog` (`explorerconflictdialog.{h,cpp}`), a list with the file collisions of the destination's first level (those of files inside folders that merge appear one by one, in a one-row list), each file's decision reaches the engine through the destination path key (`ExplorerTransferDialog::askRename`), safe default = **never overwrite** (✕, Esc on the first page, Cancel or a list with no decision → the engine receives CANCEL).
  **NOT MEASURED:** the list with 0 identical pairs (the app keeps the box, disabled), a click on the header text (the app only checks via the box), keyboard/focus of the list (the app's rules are in §9, “Single list: safety”), real thumbnails, light theme of the list (the light footer/box colors are inferred) and the exact initial position (y = 160 on the VM; the app uses 17 % of the height).
* **Arquivo em Uso** (File In Use) (449 × ≈ 268): `A ação não pode ser concluída porque o arquivo está aberto em Windows PowerShell.` (The action can't be completed because the file is open in Windows PowerShell.) · `Feche o arquivo e tente novamente.` (Close the file and try again.) · icon, `bloqueado.txt`, `Tipo: Documento de Texto` (Type: Text Document), `Tamanho: 97,6 KB` (Size),
  `Data de modificação: 25/11/2026 11:36` (Date modified) · `Tentar novamente` (Try Again) (right edge at x = 318, y = 184, 104×23 measured; the app widens the button to caption + 7 px per side when the font is wider — textfit contract) / `Cancelar` (330,184, 92×23). **Divergence:** Windows names the program holding the file; the app says “outro programa” (another program) (libfm does not report who) and does not show the file card in the error.
* **Permission:** Windows showed (sc23) a **classic light** dialog when opening the denied folder: `No momento, você não tem permissão para acessar esta pasta.` (You currently don't have permission to access this folder.) / `Clique em Continuar para obter acesso permanente a esta pasta.` (Click Continue to get permanent access to this folder.) with `Continuar` and `Cancelar`.
  The error of **write denied during the copy**: **NOT MEASURED** (the app uses the same error page with the title “Você precisa de permissão” (You need permission) — text chosen by the app, no capture).
* **NOT MEASURED:** real thumbnails on the conflict pages (generic icon only) and the administrator dialog for `Program Files`.

## 5. Frames used

dark: sc3/sc9 (large, expanded), sc10 (large file + disk load, 136 frames, OCR in `logs/ocr_sc10.json`), sc11 (pause/resume/cancel), sc12/13 (many files),
sc15/16 (60 × 2000 files: “Descobrindo itens” + cancel), sc4–8 and sc17–19 (conflict, compare, decide, close), sc20 (move), sc21 (Recycle Bin), sc22 (in use), sc23 (permission).
light: sc26–sc34 (large + pause/resume, conflict, compact, two simultaneous operations).

## 6. Summary of what could not be measured or diverges

* **Move within the same drive:** Windows **shows no dialog** (sc20: at +442 ms the 40 files are already at the destination and no progress window appears in 23 frames). The app already behaves this way: libfm only shows the dialog 1 s after starting
  (`SHOW_DLG_DELAY`), and a `rename` on the same drive finishes before — nothing to change in the engine. Windows also only shows the dialog after ≈ 1 s: frame difference in the dialog area after Ctrl+V — sc10: no dialog at +0.73 s, with dialog at +1.23 s; sc1: +1.12 s / +1.43 s; sc3: +0.74 s / +1.13 s (frames at ~0.3 s) — the same delay as libfm.
* **Delete/Recycle Bin:** sc21 (43 frames) analyzed in wave 6: 40 small files → no dialog; 20,000 files → the progress window of §2 (measured and replicated). The app **already uses the same dialog** for the Trash and for deleting (libfm `FileOperation`), now with Windows' texts and the items/s graph. **NOT REPLICATED** (the engine does not report it): `Descoberto N itens (S)...` (Discovered N items (S)...) during discovery (the app shows `Preparando-se para reciclar/excluir de <pasta>` (Preparing to recycle/delete from <folder>)).
* **Copy between drives:** NOT MEASURED (the VM only has C:).
* **Simultaneous operations:** Windows stacked independent windows (the second opened 29.3 s later, sc34); the app opens independent windows in a 32 px cascade.
* **Pause:** the button only appears when the engine exposes pause (`ExplorerTransferController::supportsPause()`); for the capture of the real app with the `p6-integration` overlay see `docs/fidelity/transfer-controls-reference.md`.
* **Animations:** NOT MEASURED (≈ 4–5 frames/s); the app uses the existing expansion animation.
* Font, corners and shadow follow `transfer-dialog-measurements.md` and `window-corners`; no Windows font, icon or DLL was copied.

## 7. Side-by-side comparison in the real app (private Xephyr, limited I/O) × VM

Sheets in `.state/p8/copydlg-ref/review/cmp-*.png` (left = VM, right = app) and app captures in `app-captures/` (real run, dark and light: compact, expanded, paused, resumed,
conflict of 1 file, “Conflito de Arquivo 1” page, many files, multiple conflict, two simultaneous operations) and `app-render/` (states rendered by the test: pausing, cancelling, “Arquivo em Uso” error).
Inspected by eye; **equal** in geometry (window 449 × 287/165, bar/graph at y 90–169, buttons, footer, body/border/area/curve/grid colors, pause yellow, option highlight, “Pausar a operação” (Pause the operation)/“Retomar a operação” (Resume the operation) tooltips).
Known divergences (not fixed, in order of visibility):

1. **Font:** the VM uses Segoe UI Variable; the app uses the system font (no Windows font is copied). Text width: percentage line 99 px (VM) × 88 px (app); summary 169 × 154 px; ink height equal (11 px).
2. **Title bar:** on the VM the strip is tinted by Mica (reddish/pinkish with the VM's wallpaper, neutral on other backgrounds); the app uses a fixed neutral color.
3. **Name / Time remaining / Items remaining lines:** on the VM the value is separated from the label by ≈ 9 px; the app uses a space (≈ 4 px).
4. **Time remaining:** closed in wave 6 (measured grid of §2); the number comes from the engine (libfm), not from Windows' estimator, so the intermediate values (e.g. `Cerca de 50 segundos` becomes `60 segundos`) follow the measured grid.
5. **“Comparar informações…” (Compare info…) icon:** the VM draws two circular arrows (blue/green); the app, two overlapping squares (blue/green).
6. **Conflict footer:** the VM showed “Mais detalhes” (sc4–sc6, dark) and “Menos detalhes” (sc17–sc19, sc22, sc30) always dimmed; the app always shows “Menos detalhes” dimmed.
7. **Comparison page:** closed in wave 6 (single list, “Ignorar N…” box, three-state headers, `Esc` returns). What remains: the VM has only the X button (no minimize/maximize); the app shows the shared chrome's dimmed window buttons. Boxes, page icon, thin scrollbar are drawn (no Windows resource copied).
8. **“Pausando” (Pausing):** the VM shows the pause button disabled and the graph still with running colors/line until the confirmation; the app was not compared frame by frame at that instant.
9. **Pause:** only exists for the copy of **one** regular file (libfm overlay limit: `FileTransferJob::supportsCooperativePause`); with many items the app does not show the button (Windows pauses any operation — NOT REPLICATED, engine untouched).
10. **Errors:** `Arquivo em Uso` could not be provoked on Linux (libfm does not return `G_IO_ERROR_BUSY` when copying an open file) nor the write-denied error (the read-only folder disables Paste); only the states rendered by the test were seen.

## 8. Fixes from the independent review (copydlg-review)

**Keyboard in the conflict (B-1, S-1).** Focus and highlight are the SAME thing: the row drawn in blue is `window()->focusWidget()`; Tab/Shift+Tab, ↑/↓ (wrapping) and real mouse movement
move that single focus; Enter and Space trigger exactly the focused row (never a separate “highlighted index”); a repeated Enter (key held) is ignored; Esc and the X close as **Cancel**
(never replace). **Declared divergence:** Windows opens with `Substituir` (Replace) focused (§4); the dialog opens by itself ≈ 1 s after Ctrl+V, so an Enter/Space already typed would overwrite — the app opens with focus on
`Ignorar este arquivo` / `Ignorar estes arquivos` (a non-destructive choice). A pointer already resting on a row when the page opens does not move the focus (only real movement). The count announced in
“O destino tem N arquivos com os mesmos nomes” (The destination has N files with the same names) now includes the files inside folders that exist on both sides (that is what “Substituir os arquivos” overwrites), with a limit of 20,000 entries read and a 150 ms budget (above that N is a minimum and the page says “Há pelo menos N” (There are at least N): see “Re-review” below).
Tests: `keyboardNeverReplacesWithoutAnExplicitChoice` (34 sequences of Tab/Shift+Tab/↑/↓ + Enter, several and one), `spaceActsOnTheFocusedRowLikeEnter`, `pointerMovement…`, `aPointerResting…`, `aHeldEnter…`,
`engineGetsSkipFromABareEnter…` (value returned to the engine), `theAnnouncedCountIncludesTheFilesInsideCollidingFolders`.

**Errors (B-2).** `error()` follows the original dialog's policy: severity below MODERATE (what the size sum / unreadable folder reports) = `CONTINUE` with no page; MODERATE/SEVERE = page with
`Tentar novamente` (Try again) (RETRY) / `Ignorar` (Skip) (CONTINUE: skips the item and the copy goes on) / `Cancelar`, X and Esc (ABORT: the user gives up on the whole operation, explicit label); CRITICAL = only `OK` (the engine already cancelled the job).
`Ignorar` was not measured on Windows. The system message goes through `safeName`. **Known divergence:** `G_IO_ERROR_BUSY` keeps the text “aberto em outro programa” (open in another program) (GIO also uses EBUSY for a mount point/running executable; libfm does not report the cause).
Tests: `errorsBelowModerateAreSwallowedWithoutAPage`, `moderateErrorOffersRetryIgnoreAndCancel…` (6 actions × 2 severities), `criticalErrorOnlyAcknowledges`, `errorMessageFromTheSystemIsSanitised…`.

**Graph and time (L-3, L-4, L-7).** The sample filter is 800 ms (libfm calls `setDataTransferred` every 2 ticks of a 500 ms QTimer, with jitter): `liveFeedJitterDoesNotDropSamples` (975–1025 ms). After the 1st estimate,
`setRemainingTime(0)` shows `Cerca de 5 segundos` (Windows stayed on that until the end) instead of going back to “Calculando…”; `remaining()` does the arithmetic in 64 bits. **Divergence:** “Calculando…” lasts only until libfm's 1st estimate (on Windows
it lasted until ≈ 24–26 %). The controller's ~10 Hz update does not reapply the bar's stylesheet nor rebuild the graph without a new sample, and the accessibility value is only announced when it changes
(`refreshingTenTimesASecondDoesNotFloodTheScreenReader`).

**“Keep both” (L-5).** The numbered name works on the bytes of the destination's real name (non-UTF-8 name preserved), handles a hidden file (`.bashrc` → `.bashrc (2)`), a folder (`relatório.2026` → `relatório.2026 (2)`) and `.tar.xx`
(`a.tar.gz` → `a (2).tar.gz`); the existence of each candidate is also checked on a non-native destination (`g_file_query_exists`) and a broken link occupies the name. **Not tested:** a real remote destination (no GVfs in the test environment).

**Minimized window (S-3).** If the transfer window is minimized, it is restored before the modal page; if it is destroyed during the page, the result is CANCEL and the page is released only once. Coverage in the re-review: see R-6/R-7 below.

### Re-review (copydlg-rereview): R-1, R-2, R-3, R-5, R-6, R-7

**Collision count (R-1, R-2).** The “N files with the same names” count runs on the GUI thread with the job stopped waiting for the answer, so the cost must be bounded by what it
READS, not by what it FINDS. Each entry read (`readdir`) is counted **before** any `lstat`, whether or not it exists at the destination (a source with 500,000 files against an empty destination read everything without ever
reaching the limit and froze the window), and the `readdir` loop stops when the limit is reached. Two limits apply together: 20,000 entries read and 150 ms of clock (`QElapsedTimer`); once either is passed
the count stops and the result is marked truncated (`CollisionCount::truncated`, N = lower bound). Exceeding the budget does NOT block the copy: it only changes the text. A slow network
mount can still delay **one** `lstat` call (a system call cannot be interrupted), but it does not accumulate 20,000 of them beyond the 150 ms.
Text of the multi-file page (pt-BR, agreement): exact — “O destino tem 1 arquivo com o mesmo nome” / “O destino tem N arquivos com os mesmos nomes”; truncated — “Há pelo menos 1 arquivo com o mesmo
nome” / “Há pelo menos N arquivos com os mesmos nomes” (“O destino tem pelo menos 20.000 …” does not fit in the 410 px and would be elided in the middle, losing the number; the summary just above already names the destination).
Truncated with 0 or 1 known collisions: the single-file page appears, as in any isolated conflict (nothing says “several”). “Substituir os arquivos” still applies to all the following conflicts,
including the uncounted ones (the page now says “at least”, not an exact number).
Tests: `aHugeSourceAgainstAnEmptyDestinationIsCutShortInsteadOfFreezingTheWindow` (30,000 entries, empty destination: fast return, `truncated`, ≤ 20,000 read; a 1 ms budget cuts with the entry limit off;
the control without limits reads all 30,001 and is exact), `theAnnouncedCountIncludesTheFilesInsideCollidingFolders` (exact limit × limit − 1), `aTruncatedCountIsAnnouncedAsAtLeastNeverAsExact`,
`collisionHeadlineAgreesInNumberAndStatesTheMinimum` (singular/plural, “pelo menos” (at least), the longest sentence fits on one line), `aTruncatedCountBelowTwoStaysOnTheSingleFilePage`; `tst_textfit` audits the “Há pelo menos 20.000” page.

**“Tentar novamente” (Try again) (R-3).** libfm does not report, in `error()`, whether the point that emitted the error handles RETRY: at several points of `filetransferjob.cpp` (unreadable source folder, special file/FIFO,
directory inside itself, symbolic link) and of `deletejob.cpp`/`untrashjob.cpp` the RETRY answer is ignored and equals “Ignorar”. Decision: (a) `G_IO_ERROR_NOT_SUPPORTED` is deterministic (and is the error “Cannot copy a
directory into itself!”, which does not look at the answer): the page offers only `Ignorar` and `Cancelar` (`ErrorChoices::SkipCancel`, `Ignorar` in place of `Tentar novamente`, focus on `Ignorar`); (b) for the other errors
the button stays, **with this declared divergence**: where the engine point does not handle RETRY it skips the item (no data loss), and distinguishing this would require a new signal in the libfm overlay (outside this scope);
(c) **“Ignorar todos” (Skip all) was NOT done**: the button row is measured (Cancelar 92 px at x = 330, Tentar novamente with the border at 318) and a fourth button overflows the 395 usable px with larger fonts (contract of
`tst_textfit`); 5,000 files without permission remain 5,000 pages, with `Cancelar` as the only mass exit. Tests: `anErrorThatNoRetryCanFixOffersOnlyIgnoreAndCancel`, `skipCancelErrorPageHasNoRetryButtonAndKeepsTheLayout`
(+ the `PERMISSION_DENIED` control with `Tentar novamente`), `tst_textfit` (“Erro(ignorar/cancelar)”).

**Double click (R-5).** Every conflict/error page ignores clicks, Enter and Space that WOULD ANSWER during 400 ms after appearing (`ExplorerConflictDialog::kDefaultInputShieldMs`, counted from the `showEvent`): the
second click of a double click on `Substituir` closes page A and would land on row 0 of page B, which opens in the same place. Esc, the X and navigation (arrows/Tab/mouse) are not held back (giving up is never blocked).
The single list (“Conflito de Arquivo” / “N Conflitos de arquivo no Total”) **also** has the shield since wave 7 (§9; in wave 6 it did not: nothing answered without checking a box, but with “nothing checked = skip” a `Continuar` clicked by mistake would already answer). Side effect: an answer given less than 400 ms after the page opens is
discarded (it has to be repeated) — that is the goal. Tests: `aDoubleClickOnSubstituirCannotAnswerTheNextPage` (explicit Replace on page A, then `mouseClick` + `mouseDClick` + Enter + Space on B:
nothing answers; after the shield the same click answers), `theInputShieldCoversEveryAnsweringButtonButNeverEscapeOrClose`. The other tests zero the shield (`setInputShieldMsForTesting(0)`) because they answer the instant the page opens.

**Comparison and destroyed window (R-6, R-7).** `compare()` allocated the `QDialog` on the stack as a child of the page: if the transfer window (parent) was destroyed inside the nested `exec()`, the parent's destructor
did a `delete` on the stack object (corruption: `double free or corruption` observed in the test before the fix) and the code read boxes already deleted. Now the dialog is allocated on the heap, observed by `QPointer` (together
with the page and the two boxes) and deleted exactly once; if the owner vanished during the loop the result is CANCEL and nothing of the owner is touched. **Wave 7:** the comparison is now the single list (`ExplorerConflictDialog::decideEach`); it is allocated on the heap, observed by `QPointer` and deleted exactly once, the minimized transfer window is restored before it and, if the owner dies inside the loop, the result is CANCEL (the same guarantee, now on the new class). Tests: `theProgressWindowDestroyedWhileAPageIsOpenCancelsWithoutAPageDeletedTwice`
(one-file page, several-file page, error page and the single list: CANCEL/ABORT and no crash) and `aMinimisedProgressWindowIsRestoredBeforeAConflictOrErrorPage` (a minimized window with conflict/error/list appears restored; with the
`showNormal` call removed the test fails). Limitation: the “no double delete” test is by absence of an abort/allocator corruption (no ASan in the environment).


**Gaps that remain open / corrected in the text:** (a) “Move within the same drive without a dialog” is an inference from the code (`TotalSizeJob` runs before moving): **NOT VERIFIED** on large trees;
(b) delete/trash now use this window (the factory serves all libfm operations); the content of “More details” in them **was not verified** when this section was written — measured in wave 6 (§2 and §9), where the gaps declared there remain; (c) “Items remaining” in a copy by size stays at the number of top-level items (libfm only calls
`setDataTransferred`): declared divergence; (d) with the byte stall no sample is recorded and the graph keeps the last speed; the graph buffer has capacity 1024 and the dialog merges at 512; when merging, the axis may shrink (not measured);
(e) folder onto folder uses the file text (“arquivo chamado” (file named)) although libfm merges (FO-05 not done).

**Keyboard capture (private Xephyr, XTEST only; dark and light, inspected by eye).** Folder `a/conf.txt` (“NOVO”) pasted over `b/conf.txt` (“ANTIGO”); the page opens with the `Ignorar este arquivo` row highlighted
(the focus ring and the highlight are the same white frame + blue fill). Sequences and content of `b/conf.txt` afterwards: Enter alone → ANTIGO; Tab, Shift+Tab, Enter → ANTIGO (each Tab/Shift+Tab moves the highlight along:
Ignorar → Comparar → Ignorar); Tab ×3 + Esc → ANTIGO (the focus runs through Comparar → Substituir → Ignorar, only the three rows); Tab ×3 + Enter (lands on Ignorar) → ANTIGO; ↑ (highlight on `Substituir`) + Enter → NOVO
(explicit choice, positive control). Script and outputs: `.state/w5f-cap/` (`w5f-steps.py`, `out-dark/`, `out-light/`, `run-*.log`). libfm overlay of `p6-integration`: `diff -r` of the rebuilt source (pin 4294f29 + 3 patches) = identical,
`fm-qt6_export.h` equal, no source newer than `libfm-qt6.so.17.0.0`.

## 9. Wave 6 — conflict list, delete/Recycle Bin, remaining time, persistence (VM × app comparison)

Side-by-side sheets in `.state/p8/w6c-ref/review/cmp-*.png` (VM on the left, app on the right), real-app captures (private Xephyr, dark and light) in `app-captures/`, states rendered by the test in `app-render/`,
VM frames and logs in `shots/` and `logs/` (`incident.txt`, `vm_initial_state.txt`, `vm_final_state.txt`, `throttle_*.txt`).
Inspected by eye: the list page matches the VM in a 528 × 525 window, only ✕ and title without an icon, header, 13 px boxes with three states, 104 px rows, bold, footer, buttons and thin scrollbar;
they differ in font (the app's is narrower: the subtitle sentence wraps at a different point), the title bar tint and the exact shape of the scroll stroke.
Real run of the app (12 files with 5 identical, “Deixe-me decidir”, `Ignorar 5…` checked, 03 source only, 04 destination only, 05 both, Continuar): 03 replaced, 04 kept, 05 kept + `arq-05 (2).dat` with the source's content,
the rest intact — the same result on disk as the VM. Esc in the list returns to the three-option page (seen in capture 7).
Delete/Recycle Bin: same structure as the VM (`Reciclando 20.000 itens de bin1`, items/s graph, `Tempo restante` on the grid). Known differences: Windows shows the pause button here too (the engine only pauses the copy of one file — NOT REPLICATED),
libfm's Trash does not report bytes (the app shows only the count in `Itens restantes`, Windows `13.335 (52,0 MB)`), and the `Descoberto N itens (S)...` phase does not exist in the engine.
**Measurement incident (recorded):** to measure minutes/hours the guest disk was throttled with `virsh blkdeviotune windows11 sda --total-bytes-sec` (6 MiB/s → 0.5 MiB/s → 100 KiB/s → 30 KiB/s, `--live` only, initial value 0 restored). After ≈ 25 min in that regime the guest suffered a BSOD `UNEXPECTED_STORE_EXCEPTION (0x154)` and hung; it was restarted with `virsh reset` and came back without loss (fixtures removed, Recycle Bin emptied — it was empty, dark theme and `EnthusiastMode = 0` as at the start). Do not repeat limits below a few MiB/s for that long.

### Wave 7: reintegration of the two waves (single list × safety fixes)

Wave 6 (single list, Delete/Recycle Bin, remaining time) was developed before the §8 fixes and wave 7 merged them **without losing either**:
the three-option pages, the error page and the engine stay as in §8 (initial focus on `Ignorar`, focus = highlight, repeated Enter ignored, 400 ms shield, `error()` by severity,
800 ms threshold, `Cerca de 5 segundos`, 64 bits, `numberedName`, recursive count with a limit, minimized/destroyed window); the list, the time formatter and the Delete/Recycle Bin texts come from wave 6.
Wave 6 tests that expected the old behavior were **updated with justification** (not relaxed): `remainingTimeWording` (rows of 59/60 s → `60 segundos`, 75–119 s, 360/365 s: the grid measured on the VM
replaces the “rounded minutes” extrapolation), `estimateOfZeroAfterTheFirstOneMeansAlmostDone` (40 s → `45 segundos`, which is the measured step; the value near 2³² went from `29` to `30 minutos` because hours round up in 5 min steps, still in 64 bits) and three
new rows in `remainingTimeWording` near 2³² (32-bit arithmetic would give seconds).

**Single list: safety (same rule as the conflict pages).** It is a decision screen about overwriting; what Windows does with the keyboard in it **was NOT MEASURED**, so the app follows the safe rule:

* **Non-destructive initial focus:** opens with focus on `Cancelar`, nothing checked (the measured Windows has no known initial focus). An Enter/Space already typed when the page appears only cancels the operation; it never checks a box and never presses `Continuar`.
* **Nothing checked = skip** (measured: 7 and 11 with no box were kept). `Continuar` stays **enabled** with nothing checked, because on Windows it is always enabled (§4) — disabling it would be a divergence without a measurement; with no checks it equals “skip all” and never overwrites. Only the source box alone replaces; both = keep both; only the destination's or neither = skip.
* **400 ms shield** per new page (`ExplorerConflictDialog::kDefaultInputShieldMs`, the same counter and the same `setInputShieldMsForTesting`): clicks (including double click), Enter and Space that would land on the list right after the previous page closes are discarded; Esc, ✕ and navigation (Tab, arrows) are never held back.
* **Tab/Shift+Tab/Space/Enter act only on the focused control.** Order: source header, destination header, list, `Ignorar N…` (disabled without identical pairs: skipped), `Continuar`, `Cancelar`. Space checks/unchecks exactly the focused control. **Enter presses only the focused BUTTON** (there is no default button): on a box or on the list it does nothing, and it never reaches `Continuar` without focus on it; a held Enter does not repeat. Esc returns to the three-option page.
* **Focus = what is drawn = what Space checks, also inside the list:** the dotted ring marks the cell Space would change. If the focus arrived by mouse, if the row was hidden by `Ignorar N…` or if the cell left the visible area (mouse wheel), the first key only **brings the ring back** (and the cell into view); it does not check a cell the user cannot see. Tab into the list puts the ring on the first cell.
* **Destroyed/minimized window:** the list follows the same guarantees (heap + `QPointer`, restoring the minimized window); title count = number of rows in the list.
* **Gap:** the list carries the first-level files; those inside folders that merge keep arriving one by one (a one-row-per-file list, like the one-file page of §8), and the title “N Conflitos…” counts only the list's rows (the N of the three-option page, which includes the folders, may be larger). Esc in a one-row list after the user has already decided in the big list cancels the operation (it does not return to any page).

Tests (`tests/transferdlg`): `listPageOpensOnTheNonDestructiveButtonWithNothingMarked`, `keyboardNeverReplacesOnTheListWithoutAnExplicitChoice` (25 sequences of Tab/Shift+Tab/↑/↓/←/→/Enter, list of 12 and of 1 row: no box checked and all decisions = skip),
`spaceAndEnterActOnlyOnTheFocusedControl` (includes the positive control: checking the source with Space + `Continuar` with Enter = replace only that file), `spaceOnTheListActsOnlyOnACellWhoseRingIsDrawn`, `aClickOrKeyAimedAtThePreviousPageCannotMarkOrPressAnythingOnTheList` (shield; Esc/✕/Tab free; after the 400 ms the same click acts),
and through the real engine with the real list: `engineNeverOverwritesFromTheRealListWithoutExplicitMarks` (6 sequences: Enter, Space, Tab×4+Enter = `Continuar` without marks, Shift+Tab…, Esc: no destination file changes) and `engineReplacesFromTheRealListOnlyAfterAnExplicitMarkAndContinuar`.
`aMinimisedProgressWindowIsRestoredBeforeAConflictOrErrorPage` and `theProgressWindowDestroyedWhileAPageIsOpenCancelsWithoutAPageDeletedTwice` cover the list.

**Keyboard capture of the list (private Xephyr, XTEST only; dark and light, inspected by eye).** 3 files (`a.txt`/`b.txt`/`c.txt`, “NOVO” pasted over “ANTIGO”), “Deixe-me decidir”. Destination content afterwards: Enter alone on the freshly opened list (focus on `Cancelar`) → ANTIGO×3 (operation cancelled);
Tab×4 (source header, destination header, list, `Continuar`) + Enter → ANTIGO×3 (nothing checked: skips everything, the copy ends); Tab×5 + Enter (`Cancelar`) → ANTIGO×3; Shift+Tab×2 + Enter (lands on the list, Enter does not check) + Esc → ANTIGO×3;
Tab, **Space** (checks the source column), Tab×3, Enter (`Continuar`) → NOVO×3 (explicit choice, positive control). The focus ring appears on the focused control (header, list cell, `Cancelar`/`Continuar`) in both themes. The wave 6 mouse sequence was also repeated (12 files, `Ignorar 5…`, 03 source only, 04 destination only, 05 both, `Continuar`):
03 replaced, 04 and 05 kept, `arq-05 (2).dat` with the source, the rest intact, in both themes. Script and outputs: `.state/w7c-cap/` (`steps-key.py`, `steps-list.py`, `out-key-{dark,light}/`, `out-list-{dark,light}/`, `run-*.log`). libfm overlay of `p6-integration`: `diff -r` of the rebuilt source (pin 4294f29 + 3 patches) = identical, installed headers = source, no source newer than `libfm-qt6.so.17.0.0`.

### Known leftovers from wave 7's final review (F-07, F-08) — documented, **not** fixed

The guard “the second Replace on the same destination becomes Skip” (`replacedDestinations_`) and the decision key (source, destination) compare **clean paths in bytes**. Two consequences, both only with an explicit user **Replace** choice (no “Skip” is violated, no data disappears without having been checked):

* **F-07 — case-insensitive destination (mounted vfat/exFAT/NTFS).** `/a/x.txt` and `/b/X.txt` against `dst/x.txt` have different destinations in bytes but are the SAME file on disk: checking Replace on both rows of a **Move**, the second overwrites what the first just wrote (the first's source already left). A Replace decided on a one-row page or by “Substituir os arquivos” (`conflictDefault_`) also does not pass through the guard. Possible non-trivial fix: record the destination's `(st_dev, st_ino)` pair after each planned OVERWRITE (one `stat` per collision, on a filesystem that may be slow) — left for when there is a request.
* **F-08 — the same source twice, or two sources that are the same file.** A hand-built URI list with the same path 2× (or `/a/x.txt` and `/l/x.txt` with `l` → `a`) produces two rows with the SAME key; `QHash::insert` lets the LAST decision win (row 1 = Skip, row 2 = Replace ⇒ the engine's first request receives Replace). The identity is the path, not the inode. The normal interface never generates this. The second request (entry already moved) falls on the one-row list and never overwrites without asking.

Neither was changed (`explorertransferdialog*` is outside the scope of this fix).

## 10. w17: “Excluindo…” opens after ~1.2 s; Pause does not exist in deletion

The delete / recycle windows (“items” mode) wait 200 ms after libfm's `show()` (1.0 s): 1.2 s in total, within the 1.11–1.40 s measured (`w11-ref/5-excluindo`); error / conflict page and `showNow()` show immediately; copy / move do not change. “Itens restantes: N (size)” also in deletion (`DeleteJob` knows the bytes). **Pause** is not offered in deletion: libfm's `DeleteJob` has no pause point (patch 0002 only covers the copy of one native file) and the overlay does not change; Cancel works between items. Details, tests and gaps: `message-boxes.md` §11.9.
