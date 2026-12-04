# Common file dialog — logic core (`explorerfdcore`) and CLI (`explorerfdcli`): decided rules

Author: Grekto. Batch FD-1 + FD-5 (branch `phase8/w31-core`). Code source: `pcmanfm/explorerfdcore.{h,cpp}`, `pcmanfm/explorerfdcli.{h,cpp}`; tests: `tests/filedialog/tst_fdcore.cpp`
(`fd-core`), `tests/filedialog/tst_fdcli.cpp` (`fd-cli`), `tests/test_cli.py` (`cli-boundary`).
Convention: **MEASURED** = seen on the VM's pt-BR Windows 11 (`.state/p8/w31-ref/`, the folder and file are given in parentheses) · **CHOICE** = Linux rule decided here
(Windows does something else or nothing was measured) · **INFERRED** = my deduction, not measured · **UNCERTAIN** = I don't know.
The core only uses QtCore and **decides nothing about appearance**: it returns the *type* of what was typed (`Typed`) and, when measured text exists, the message in `Resolved::reason`
(`QCoreApplication::translate("ExplorerFileDialog", ...)`, source language pt-BR). The footer (FD-2c) is what shows the box.

Windows pt-BR strings are quoted as measured; the English meaning follows in parentheses where needed.

## 1. Flow expected by the footer / the shell

```
field text ─ typedNamesForMode(text, mode) ─> names
name ─ resolveTypedWithSuffix(...)   (Save)   or  resolveTyped(...)  (Open)   ─> Resolved
   ExistingFolder → navigates (field clears)     Wildcard → navigates to `path` and applies `filterToApply` (filterFromWildcard) until the user changes the filter
   File → goes to commit                         Missing*/Invalid*/TooLong/NotAllowedHere → box with `reason` (1st line of the box = what was typed, MEASURED)
   Remote → "checking…/not supported"; never "does not exist"
final paths ─ commit(finalPaths, confirmations, mode, accept, confirmOverwrite, fs) ─> Result
   Accepted → returns `paths` (in orderForReturn order)       Refused → box with `reason`
   NeedsConfirmation / Changed → asks (Yes/No, **No** is the default, MEASURED) about `toConfirm`, stores `Confirmation{path, lstat at the moment of the question}`, calls commit again
   Error → nothing was decided (inconclusive Fs / empty list): do not accept
```

Return order (**MEASURED**, `extras`): with 3 items selected the field shows `"apresentacao.pptx" "a.txt" "açúcar e café.txt"` (the **focused item first**, then the others in
list order; all in quotes), but COM returned `a.txt`, `açúcar e café.txt`, `apresentacao.pptx` (**list order**). Hence: `selectionFieldText(selectionInListOrder, focusIndex)`
builds the field text; **if the user did not edit the field**, the footer calls `orderForReturn({}, selection)` (list order); if edited, `orderForReturn(typedNames, selection)` (typed order,
no repeats). The frozen API of `orderForReturn` does not know whether the field was edited: that decision belongs to the caller.

## 2. Typed names

| Rule | Class | Source / reason |
|---|---|---|
| Only spaces or empty → `Empty` (nothing happens, no message) | MEASURED | `round2/C`: `   ` and empty + Enter |
| Spaces at the ends are trimmed; **only U+0020** (tab/newline are control characters → `InvalidName`) | CHOICE | Windows trims spaces and trailing dots (`nome. ` → `nome`); here the trailing dot is a valid name |
| Without quotes: the whole text is **one** name, spaces included (`a b.txt`) | MEASURED (`açúcar e café.txt` in the field) + doc | |
| With quotes: each name in quotes, separated by spaces (`"a b.txt" "c.txt"`) | MEASURED | `extras` |
| Quote **inside** a name: doubled (`"a""b"` = `a"b`), like CSV | CHOICE | on Linux `"` is a valid name character; Windows does not even allow it |
| Unbalanced quotes, text outside the quotes (`"a" b`, `"a"b`, `a"b`) → `ok=false` | CHOICE | ambiguous; the caller shows the invalid-name box or treats it as a single name |
| `""` (empty name in quotes) is discarded | CHOICE | |
| More than 10,000 names → `ok=false`; `Policy::maxTypedNames` (1000) applies in `resolveTypedList` (→ `TooLong`) | CHOICE | against pasting huge text |
| **Without multi-selection**, `"a.txt" "b.txt"` is **one** name (the whole text, quotes and all) → `Arquivo não encontrado.` (File not found.) | MEASURED | `round2/C-mensagens-salvar2`; `typedNamesForMode` |
| A single name in quotes (`"a.txt"`) without multi-selection: the quotes disappear | CHOICE | not measured |
| Field with 1 selected item shows the **plain name**, without quotes | MEASURED | `folder-light` (the `Pasta:` (Folder:) field receives only the name) |

## 3. `resolveTyped`: what each text becomes

Order of decisions (nothing touches the filesystem before passing through 1-6): 1 empty → 2 hostile characters → 3 URL/remote → 4 `~`/variables → 5 size → 6 normalization + components + wildcard
→ 7 remote mount (`Environment::isRemoteMount`) → 8 `lstat`/`stat` with a deadline.

| Input | Result | Class | Note |
|---|---|---|---|
| existing folder name (Open or Save) | `ExistingFolder` (navigate, the field clears) | MEASURED | `Documentos` (Documents) + Enter navigates, no message; `Policy::folderTypedInOpenNavigates=false` → `NotAllowedHere` only in Open |
| link to a folder | `ExistingFolder`, `path` = the **link** (the last component is never resolved) | CHOICE / SECURITY §6.3 | the view also shows a link-to-folder as a folder |
| existing file | `File` | MEASURED | |
| name that does not exist, parent exists, mode `AnyFile` or Save | `File` (new file) | MEASURED (Save `novo-sem-ext`) | |
| name that does not exist, parent exists, `ExistingFile(s)` | `MissingFile`, text `Arquivo não encontrado.` + `Verifique o nome do arquivo e tente novamente.` (File not found. Check the file name and try again.) | MEASURED | `Policy::missingFileInOpenIsAnError` |
| the **parent** does not exist (or is a file) | `MissingFolder`, `O caminho não existe.` + `Verifique o caminho e tente novamente.` (The path does not exist. Check the path and try again.) | MEASURED | `naoexiste\sub`; in Save too (`x\y.txt`) |
| folder name with a trailing `/` that is not a folder | `MissingFolder` | CHOICE | |
| `*` or `?` in the last component | `Wildcard`: `path` = folder where to apply, `filterToApply` = the pattern | MEASURED | `a?b`, `a*b`, `*.txt` filter the list, no message; **the filter persists when navigating** (`*.log` + Enter, then entering `Imagens` (Pictures): `Nenhum item corresponde à pesquisa.` (No items match your search.)): it is view state (FD-2b), the core only delivers `filterFromWildcard` |
| `pasta/*.md`, `/abs/*.md` | `Wildcard` with `path` = `pasta` | CHOICE | navigates and filters; nonexistent folder → `MissingFolder` |
| wildcard in a folder of the path (`*/x`) | `InvalidName` | CHOICE | |
| wildcard in “Select folder” | `NotAllowedHere` | CHOICE | not measured |
| `Policy::allowWildcards=false` | `*` and `?` are normal characters | CHOICE | |
| relative (`a.txt`, `sub/x`) | relative to the current folder | MEASURED (`Imagens` navigates) | empty/relative current folder → `NotAllowedHere` |
| `..` and `.` | **lexical** normalization (`link/..` is the *link's* parent) | CHOICE | it is what the trail shows; never above `/` |
| `~` and `~/x` | home folder (`Environment::homeDir`, else `QDir::homePath()`) | CHOICE | `~usuario` (`~user`) is **not** expanded (stays a relative name) — §6.8 |
| `$VAR`, `${VAR}`, `%VAR%` | only with `Policy::expandEnvVars=true` (default **false**); an undefined variable stays literal; a value with a control character → `InvalidName` | CHOICE | §6.8; `%VAR%` exists because Windows (`%USERPROFILE%`) uses it |
| `file:///x`, `file://localhost/x` | local path (decoded; `%00` → `InvalidName`) | CHOICE | |
| `file://outro/x`, `sftp://…`, `smb://…`, `https://…`, `trash:///…`, `//host/x` | `Remote` (phase 1: not supported, **nothing is queried**) | CHOICE | coordinator's decision: no remotes; Windows UNC (`\\srv\x`) is **not** recognized: it is a name with backslashes |
| path inside a remote mount (`Environment::isRemoteMount`) | `Remote` with no system call at all | SECURITY §6.5 | Windows hung for 4–5.5 s on the UNC (MEASURED, `round2/C-mensagens-salvar2`); here it never hangs |
| inconclusive `Fs` (deadline exceeded, I/O error) | `Remote` (“Não foi possível verificar este local a tempo.” (Could not verify this location in time.)) | SECURITY §6.5 | **never** `MissingFile` |
| FIFO, socket, device (also through a link) | `NotAllowedHere` | SECURITY | opening a FIFO blocks the reader; writing to a device is dangerous |
| broken link | Open: `MissingFile`; Save: `NotAllowedHere` | SECURITY | writing *through* a broken link creates the target somewhere else |
| file where a folder is wanted (folder mode) | `NotAllowedHere` (“Selecione uma pasta, não um arquivo.” (Select a folder, not a file.)) | CHOICE | |
| nonexistent folder in folder mode | `MissingFolder` | CHOICE | not measured |
| `Nome` (Name) in folder mode that is an existing folder | `ExistingFolder`; the footer **accepts** (it is the answer) | INFERRED | |

### 3.1 Names: Windows refuses, Linux accepts (and what we did)

| Text | Windows (MEASURED, `round2/C`) | Here (Linux) |
|---|---|---|
| `a<b`, `a>b`, `a"b`, `a\|b` | `O nome do arquivo não é válido.` (The file name is not valid.) | **valid** (`File`) |
| `a:b` | `Unidade a: não existe.` (Drive a: does not exist.) | **valid** |
| `a?b`, `a*b` | filters the list | **filters the list** (same; `*` and `?` are wildcards, a name with them cannot be created through the field) |
| `CON`, `prn` (reserved) | `Este nome de arquivo está reservado…` (This file name is reserved…) | **valid** |
| `...` | `O nome do arquivo não é válido.` | **valid** |
| `nome. ` (trailing dot/space) | accepted, trimmed to `nome` | spaces trimmed; the **dot stays** (`nome.` is a name) |
| `a/b.txt` | `O nome do arquivo não é válido.` | it is the **path** `a/b.txt` (folder `a` + file): `MissingFolder` if `a` does not exist |
| `x\y.txt` | `O caminho não existe.` (The path does not exist.) | **one name** with a backslash (valid) |
| 256 × `a` + `.txt` | `A sintaxe do nome do arquivo, do nome do diretório ou do rótulo do volume está incorreta.` (The syntax of the file name, directory name or volume label is incorrect.) | `TooLong` with the **same text**; the limit is **255 UTF-8 BYTES per component** (not 255 characters) and `Policy::maxPathBytes` = 4096 in total |
| `RELATORIO.TXT` and `relatorio.txt` exists | `Confirmar Salvar como` (Confirm Save As)… with the **existing name in lowercase** | **another file**: no question, creates `RELATORIO.TXT`. On a case-insensitive filesystem (vfat, exfat, ntfs, ext4 casefold) `lstat` finds the same file and the question appears with the **typed** name (the real name would require listing the folder: INFERRED, not done) |
| control character (NUL, `\n`, tab, DEL, C1), line/paragraph separators U+2028/9, bidi (U+202A-E, U+2066-9, U+200E/F, U+061C), U+200B, U+FEFF, other format characters, lone surrogate | not measured | `InvalidName` with `O nome do arquivo não é válido.`; **ZWNJ/ZWJ (U+200C/D) are accepted** (emoji, Persian); same rule as `explorerSafeText` |
| `.` and `..` as a new file name | — | never arrive (normalization resolves them); `validComponent` refuses them |

## 4. Default extension (`withDefaultSuffix`, `resolveTypedWithSuffix`)

MEASURED (`save-light`, `round2/C`; filter `Documentos de Texto (*.txt)` (Text Documents), default extension `txt`):
- `novo-sem-ext` + Enter → `novo-sem-ext.txt`; `CON` → `CON.txt` (accepted); `con.txt` stays `con.txt`; `...` → `....txt` (pure concatenation, 3 dots + `.txt`).

Implemented rule: **only appends when the last component has no extension** — extension = what comes after the last dot and is not empty. Hence: `a` → `a.txt`; `...` → `....txt` (MEASURED);
`nome.` → `nome..txt` (INFERRED: same concatenation as `...`); `a.md` stays `a.md` (INFERRED: known Windows rule, **not measured** on this VM); `.bashrc` stays (CHOICE: extension `bashrc`);
`a.d/b` → `a.d/b.txt` (a folder's dot does not count); `x/` (folder) does not change. Not measured: the effect of “Todos os arquivos (\*.\*)” (All files) and of changing the “Tipo:” (Type:) filter on the extension (**UNCERTAIN**;
the `NameFilter* current` parameter exists in the frozen API and **has no effect**). A suffix with `/`, control or bidi is ignored (SECURITY). A leading dot is discarded (`.txt` = `txt`).
An existing folder **navigates** and does not become `Documentos.txt` (MEASURED); if `nome` + suffix is an existing **folder** → `NotAllowedHere`; the name may exceed 255 bytes with the suffix → `TooLong`.

## 5. Overwrite and `commit`

| Situation | `overwritePolicy` | Class |
|---|---|---|
| does not exist | `No` | |
| regular file | `AskUser` (Yes/No, **No** default and with focus, Enter = No; title `Confirmar Salvar como`; text `X já existe.` / `Deseja substituí-lo?` (X already exists. / Do you want to replace it?)) | MEASURED |
| **read-only** file | `AskUser` (same question, no extra warning) | MEASURED (`somente-leitura.txt`) — on Linux the caller may fail to write; the write is theirs |
| link to a regular file | `AskUser` | CHOICE |
| folder, link to a folder, FIFO, socket, device, broken link, link to a FIFO | `Refuse` (even with confirmation turned off) | SECURITY |
| inconclusive `Fs` | `Refuse` | SECURITY |
| confirmation turned off (`DontConfirmOverwrite`) | regular file → `No` | |

`commit` (the final step, SECURITY §6.2): re-reads `lstat` of **each** path at the last instant; in Save, a file that exists and requires a question only passes if there is a `Confirmation` of that path
whose identity **(dev, ino, mtime in ns, type)** is still equal (`sameIdentity`); otherwise it returns `Changed` (changed after the Yes: asks again) or `NeedsConfirmation`. `Refused` if something is a folder/
device/FIFO (and in Open if the file vanished, is a folder, FIFO or broken link; in folder mode if it is not a folder). `Error` with inconclusive `Fs` or an empty list or a non-absolute path. One bad path refuses
**everything** (nothing partial). The dialog **does not open or create** the file: between `commit` and the write there is still a window (documented; whoever writes uses `O_EXCL`/atomic rename).

## 6. Real filesystem (`Fs::real()`)

`statx(AT_SYMLINK_NOFOLLOW)` in a detached `pthread` with a deadline (default 1500 ms, `setRealFsTimeoutMs`); exceeded → `inconclusive` / `Listing::timedOut`, the caller **never** waits for the hang.
A path in a remote mount (`Environment::isRemoteMount`) does not even create a thread. `ENOENT/ENOTDIR/EACCES/ELOOP/ENAMETOOLONG/EPERM/EINVAL` = “it is not there” (an answer); other errors (`EIO`, `ESTALE`,
`ETIMEDOUT`…) = inconclusive. `FileFacts::targetType/danglingLink` (an addition to L0) say where the link points. `readable/writable` by `access()` (real uid; UNCERTAIN with ACLs/capabilities).

## 7. CLI `explorerqt --file-dialog`

Contract: `explorerqt --file-dialog open|open-multiple|save|folder [--title T] [--dir D] [--name N] [--filter F] [--selected-filter F] [--default-suffix S] [--no-confirm-overwrite]
[--hide-filter-details] [--accept-label L] [--parent-xid N] [--remember-key K] [--multiple] [--print0|--json] [--help]`; `--opt=value` also works; the value of `--opt value` is **always** the next argument (even if it starts with `-`).
Output: one path per line; `--print0`: separated by NUL; `--json`: `{"accepted":true,"files":[...],"filter":"..."}` (cancelled: `{"accepted":false,"files":[],"filter":""}`).
**Exit code: 0 chose · 1 cancelled · 2 usage error.** A path with `\n`/`\r` in line mode is not representable: nothing on stdout, a message on stderr, code 2 (use `--print0`/`--json`).
Limits: 64 arguments; `--title` 1024 and `--selected-filter` 1024 characters; `--accept-label` 128; `--default-suffix` 32 (no `/` or control); `--dir`/`--name` 4096 bytes; `--filter` 16384 bytes;
`--parent-xid` 1..4294967295 (decimal or `0x…`). Refuses: repeated option, unknown option, option without a value, value on an option without a value (`--json=1`), a stray `--`, a stray word after the mode,
`--json` with `--print0`, `--multiple` outside `open`. No mode: usage error. Options that make no sense in the mode (`--default-suffix` outside `save`) are **ignored** (adapters send the same request to
all modes).
No side effects: it exits in `main()` **before** `PCManFM::Application` (does not register the D-Bus service, does not forward to the primary instance, does not write history, recents or favorites; from the profile it only READS
`settings.conf`);
`rememberLastFolderPerCaller=false`. **The only write: the window memory, only with `--remember-key K`** (K: letters, digits and `-_.{}:`, 1..80, does not start with `-` or `.`; otherwise a usage error, code 2):
`Environment::storageDir` points to the profile folder (`--profile NAME`, default `default`) and `file-dialog-windows.json` stores, per key, size/position, pane width and the widths of the dragged columns
(§1.2 of `file-dialog-compare.md`); without the option, `storageDir` stays empty and nothing is remembered. The folder is NEVER created by the CLI. A usage error is detected **before** creating any Qt object (does not open a display).
Language: `EXPLORERQT_LANG`, else the language saved in `[UI] Language` of the default profile's or the `--profile`'s `settings.conf` (read only: nothing is created or written), else the system locale (C/POSIX or no catalog = English); `pt*` uses the source language. Applies to `explorerqt --file-dialog` (the portal backend calls the CLI).
Tests without a GUI: `setDialogRunnerForTesting` (C++) and, only with `EXPLORER_TEST_HOOKS`, `EXPLORERQT_FD_TEST_SCRIPT` / `EXPLORERQT_FD_TEST_DUMP` (real process, `tests/test_cli.py`).
