<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Debug round 6 — QA 2 findings (w41): what was fixed, what is by design, what is left for a decision

Source: `.state/p8/w41-qa2/INDEX.md` (installed app 0.2.0-e02d82f). Each item was confirmed in the code of branch `phase8/w42-qa` before any change.

## Fixed (with a test that fails without the fix)

| Item | Cause | Fix | Test |
|---|---|---|---|
| F1 Sort by Type | libfm compares the mime description; the column shows `explorerTypeText` | `ExplorerFolderProxy::lessThan` compares the column text (cache per suffix, cleared on every `sort()`), with the same rules as libfm for folders first / hidden last / tie-break by name | `explorer-sort-type` (equivalence in both directions, 4 combinations; 20 000 rows: 317 ms → 332 ms of thread CPU, limit 2x) |
| F2 Open in Terminal | the default `xterm` does not exist on most desktops; no fallback | `explorerChooseTerminal`: the configured one, if it exists in PATH (absolute entries); otherwise the first installed of x-terminal-emulator, gnome-terminal, konsole, xfce4-terminal, mate-terminal, lxterminal, qterminal, alacritty, kitty, xterm; none installed: a readable message box. The user's configuration is never rewritten | `explorer-terminal` (controlled PATH, fake programs, isolated `XDG_DATA_DIRS`: no real terminal runs) |
| V1 Ascending/Descending | the actions were checkable in a group but had an icon, and the menu style draws the icon in place of the mark | icons removed from the `.ui`; the active direction uses the same mark as the active column | `explorer-sort-menu` (popup pixels: light/dark, LTR/RTL, DPR 1/1.5/2) |
| V4 mnemonics without Alt | only the "classic" menus had `MnemonicStyle`; the others always underlined | `ProxyStyle` returns `SH_UnderlineShortcut = 0` for a `QMenu` without the `explorerShowMnemonics` property; an application filter sets the property on the popup's first `KeyPress` and clears it on close | `explorer-sort-menu` (`menusShowNoMnemonicUnderlineUntilAKeyIsPressed`) |
| T1/T3 GLib errors | "Error opening directory '…': Permissão negada" (untranslated GLib text from the system catalog) and "Erro ao unir o arquivo" (GLib's "Error splicing file", without the file) | `ExplorerTransferFormat::glibError` recognizes the texts in English and in GLib's language (it asks GLib's own catalog) and rewrites them: "Não foi possível abrir a pasta “x”: …" (Could not open the folder “x”: …) / "Não foi possível copiar o arquivo “y”: …" (Could not copy the file “y”: …) | `explorer-transferdlg` (3 slots) |
| T2 restore from Trash | the summary and the Compare list used the name of the "directory" of `trash:///x` (`trash:` and `/`) | "Lixeira" (Trash) in both (`ExplorerTransferDialog::conflictFolderName`) | `explorer-transferdlg` |
| T5 de/ja | de: "Smooth Scrolling deaktivieren"; ja: the Downloads row of the side pane had no message in the `ExplorerNav` context (literal without `QT_TRANSLATE_NOOP`) | German translation fixed; the side pane's `Downloads` enters the catalog (each language's translation is the one from the Home tile) | `i18n-catalogues` |
| V3 Arabic "x 48 48" | the "x" is a strong LTR run between weak digits | in RTL the size becomes an LTR isolate (U+2066 … U+2069) | `explorer-sort-menu` |

## Not a defect (design measured in the VM)

* **F3, Restore/Empty Recycle Bin buttons**: they exist, but the bar only shows them at width ≥ 1372 px with one item selected (measured: 129 + 190 + 217 px of the three buttons + the others); below that, the Windows overflow rule moves them to the `···` menu (`trashButtonsGoToTheMenuInTheirOwnOrderWhenNarrow`). The QA window was ~1120 px. With an empty Recycle Bin the buttons do not exist (measured).
* **T4, Empty Trash with one item**: the box "Excluir Arquivo / este arquivo" (Delete File / this file) with "Local original" (Original location) is the measured Windows box for a one-item Recycle Bin (`message-boxes.md`, "Recycle Bin item (Delete / Empty with 1)"). With 2 or more items the text is "todos os itens" (all the items) / "estes N itens" (these N items).
* **T6, 256-character name in the file dialog**: the name is already shortened with an ellipsis (64 characters + "…"); the text "A sintaxe do nome do arquivo, do nome do diretório ou do rótulo do volume está incorreta." (The file name, directory name, or volume label syntax is incorrect.) is the MEASURED one and does not name any product (`tst_fdcore`/`tst_fdfooter` pin it). Changing the sentence is the owner's decision.
* **T7, Save without a name**: Windows keeps **Save enabled** with the field empty (`.state/p8/w31-ref/save-light/02-sem-nome.png`); the app does the same and does not warn. Not measured: whether Windows warns. It was not disabled.
* **V5, clock icon** in the conflict/permission dialog: it is the title icon of the Windows file operations dialog ("Substituir ou Ignorar Arquivos", Replace or Skip Files, `transfer-dialog.md`), drawn by the app.

## For the owner's decision — Recycle Bin columns (Local original, Data de exclusão)

**Decided and done in wave 45** (option (b) below, without touching libfm): see `trash-columns.md`. The text that follows is the original study.

Windows shows Nome (Name), Local original (Original location), Data de exclusão (Date deleted), Tamanho (Size), Tipo (Type), Data de modificação (Date modified). In the app:

* **Data de exclusão**: libfm already reads `trash::deletion-date` (`FileInfo::dtime()`, `ColumnFileDTime`, hidden by default and with libfm's "Deleted" header). It can be shown only in the Trash without touching libfm: display the column by default in `trash:///`, format it with `explorerDateText`, header "Data de exclusão" (a text that already exists in the Sort menu). Cost: zero outside the Trash.
* **Local original**: `trash::orig-path` is NOT read by libfm (`defaultGFileInfoQueryAttribs` only asks for `trash::deletion-date`; `FileInfo` does not keep the attribute). Two ways out: (a) a libfm patch (attribute in the query + field + column) — rejected by rule; (b) reading in the app, a single asynchronous enumeration of `trash:///` with `standard::name,trash::orig-path` kept in a name → path map and queried by `ExplorerFolderProxy::data` (the `ColumnFileOwner` column would serve as the carrier, with its own header and sorting only in the Trash). Cost: O(items) once per Trash load, nothing in an ordinary folder.
* The Trash column order (Nome, Local original, Data de exclusão, Tamanho, Tipo, Data de modificação) and the per-folder persistence (w26) need a `trash:///`-specific rule. Not applied in this round: it requires a test with the live private Trash (`tests/nav/run-trashlive.sh`).
