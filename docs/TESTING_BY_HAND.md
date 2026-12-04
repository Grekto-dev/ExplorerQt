# Hand-testing ExplorerQt

This guide walks you through opening the app and checking by hand what the
automated tests cover. Nothing here changes Cinnamon, the default folder
handler or MIME associations. The app uses its own identity and configuration.

## 1. Open the right build

The `explorerqt` shortcut in `~/.local/bin` points to the root checkout, which
**has not yet been rebuilt** with phase 3. To see the new dialog, run from the
built worktree (or from the root after building):

```bash
cd /home/pedro/win11-explorer-qt/.state/worktrees/transfer-dialog
./scripts/run.sh /tmp/explorer-teste
```

`run.sh` first checks that the private libfm-qt library is the one from the
build. If the build is missing: `./scripts/build.sh Debug` (about 5 min).

## 2. Prepare test files (only under /tmp, disposable)

```bash
mkdir -p /tmp/explorer-teste/origem /tmp/explorer-teste/destino
# a large file, so there is time to use the controls (3 GiB; needs >= 7 GiB free)
dd if=/dev/urandom of=/tmp/explorer-teste/origem/grande.bin bs=1M count=3072 status=progress
# a file with an odd name, for the names test
touch "/tmp/explorer-teste/origem/x<b>negrito</b>&amp;.txt"
```

## 3. Script (note what you see; "ok" or what differs)

**Copy and dialog controls**
1. Copy `grande.bin` (Ctrl+C) and paste it into `destino` (Ctrl+V). The dialog
   should show the title `N% concluído` (N% complete), a light-blue bar, and ⏸
   next to the ✕.
2. Click ⏸. The button stays disabled on "Pausando…" (Pausing…) until the
   backend confirms.
   **Known limitation:** the confirmation only arrives when glib finishes a
   block of up to 2 GiB, so it can take several seconds (on Windows it was
   < 1 s).
3. Paused: title `Pausado - N% concluído` (Paused - N% complete), yellow bar, ▶.
   Click "Mais detalhes" (More details): the dialog grows; check the graph,
   Nome (Name), Tempo restante (Time remaining; "Calculando…", Calculating…),
   Itens restantes (Items remaining).
4. Click ▶ and confirm that progress moves again up to 100%.
5. Repeat, pause and cancel with ✕: `Cancelando - N%` (Canceling - N%) should
   appear **without** asking for confirmation, and the window goes away when
   the job ends; the partial file at the destination is removed.
6. Try Tab/Enter/Esc with the dialog focused: Tab shows a focus ring on the
   buttons, Enter does not trigger the ✕, Esc cancels once.

**Hostile names:** copy the file `x<b>negrito</b>&amp;.txt` and hover over the
dialog summary: the text must appear literally, without bold.

**Selection and drag:** in a folder with several items, test click, Ctrl+click,
Shift+click, rubber-band selection and dragging to another folder/tab.

## 4. What to report back
- Screenshots (the dialog in the 4 states is worth more than a description) and
  differences from the real Windows Explorer.
- Any hang, window that does not close, or partial file left behind.
- The pause ACK delay on files of different sizes (256 MiB, 1 GiB, 3 GiB), with
  a stopwatch.

## 5. Cleanup
```bash
rm -rf /tmp/explorer-teste
```
