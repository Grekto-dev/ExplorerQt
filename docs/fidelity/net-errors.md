# Navigation, network and mount errors — the measured Windows 11 boxes (Wave 8, batch L4)

Author: Grekto. Code: `pcmanfm/explorerneterrors.{h,cpp}` (pure mapping + `Presenter`), call sites in `tabpage.cpp` (`onFolderError`, `chdir`, `noteTypedPath`, `enterComputer`), `mainwindow.cpp` (`onPathEntryReturnPressed`, `onPathBarChdir`), `explorerstyle_nav.cpp` (`mountOp`), `explorercomputersource.cpp` / `explorercomputerpage.{h,cpp}` (mount / eject). Tests: `tests/neterrors/` (`tst_neterrors`; CTest `neterrors-dpr-{1,1.5,2}` and `neterrors-textfit-dpr*-font*`).
Measurements (pt-BR Windows 11 VM, 100 %, outside Git in `.state/p8/`): **M-D** (`w8-ref/M-D/RESUMO.md`: `C:\naoexiste`, `a|b`, `\\servidor-inexistente\x`), **1-pasta-sem-acesso** (`w11-ref/`), **M-C** (`w8-ref/M-C`: "Pasta em Uso" (Folder In Use)), **7-erros-excluir-colar** (`w11-ref`: "Arquivo em Uso" (File In Use)). Box engine: `ExplorerMessageBox` (`message-boxes.md`).

Convention: **MEASURED** = captured on the VM · **INFERRED** = the most likely Windows text, with no measurement (`BoxSpec::inferred == true`; list below). The Windows text comes from the measured one, **even when it mentions the product** ("O Windows não pode localizar …" (Windows can't find …)): it is measured Windows text, not app text. The Windows texts are quoted in the pt-BR of the measured VM; the English (en-US) equivalents are given after the table in §2.

## 1. Defect fixed

`tabpage.cpp` showed for a folder without permission an **inferred** text ("Local não disponível" (Location is not available) / "%1 não está acessível. Acesso negado." (%1 is not accessible. Access denied.), OK only) that **does not match** the measured one. Now the box is the measured one (title = folder name; "No momento, você não tem permissão para acessar esta pasta." (You don't currently have permission to access this folder.); "Clique em Continuar para obter acesso permanente a esta pasta." (Click Continue to permanently get access to this folder.); [Continuar][Cancelar]). The breadcrumb kept the path that failed when the folder had information but did not list (permission denied): the return to the previous path (C05) only applied to a folder without information.

## 2. The boxes (text, buttons, default, Esc)

Engine profiles: "light" = `Appearance::Light` (the box does not darken, as on Windows: MEASURED the same light/dark). "In Use" follows the app theme (M-C).

| box | title | instruction / text | buttons (default · Esc) | icon | status |
|---|---|---|---|---|---|
| **Path not found** (`PathNotFound`) | `Explorador de Arquivos` | `O Windows não pode localizar '<digitado>'. Verifique a ortografia e tente novamente.` (straight single quotes; echo of what was typed, including `a\|b`) | `OK` (default · Esc) | error (orange circle, white X) | MEASURED (M-D: `C:\naoexiste` and `a\|b`, one line, Esc closes) |
| **No permission** (`NoPermission`) | folder name (without path) | blue instruction `#003399` "No momento, você não tem permissão para acessar esta pasta." + "Clique em Continuar para obter acesso permanente a esta pasta." | `Continuar` (shield icon; default) · `Cancelar` (Esc) | warning (yellow triangle) | MEASURED (1-pasta-sem-acesso, 352×185: wraps the text column at 280 px) |
| **Network error** (`NetworkError`) | `Erro de rede` | blue instruction "O Windows não pode acessar <digitado ou URI>" + "Verifique a ortografia do nome. Caso contrário, pode ocorrer um problema na rede. Para tentar identificar e resolver problemas de rede, clique em Diagnosticar." + expander `Ver detalhes` (collapsed) → `Código de erro: 0x80070043` / `O nome da rede não foi encontrado.` | `Diagnosticar` (default) · `Cancelar` (Esc) | none | MEASURED (M-D, `\\servidor-inexistente\x`). Code `0x80070043` MEASURED for a nonexistent host; `0x80070035` ("O caminho da rede não foi encontrado.", text MEASURED in "Restaurando Conexões de Rede" (Restoring Network Connections)) for the others: **code INFERRED** |
| **Folder in Use** (`FolderInUse`, GIO `BUSY` on open) | `Pasta em Uso` | "A ação não pode ser concluída porque o arquivo ou a pasta está aberto em outro programa." + "Feche o arquivo ou a pasta e tente novamente." + name | `Tentar novamente` (default; reopens the folder) · `Cancelar` (Esc) | warning | text MEASURED (M-C, when renaming); **applying it to "open folder" is INFERRED** |
| **Eject in use** (`DeviceInUse`, `BUSY` on eject) | `Problema ao Ejetar Dispositivo de Armazenamento em Massa USB` | "Este dispositivo está em uso no momento. Feche todos os programas ou janelas que possam estar usando o dispositivo e tente novamente." | `Tentar novamente` (default; ejects again) · `Cancelar` (Esc) | warning | **INFERRED** (from memory; the VM's only optical drive is the system media) |
| **Location not available** (`Unavailable`, volume not mounted / gone) | `Local não disponível` | "<local> não está acessível." | `OK` | error | **INFERRED** (the classic Windows sentence; the measured text is the permission one) |
| **Generic** (`Generic`) | `Explorador de Arquivos` | "O Windows não pode acessar '<local>'." + the GIO message (English) as detail | `OK` | error | **INFERRED** (no measured equivalent) |

En-US (Windows 11): "You don't currently have permission to access this folder." / "Click Continue to permanently get access to this folder." [Continue][Cancel] (text given by the product owner); "Windows can't find '%1'. Check the spelling and try again." (title `File Explorer`); `Network Error` / "Windows can't access %1" / "Check the spelling of the name. Otherwise, there might be a problem with your network. To try to identify and resolve network problems, click Diagnose." / `See details` → `Error code: 0x80070043` / `The network name cannot be found.` [Diagnose][Cancel] (the en of "Ver detalhes" / "Ocultar detalhes" is "See details" / "Hide details": INFERRED); `Folder In Use` / "The action can't be completed because the folder or a file in it is open in another program." / "Close the folder or file and try again." [Try Again][Cancel]; `Problem Ejecting USB Mass Storage Device`; `Location is not available`. Catalog: `tools/i18n/en_catalog.py`, context `PCManFM::ExplorerNetErrors` (the two old entries of `PCManFM::TabPage` stay in the `.ts` unused).

## 3. GIO → box mapping (`ExplorerNetErrors::boxFor`)

"remote" = scheme `smb cifs sftp ssh ftp ftps dav davs http https nfs afp network`. Operation: open folder (`Navigate`), mount (`Mount`), eject (`Eject`). Only `Navigate` undoes the tab's navigation (the "goes back" column).

| GIO error (domain, code) | context | box | Windows code | goes back |
|---|---|---|---|---|
| `NOT_FOUND` | local, open | Path not found | — | yes |
| `INVALID_FILENAME`, `FILENAME_TOO_LONG`, `INVALID_ARGUMENT` | local, open | Path not found (the measured `a\|b`) | — | yes |
| `NOT_DIRECTORY` | local, open | Path not found (**INFERRED**: Windows would open the file) | — | yes |
| `PERMISSION_DENIED` | open (local or remote) | No permission | — | yes |
| `PERMISSION_DENIED` | mount / eject | Generic | — | no |
| `NOT_FOUND`, `NOT_DIRECTORY`, `INVALID_*` | remote | Network error | `0x80070043` | yes |
| `HOST_NOT_FOUND`; resolver `NOT_FOUND` | any | Network error | `0x80070043` (MEASURED) | yes |
| `TIMED_OUT`, `HOST_UNREACHABLE`, `NETWORK_UNREACHABLE`, `CONNECTION_REFUSED`, `NOT_CONNECTED`, `BROKEN_PIPE`, `PROXY_*`; resolver `TEMPORARY_FAILURE` | any | Network error | `0x80070035` (inferred) | yes |
| `NOT_MOUNTED` (the mount failed) | remote | Network error | `0x80070035` | yes |
| `NOT_MOUNTED`, `NOT_FOUND` (mount) | local | Location not available | — | yes (open) |
| `FAILED` | remote | Network error | `0x80070035` | yes |
| `FAILED` | local | Generic | — | no |
| `BUSY` | open / mount | Folder in Use | — | yes (open) |
| `BUSY` | eject | Eject in use | — | no |
| `CANCELLED`, `FAILED_HANDLED` | any | **nothing** (the user cancelled the password / already handled); navigation still goes back | — | yes |
| `IS_DIRECTORY`, `NOT_SUPPORTED`, `TOO_MANY_OPEN_FILES`, others, another domain | any | Generic | — | no |

A mount error during navigation (`NOT_MOUNTED` → the app mounts the location's volume) now uses a **non-interactive** `MountOperation` and reads the error from the `finished` signal: libfm stops opening its own English "Error" box (before: two boxes, its own and the app's). GIO's passwords and questions still appear (they are signals of the operation, not of the interactive mode). The same applies to mounting / ejecting in "This PC" and in the navigation pane.

## 4. Behavior

- **Non-modal, one per tab.** `Presenter` (one per `TabPage`): the box is a child of the tab (it goes away with it), does not block the window, a new error **replaces** the open one and the same error again is discarded. Typing several wrong paths in a row never stacks windows (test `severalWrongPathsDoNotStackBoxes` samples every 5 ms: at most 1). There is never an event loop inside the job callback (D-04).
- **Return to the previous path.** A navigation error that means "does not open" marks `loadFailed_`; the next `finish-loading` undoes the navigation (the C05 mechanism already existed, it only applied to a folder without information). The breadcrumb is resynchronized (`previousFolderRestored`) and the history stays as it was (the invalid path does not enter; test `canBackward()/canForward()`). If the user types another path while the previous one is still loading or failed, the return target remains the **last folder that loaded** and the history is returned to its state.
- **Echo of what was typed.** `MainWindow` hands the tab the text typed in the breadcrumb editor / in the bar (`noteTypedPath`); with no typed text (double click, history) the box uses the location's display path.
- **Esc / X / Alt+F4.** They always close and do nothing else: Esc is the `Cancelar` button (or the sole `OK`); X and Alt+F4 (spontaneous request from the window manager) close like Esc. Windows measured Esc (closes) on the "not found" and "no permission" boxes; X / Alt+F4 / Enter on "Continuar" **NOT MEASURED**.
- **"Continuar" and "Diagnosticar" (declared divergence).** On Windows, "Continuar" asks for elevation (UAC) and "Diagnosticar" opens the network troubleshooter. On Linux **nothing is elevated or run**: both buttons stay, with the measured text, and **only close the box**, keeping the tab on the current folder. A safe option chosen instead of omitting the button: the box remains identical to the measured one and no privileged action is born from a click. What Windows does after "Continuar" was not measured.
- **Timing.** Windows took ≈ 4.4 s from Enter to the "Erro de rede" (nonexistent host), with the bar / tab in the loading state and **no** box in that interval; a nonexistent local path answers in 0.3–0.55 s. The app does not simulate delay: the box appears when GIO answers (the busy cursor and the "stop" button already cover the wait); in a test, `sftp://servidor-inexistente.invalid/x` returned `HOST_NOT_FOUND` and the "Erro de rede" box (the wait depends on the resolver).
- **Mount / eject.** `ExplorerComputerSource` emits `operationFailed(Input, retry)`; `TabPage` shows the tab's box. "Tentar novamente" calls `eject` again (test `ejectInUseShowsTheBoxAndRetryEjectsAgain`). In the navigation pane the box is one per window.

## 5. Minimal changes declared outside the batch's files

- `explorermessagebox.{h,cpp}` (L1 engine; the batch has no other way to draw the shield or to narrow the column): `Spec::Button::icon` + `ExplorerMessageBox::setButtonIcon(id, icon)` (16 px glyph to the left of the text; the button gets wider), and `Spec::maxTextWidth` + `setMaxTextWidth(px)` (0 = the profile's). Nothing else changed.
- `mainwindow.cpp`: 2 small hunks (`onPathEntryReturnPressed`, `onPathBarChdir`); `explorerstyle_nav.cpp`: `mountOp` (+ 2 members and 1 argument in `Cmd::Mount`); `tabpage.cpp` / `.h`: `onFolderError`, `chdir` (return carry), `noteTypedPath`, `errorPresenter`; `explorercomputer*`: the signal and the non-interactive mount.
- Old tests adapted: `tst_explorer` (the error box is now `ExplorerMessageBox`, not `QMessageBox`) and `tst_i18n` (`folderWithoutPermissionIsExplainedInTheSessionLanguage`: the new text, in pt and en).

## 6. Verification

`tst_neterrors` (per DPR 1 / 1.5 / 2; `neterrors-textfit-*` repeats text-fits and contrast with 120 % and 150 % font; the text-fits check also audits the network box with the details open): mapping table (37 rows), exact measured pt-BR texts, en-US, no Portuguese in the English boxes, INFERRED flags, Esc / X / Alt+F4 safe on all 12 samples, "Continuar" only closes, the expander opens / closes by click and by Space and the box grows, "Tentar novamente" runs once, non-modal, one per owner, **real tab** (folder without permission `chmod 000`, nonexistent path typed in the breadcrumb editor and `a|b`, five wrong paths in a row, nonexistent `sftp://` (**opt-in**: `NETERRORS_REMOTE=1`, because it brings up gvfs / goa / keyring daemons in the test; run by hand), forward history cleared), the box goes away with the tab, eject in use with a fake source, shield with the measured colors, contrast ≥ 4.5:1 in pixels (text, informative, details, title, buttons; X ≥ 3:1; blue instruction) with the **real stylesheet** `explorerStyleSheet(dark)` on an owner, light and dark app, light body even in the dark app (the "light" boxes) and dark in the "In Use" ones. `NETERRORS_SHOTS=<dir>` writes the screenshots (12 samples × light / dark).

## 7. Gaps and differences

1. **"Ver detalhes / Ocultar detalhes" expander** of the "Erro de rede": it exists (box collapsed on opening, as on Windows; click or Space open `Código de erro` + description and the box grows ≈ 65 px). The engine has no expander: the button is a child of the panel (`DetailsToggle`, in `explorerneterrors.cpp`) that follows the footer and rebuilds the box with / without the lines (`setDataLines`). The chevron and the Tab order (the expander is the last) are approximations by eye.
2. **"Pasta em Uso"**: without the thumbnail and the "Data da criação" (Date created) of the measured box (only the name); "Arquivo em Uso" when copying / deleting / renaming belongs to the transferrer and to the L2 / L3 boxes (`explorertransferdialog*`, `explorerfileprompts*`, `explorerrenameprompts*`), outside this batch; "Acesso Negado à Pasta de Destino" (Access Denied to the Destination Folder) (copying to a protected folder, `OperationStatusWindow` window 449×223) likewise. **"Restaurando Conexões de Rede"** (disconnected mapped drive) has no equivalent: the app does not restore connections.
3. **Font**: the app uses Selawik, ≈ 8 % wider than Segoe UI: the line breaks differ a little (the permission instruction wraps after "tem", on Windows after "permissão"); the frame has the measured width (352).
4. **Elevation / diagnostics**: see §4. **Typed text**: the measurement shows `'c:\naoexiste'` in lowercase (it is not known whether Windows normalized it or it was typed that way: M-D does not separate the two); the app echoes the text exactly as typed.
5. **Windows code of the network error** besides the nonexistent host (`0x80070035`) and **all the text of "Local não disponível", eject and generic** are INFERRED (§2).
6. **Remote without permission**: Windows may use another box (NOT MEASURED); the same as for a local folder is used.
7. `QMessageBox` calls remaining in `tabpage.cpp`: "Cannot open as Admin." (`canOpenAdmin`) and the text message of `ExplorerComputerPage::errorOccurred` (`Win32` box of the filter). The `.ts` files keep the two old entries of `PCManFM::TabPage`.
