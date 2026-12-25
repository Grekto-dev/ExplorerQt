# Dialog theme audit (Wave 19) — every dialog follows the application's light/dark theme

Author: Grekto. Request (verbatim, `.state/agents/p8-user-requests.md`, Wave 19): "all dialogs (including preferences and folder options) need to be themed to follow the main app … the folder options dialog … needs a makeover … create a tab called preferences … make the dialog … a little taller".
Code: `pcmanfm/explorerdialogskin.*` (frame + control stylesheet), `explorerfolderoptions.cpp`, `explorerproperties.cpp` (`PropsLook`), `explorerframeddialog.*` (`followApp`), `application.cpp` (`ProxyStyle`, `Application::preferences(page, owner)`). Tests: `tests/dialogtheme/` (`tst_dialogtheme`, CTest `dialogtheme-dpr-*` and `dialogtheme-textfit-dpr*-font*`), `tests/options`, `tests/dialogskin`, `tests/msgbox`, `tests/properties`.
Convention: **MEASURED** (Windows 11 26H2 VM, `.state/p8/w19-ref/2-opcoes-pasta/RESUMO.md`) · **INFERRED** (design choice) · **NOT MEASURED**.

## 1. Method

`DIALOGTHEME_SHOTS=<dir> tst_dialogtheme inventory` (offscreen, QT_SCALE_FACTOR 1 and 2, light and dark theme) opens each dialog with the REAL main window stylesheet underneath (owning `MainWindow`), takes a capture and prints an `AUDIT|…` line: does the body (most common color among opaque pixels) follow the theme? does it have an `ExplorerDialogChrome` frame (themed X)? how many of the capture's 4 corners are transparent? button order? size. The same sweep becomes the contract (`everyDialogFollowsTheApp`, `aThemeChangeRepaintsOpenDialogs`, `comboPopupsFollowTheApp`, `keyboardFocusIsVisible`, `textFitMatrix`, `buttonOrderIsWindowsWhateverThePlatformThemeSays`).

## 2. Inventory (`grep QDialog|QMessageBox|QFileDialog|QInputDialog|QColorDialog|QFontDialog|Fm::*Dialog`)

BEFORE = measured at base commit `6036bc8` with the app in dark theme (DPR 1 captures seen; **DPR 2 BEFORE not captured**: the old binary was not rebuilt, the code was the same at both DPRs). AFTER = this batch, DPR 1 and 2 seen, light and dark. Dialog names are given in English; the app's pt-BR source strings are «Opções de Pasta» (Folder Options), «Preferências» (Preferences), «Conectar ao servidor» (Connect to server), «Criar lançador» (Create launcher), «Propriedades» (Properties), «Abrir com» (Open with).

| dialog (origin) | BEFORE: follows the app? | corners | frame / X | dropdowns / buttons | AFTER |
|---|---|---|---|---|---|
| **Folder Options** (`ExplorerFolderOptions`) | **no: always light** (`#F7F7F7`) | **square** (0/4) | own bar, `QPushButton` «×» outside the theme | classic Fusion; fixed 73×21 buttons | `QDialog` dressed by the skin: follows the app (live), radius 8, themed X, Fluent combos/tabs/groups, 4 tabs, ~565 px (was 487) |
| **Preferences** (`PreferencesDialog`) | **no: always light** | 4/4 | light frame | order **Apply/Cancel/OK** with the GTK3 theme | follows the app; OK, Cancel, Apply fixed (`ProxyStyle`) |
| **Connect to server** (`ConnectServerDialog`) | **no: always light** | 4/4 | light frame | — | follows the app |
| **Create launcher** (`DesktopEntryDialog`) | **no: always light** | 4/4 | light frame | — | follows the app |
| Bulk rename (`BulkRenameDialog`) + `QProgressDialog` | yes | 4/4 | themed | skin | same + Fluent controls |
| About (`ExplorerAboutDialog`) / Hidden shortcuts | yes | 4/4 | themed | skin | same |
| Edit bookmarks / Search files (libfm `Fm::EditBookmarksDialog`, `Fm::FileSearchDialog`) | yes | 4/4 | themed | skin | same |
| `QInputDialog`, `QColorDialog`, `QFontDialog`, `QFileDialog` (widget-based) | yes | 4/4 | themed | skin | same; combos with Fluent popup |
| native `QFileDialog` (Portal/GTK) | the platform's | — | the platform's | — | **not touched** (the skin does not dress what the platform shows) |
| **Properties** (`PropertiesDialog`, file and folder) | **no: always light** (`#F9F9F9`) | 4/4 (own shape) | own, light X | hand-drawn | follows the app (live): `PropsLook::Tone` light = the usual measured values, dark = the dialog's dark tokens |
| **Permissions for …**, **Confirm Attribute Changes**, **Applying attributes** (`ExplorerFramedDialog`) | **no: always light** (`classicTheme`) | 4/4 | in the light theme | — | `followApp()`: light = classic Win32 unchanged, dark = dark dialog (live) |
| Context menu editor (`ExplorerMenuEditor`) | yes (own) | 4/4 | own, themed | own | same; light secondary text `#656565` (4.49:1 → ≥ 4.5:1 on the pixels) |
| «Open with» chooser (`ExplorerAppChooser`) | yes (chosen on open; does **not** change with the window open: short modal) | 4/4 | no strip (measured) | — | same |
| App message boxes (`ExplorerMessageBox`, Shell profile) | yes | 4/4 | themed | — | same |
| **`QMessageBox` (libfm, Qt, static)** — Win32 profile | **no: light in dark** (measured on Windows) | 4/4 | light | — | **follows the app** |
| Copy / conflict / error (`ExplorerTransferDialog`, `ExplorerConflictDialog`) | yes (`paletteIsDark` on creation and in `changeEvent`) | 4/4 | own, themed | own | same (outside the sweep: they need an `Fm::FileOperation`; own `transferdlg` tests) |
| «Use Windows icons» (`DownloadDialog`) | yes (`QDialog` with a parent: the skin dresses it) | 4/4 | themed | skin | same |
| libfm's `Fm::FilePropsDialog`, `Fm::AppChooserDialog` | **not reachable** (replaced by the app's Properties and «Open with») | — | — | — | — |

Known defects of the request, all closed: Preferences/Connect/Launcher/Properties/sub-dialogs/`QMessageBox` light in dark; Folder Options without rounded corners, with an «×» outside the theme and classic combos; **Apply/Cancel/OK** order in Preferences.

## 3. What changed and why

- **Theme.** `ExplorerDialogSkin::alwaysLight` is gone: no dialog is light-only (the `explorerDialogLook` property remains an opt-in escape hatch). The `QMessageBox` Win32 profile stopped forcing light (the Windows measurement is light in both themes; the user's request wins). Theme change with the dialog open: the skin reapplies palette + stylesheet in `ApplicationPaletteChange`; `PropertiesDialog` and `ExplorerFramedDialog::followApp` reapply **one turn later** (Qt resolves the palettes of all widgets AFTER the event and undoes a `setPalette` done inside it) and **stylesheet first, palette after** (a new stylesheet re-polishes the widget and restores the palette it saved before the old stylesheet). Lesson of the main window stylesheet kept: every color is declared in the dialog's own stylesheet (the app's `QWidget { color }` beats palettes).
- **Button order.** `ProxyStyle::styleHint(SH_DialogButtonLayout) = WinLayout` (`application.cpp`, 5-line hunk): OK, Cancel, Apply in EVERY `QDialogButtonBox`, whatever the platform theme (GTK3 inverts). Test with a base style that answers GnomeLayout. **RED:** with the line turned off the test failed (2/2, light and dark); with it, it passes.
- **Folder Options.** It stopped being a frameless `QDialog` with its own bar, light Fusion palette and own stylesheet: it is an ordinary `QDialog`, dressed by the skin (radius 8, 1 px border, 30 px strip, 32×30 X with hover `#C42B1C`, MEASURED). No fixed size in pixels: `QLayout::SetFixedSize` (not resizable like the Windows sheet, but never smaller than the content at 1.2×/1.5× font and DPR 1/1.5/2). **Height:** 487 → ~565 visible px (+16 %; floor 545 in the test) and 400 px wide (was 380): spacing between rows 1 → 3–6 px, without the tightness of waves 5 to 8. Group illustrations follow the scheme (light art in light, dark in dark).
- **(Replaced by a link on the General page: `folder-options-look.md`.)** **«Preferências» tab** (`tr "Preferências"` / en «Preferences»): group «Preferências do aplicativo» (Application preferences), an explanatory line and the **«Abrir Preferências…»** button (en «Open Preferences…», `objectName openPreferences`). **Modality decided:** the Preferences window opens **stacked, modal, on top** of Folder Options (Windows property sheets open child dialogs this way), with Folder Options underneath and **the pending choices and OK/Cancel/Apply intact**; Esc closes only the top one. Never two instances: `Application::preferences(page, owner)` (hunk in `application.cpp/.h`) keeps the single pointer; if one is already visible, it is brought to the front. When Preferences closes, Folder Options reloads the controls **only if there is no pending change** (what is pending wins; Apply writes only what differs from the saved state, so it does not put an old value over what Preferences saved). The advanced menu item **remains** (w19-chrome moves it).
- **Fluent controls in the skin** (a single stylesheet, `sheetOf`; nothing parallel): fields/combo/spin with control fill and a darker bottom stroke, a 2 px accent underline with focus; combo with `combobox-popup:0` (item list with rounded rows and soft highlight instead of the classic solid-blue-highlight menu); «pivot» tabs (rounded top, accent at the top of the selected one, accent outline with keyboard focus); groups with radius 6; accent focus ring on checkboxes/radios.
- **Privacy (w19-home).** The w19-home report did not deliver privacy keys in `Settings` (only the `privacySettingsRequested` signal on the Home page): the UI for recent/frequent files and «Limpar» (Clear) **stays as a gap**; the «Mostrar pastas usadas frequentemente» (Show frequently used folders) and «Mostrar recomendações da conta» (Show account recommendations) fields remain disabled.

## 4. Folder Options × Windows 11 (VM, `RESUMO.md`)

> Superseded: the owner asked for the look of Windows itself (0.4.x). Sizes, tabs, buttons, boxes and radio buttons are now the measured ones: `folder-options-look.md`.

| item | measured on Windows | applied | status |
|---|---|---|---|
| radius, 1 px border, 30 px strip, X 31×29, hover `#C42B1C` | yes | yes (`ExplorerDialogChrome`) | MEASURED |
| visible size 382×488 | yes | **no: 400×~565 by request** (more height) | deviation by request |
| dark dialog in dark theme | **no: Windows does NOT darken this window** | **yes, it darkens** (user's request) | deviation by request |
| buttons 73×21 | yes | 75×22 (padding 2, skin border 1; 75×23 in the other dialogs) | INFERRED |
| tabs: selected 2 px taller, fill `#F9F9F9`/hover `#EDEDED` | yes | selected without margin + accent on top, rounded top radius 6, hover | INFERRED («tabs» style requested) |
| closed combo fill `#FDFDFD`, hover `#E5F1FB`/`#0078D4`; classic Win32 popup `#0078D7` | yes | the skin's Fluent combos (control fill, soft hover, popup with rounded rows) | deviation by request («dropdowns looking classic») |
| checkboxes/radios 13×13 `#005FB8` | yes | 16×16 radius 3, theme accent (skin) | INFERRED |
| dark: control values | **NOT MEASURED** (the window never darkens) | the dialog's dark tokens + the skin's `ctrl*` | INFERRED |
| keyboard focus, pressed button | **NOT MEASURED** | accent ring | INFERRED |

## 5. Verification

RED/GREEN: the `BEFORE` inventory (above) is already the red (Folder Options, Preferences, Connect, Launcher, Properties, `QMessageBox`: `follows=0` in dark; Folder Options `framed=0`, 0/4 corners); button order: red with the hint turned off (2/2 fail), green with it; the old tests that pinned «light in dark» (`lightOnlyDialogsStayLight…`, `win32BoxIsLightEvenInADarkApp`, `lightThemeIsScoped`, `separateModalLightThreeTabs`) were rewritten for the new contract. Captures checked by eye (offscreen, light/dark, DPR 1 and 2): `tst_dialogtheme inventory` + `subWindowsFollowTheApp` + `comboPopupsFollowTheApp`.

## 6. Declared gaps

- BEFORE at DPR 2 not captured (see §2). No real window manager/compositor in offscreen: shadow and dragging by the edges were already L5 gaps.
- «Open with» (`ExplorerAppChooser`) picks the theme on open, it does not react to a change with the window open (short modal; L8 already treated it this way).
- Copy/conflict/error and the icon consent dialog are not in the pixel sweep (they need a real operation); they follow the theme through the existing code.
- Native Qt (Portal/GTK) and the GTK file dialog are not touched.
- Privacy (recent/frequent files + «Limpar») in the General > Privacy tab: without w19-home keys, it stays as it is.

**Update (w19-int).** The gap «Privacy (recent/frequent files + Clear)» was closed in the integration: the checkboxes and Clear are wired to `ExplorerHomeStore` (see `integration-w19.md`). «Mostrar recomendações da conta» remains disabled.
