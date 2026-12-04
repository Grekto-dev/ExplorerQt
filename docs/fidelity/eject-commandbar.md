# Eject on the command bar (wave 35)

User request: "the external HD is an ejectable medium and the 'eject' button did not show up on the top toolbar as it does on Windows".

Measured source: `.state/p8/w33-ref/eject-commandbar.{md,json}` (Windows 11 26H2 b26300, pt-BR, 1440x900, 96 dpi; UIA + screenshots; 128 MB virtual USB drive, CD drive with and without a disc,
C:, network drive). The JSON is copied byte for byte to `tests/commandbar/eject-commandbar.json` (sha256 pinned in `tst_commandbarmodel.cpp`): **the JSON is the source of truth**.

## The implemented rule (`pcmanfm/explorercommandbarmodel.cpp`)

"Ejetar" (Eject) sits on the bar between "Visualizar" (View) and "···" (79 px, always enabled, no arrow), in only two cases:

* **This PC with EXACTLY ONE ejectable drive selected** (USB/card/external HD or CD);
* **at the ROOT of an ejectable drive, with NO item selected**.

Never: This PC with no selection, C:/system disk/fixed disk, network drive (its action is "Desconectar unidade de rede" (Disconnect network drive), under "···"), two or more drives
(even if both are ejectable), an item selected at the root, any subfolder, Home/Network/Recycle Bin. Dark = light.

Dividers: after "Visualizar" and after "Ejetar" (the divider before "···" without Eject already existed). Windows tooltip: "Ejetar ou remover a unidade ou dispositivo selecionado." (Eject or remove the selected drive or device.)
Icon: outlined triangle over a bar (accent blue); in Clean/Windows the measured `eject` (`icons/clean/svg/eject.svg`), in Fluent the app's own drawing `CommandGlyph::Eject`.

### Narrow window
Eject is the FIRST to go (between 925 and 900 px; the model drops it at ≈910; with the padding requested by the user, see "User request: left padding", it drops at 923 window / 926 bar) and becomes the FIRST item of "···"; then, in the measured order: "Visualizar" (≤800), "Classificar" (Sort) (≤640), "Excluir" (Delete) (≤560),
"Compartilhar" (Share) (≤480) — the model now steps back one at a time (before: Classificar+Visualizar together, Compartilhar+Excluir together). The app window has a minimum of 760 px.

### "···" menu
For a removable disk (USB/external HD, not CD) selected in This PC OR at its root with no selection: "Otimizar" (Optimize) and "Formatar" (Format), **dimmed** ("… (indisponível nesta versão)", i.e. unavailable in this version):
formatting is destructive and optimizing (TRIM) needs a privileged tool. NOT implemented: "Limpeza" (Clean up)/"Otimizar"/"Formatar" for C: and "Otimizar" for a network drive, "Desfazer" (Undo) (the app has none).

## Where "ejectable" comes from (Linux)

`ExplorerComputerSource` (GVolumeMonitor): `canEject = g_volume_can_eject`, **or** (removable disk AND mounted AND `g_mount_can_unmount`). The user's external HD is `is_removable=1` but
`can_eject=0`/`can_stop=0` (USB enclosure without power-off): only GIO `can_unmount`. Without the second clause it would never get "Ejetar" (neither in the This PC menu nor in the pane). The action
in that case is to unmount (the source's `eject` and the pane menu already fell back to `unmount`). Network: `canDisconnect`, never `canEject`.
Current folder → drive: `explorerejecttarget.{h,cpp}` (the deepest mounted root that contains the folder; the system volume, unmounted ones and fixed disks are never a target).
This PC → the page's selected drive(s).

## The action
The button calls `ExplorerComputerSource::eject(id)`, the SAME call as the This PC context menu: immediate, no confirmation (as on Windows), asynchronous (GIO; the interface does not freeze).
Failure (drive in use, etc.): the "Problema ao Ejetar…" (Problem Ejecting…) box the app already uses (`ExplorerNetErrors`, via the tab presenter) — the text comes from the GIO/libfm error.
Success: Windows CLOSES the window that was inside the drive; here the current tab goes to This PC (closing the last window would end the app).
The app keeps one source per window (GIO without capacity queries), created at the first folder; nothing mounts/unmounts/ejects by itself.

## Not measured / not done
* **Empty CD** (no GVolume): Windows shows "Ejetar"; the GIO source does not yet eject a `GDrive` without media (the button does not appear for it).
* Dark/other scales of the width threshold; the click on a CD's Eject; "Continuar" (Continue)/"Tentar novamente" (Try again) of the "in use" dialog (the app shows the error box and the "Tentar novamente").
* A real USB drive can be Fixed/Removable on Windows depending on the device (caveat in the JSON); here the criterion is GIO.
* The navigation pane: see below.

## Navigation pane
The pane's context menu already has "Ejetar" for optical and removable drives (`explorernavmenu.cpp`: `kOptical` tables; USB = local table + "Ejetar" after "Formatar", which is the measured position) and now also
for the external HD whose GIO says `can_eject=0` (the same `explorerVolumeEjectable` rule). Windows lists the USB drive TWICE in the pane (child of This PC and a top-level item of removable media); the app's pane
lists drives only as children of This PC. Documented, not changed.

## Tests
* `commandbar-model` (`tst_commandbarmodel.cpp`): JSON hash, 21 situation cells (order, widths, dividers, enabled, Eject yes/no), Optimize/Format in "···", the narrow window (8 widths x 3 cases) and the named rule.
* `commandbar-eject` (`tst_commandbareject.cpp`, FAKE SOURCES only): the resolver, the volume rule (GIO), the real window (root with no selection, with an item, subfolder, fixed disk, network, CD, This PC with 1/2/all drives),
  position/dividers, click = one `eject(id)` call without freezing, failure = tab box, narrow/wide "···", a tab inside the drive goes to This PC.
* Mutations: without the rule (Eject never), without `ejectable` (appears for the system disk/network), without "one drive", without "root", without "nothing selected", always disabled, resolver accepting network, volume rule without the USB.

## User request: left padding of the button (+14 px)

Request: "attached, how it is today and how I want it to be" (two 251x65 screenshots, dark theme, of the `Visualizar ⌄ | Ejetar | ···` stretch). Measurements from the screenshots (ink columns, px):

| | divider 1 | icon | text | divider 2 | dots |
|---|---|---|---|---|---|
| Today | 71 | 82-96 | 102-131 | 155 | 169-184 |
| Wanted | 71 | 96-110 | 116-145 | 169 | 183-198 |

That is: the icon goes from 11 to 25 px after divider 1, the text ends 24 px before divider 2 (today 24: the same) and the dots sit 14 px from divider 2 (today 14: the same). Only the Eject button gains ~14 px on the LEFT; "Visualizar",
the chevron and the dots do not move; height, color and icon are the same. (Note: the VM's Windows has the button at 79 px and the icon 13 px from the button edge, i.e. ~20 px after the divider; the user's desired 25 px is
deliberately a bit looser than the VM. It is the ONLY difference of Eject from the measured JSON.)

**Cause.** A `QToolButton` with an icon beside the text packs its content from the left padding; the minimum width (`setMinimumWidth(measuredWidth)` = 79 px, the VM's width) only creates slack on the RIGHT
(sizeHint 73 → 6 px spare, plus the 5 px of right padding and the text's slack: 21 px between the end of the text and the button edge, 9 px between the edge and the icon). The bar's buttons with their own measurement got a per-object `padding-left`
in the stylesheet ("Novo" (New) 7, "Classificar" 11, "Visualizar" 12, "Detalhes" (Details) 7); Eject never had its own and inherited the 5 px of `QToolBar#explorerCommands QToolButton`. The cause is therefore THIS button's (the generic 5 px
rule is the same as for the others; the other contextual buttons — "Esvaziar Lixeira" (Empty Recycle Bin), "Restaurar" (Restore), "Girar" (Rotate), "Definir como fundo" (Set as background), "Extrair tudo" (Extract all) — were not measured against the VM for padding and were NOT touched).

**Fix** (`pcmanfm/explorerchrome.cpp`, rule `QToolButton#explorerEject { padding-left:… }` and the token `@ejectPaddingLeft@` = 5 + 14 = 19 px; `pcmanfm/explorercommandbarmodel.{h,cpp}`): the constant
`kEjectPaddingLeftAskedByUser = 14` ("left padding requested by the user") and `measuredWidth(Eject) = kEjectMeasuredWidth (79, from the JSON) + 14 = 93`. The VM's JSON (sha256 pinned) did not change: `tst_commandbarmodel` compares the
JSON widths and adds the constant only to Eject.

Before/after (logical px; ink column of the bar's `grab()` at 1440 px, DPR 1; the numbers at DPR 1.5/2 in device px are in the test output):

| | divider 1 | icon | end of text | divider 2 | dots | button width |
|---|---|---|---|---|---|---|
| before | 635 | 646 (+11) | 695 (d2 − 24) | 719 | 733 (d2 + 14) | 79 |
| after | 635 | 660 (+25) | 709 (d2 − 24) | 733 | 747 (d2 + 14) | 93 |

**Narrow window.** The button width goes up 14 px, so the threshold goes up 14 px: the model (bar width) drops Eject below 927 (before 913); in the real window Eject stays on the bar down to 924 px of window and drops at 923
(before ≈910). The VM keeps Eject at 925 and drops it at 900 (exact threshold not measured, between the two): the app still has Eject on the bar at the VM's 925 point by 1 px of window; the exit order ("Ejetar" first, then "Visualizar" ≤800…) does not change.

Tests: `commandbar-eject-padding-dpr{1,15,2}` (slot `ejetarHasTheLeftPaddingTheUserAskedFor`, pixel sweep of the light and dark `grab()`, in This PC and at the drive root: icon = divider 1 + 25, divider 2 = end of text + 24, dots = divider 2 + 14,
tolerance ceil(DPR) px, width 93, same height as "Visualizar"); `commandbar-model` (JSON width + constant; present at 927, absent at 926/913/900). Mutations: without the `padding-left` (icon goes back to +11: red at all 3 DPRs) and without
the +14 in the minimum width (divider 2 at 18 px from the text; model: 7 failures). The 29 `grab()`s of `commandbar-window` (image, zip, folder, Home, This PC, 760-1440 px, light/dark) stay byte-identical before/after.
