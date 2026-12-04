# File icons following the default application (wave 47)

User request: “a system that changes the icons by file type according to the default app set to open it, just like in Windows Explorer”.
This document has two parts: **(1) the VM measurement** (what Explorer does, with the registry mechanism) and **(2) the design in the app** (filled in together
with the implementation, at the end of the file).

Measurement source: reference VM (Windows 11 26H2, build 26300.9711, pt-BR, 1440×900, 96 dpi, 100 % scale), 2026-12-04. Captures, tables and scripts in
`.state/p8/w47/vm/` (**outside the repository**: they are third-party art and trademarks, used only as measurement reference; none of it is copied into the code, the
resources or the packages). Notepad++ 8.9.9.1 (signed installer “NOTEPAD++”, sha256 `ce3267f5…3152`) and VLC 3.0.24 (signed “VideoLAN”, sha256 `d711e1e1…2ff3`) were
installed only for the test and **uninstalled at the end** (the file association went back to the initial state: see “Final VM state”).

Windows pt-BR strings are quoted as measured; the English meaning follows in parentheses where needed.

## What was measured and how

* `icondump.ps1`: for each of the 32 files in the test folder (one per type, real content for image/video/audio/zip) calls `SHGetFileInfo`
  (`ICONLOCATION`, `TYPENAME`, `SYSICONINDEX`) and `SHGetImageList` (16, 32, 48, 256 px) and writes each frame to PNG (`icons/icons-<state>/`, `table.json`).
* `scene.ps1`: the real Explorer (1440×852 window without touching the dpi), in the Details, List, Small icons, Medium (48), Large (96), Extra large (256) and
  Tiles views, in the **light and dark** schemes, before and after (`shots/{factory,after}-{light,dark}-<view>-{top,end}.png`); `extras.ps1`: details pane,
  search results and the Open dialog (`shots/after-dark-x-*.png`).
* The default apps were set **through the interface** (Settings > Apps > Default apps > file type; for Notepad++, which does not register itself,
  “Escolha um aplicativo no seu PC” (Choose an app on your PC)), which writes the Windows hash; nothing was forged in the registry.
* States: **factory** → **after** (VLC default for `.mp4 .mkv .mp3 .avi .flac`; Notepad++ default for `.txt .log .ini .json .md .csv .py`) → **orphan** (both
  uninstalled, associations kept) → **restored** (associations undone; the frames of 128 images are identical to the factory ones, maximum difference of 1 in the
  alpha channel from GDI+ rounding).

## The mechanism (measured in the registry and in Explorer)

1. **Which application (ProgID).** The per-user default in Windows 11 b26300 lives in
   `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\<.ext>\UserChoiceLatest\ProgId\ProgId`; the old `UserChoice\ProgId` is still there with the old
   value and **is ignored** when `Latest` exists (`.mp4`: `UserChoice` = Media Player, `Latest` = `VLC.mp4`, Explorer and Settings show VLC).
   Without a user choice `HKCR\.<ext>` applies (default = ProgID); with nothing, the type **has no application**. The user's choice beats the `HKCR` default: the
   VLC installer switched `HKCR\.mp4` to `VLC.mp4`, and `.mp4` kept the Media Player icon until the user chose VLC.
2. **Which icon.** That of the effective ProgID's `DefaultIcon`:
   * packaged-app ProgID (Notepad, Media Player, Photos): `@{package?ms-resource://…/Assets/txtfile.png}`, the file-type logo from the
     manifest (the **art belongs to the application itself**: sheet with lines, sheet with a gear, sheet with the player logo, the Photos tile);
   * ProgID with an executable `DefaultIcon` (`VLC.mp4` → `"…\vlc.exe",0`; `MSEdgeHTM` → `msedge.exe,0`; `MSEdgePDF` → `msedge.exe,11`; `batfile`,
     `dllfile` → `imageres.dll,-N`): the icon frame at that file/index;
   * ProgID **without** `DefaultIcon` (what Windows creates for “Escolha um aplicativo no seu PC”, `Applications\notepad++.exe`; Notepad++ registers nothing
     nor has its own `Applications\`): the **first icon of the executable itself**;
   * **no application** or with the application removed: the **generic white sheet**.
3. **There is no “badge”.** The application's icon **replaces** the type icon in the whole box (the VLC cone and the Notepad++ chameleon fill the 96 px, with no
   sheet underneath and no emblem). Explorer asks for the executable's frame at the view's size (16 / 32 / 48 / 256; in “Large” (96) it uses the 256 one scaled down: mean error 2.7/255 against 26.7 for the enlarged 48 one):
   Notepad++'s 16 px drawing is not the 48 scaled down.
4. **Same icon everywhere**: Details, List, Tiles, Small/Medium/Large/Extra large, details pane (256 px large icon at the top and the 32 one beside the
   name), search results, Open dialog. **Light and dark are identical** (the application's icon has no per-scheme variant).
5. **Thumbnails continue** (image and video: the video frame, the image itself). On **videos** whose default application is a classic program (VLC) Explorer
   draws the **application icon as a stamp in the bottom right corner of the thumbnail**: it is the **16 px** icon frame in “Medium” (48),
   ~24 px in “Large” (96) and **48 px** in “Extra large” (256) (pixel-by-pixel match against the 16/48 frame of `SHGetImageList`: mean error 0.05/255),
   glued to the bottom right edge of the thumbnail (in “Medium” the stamp overshoots the right edge by 2 px). It does **not** appear for Media Player or Photos
   (packaged apps) nor on an **image** (`.png` with Notepad++ as default: clean thumbnail). Audio and documents have no thumbnail: they get the application's
   icon (item 3).
6. **The “Tipo” (Type) column** also changes (`AVI Video File (VLC)`: the ProgID's `FriendlyTypeName`; Notepad++: `Arquivo INI` (INI File), generic text “Arquivo <EXT>”).
   Measured per type and per state in Part 3 (wave 49), which implements the equivalent.
7. **Application removed, association kept** (“orphan” state): the generic sheet returns (`SYSICONINDEX` 0) and the type name becomes that of the old ProgID;
   Explorer does not show a “broken” icon. Same rule we adopted: no resolvable application = the current generic icon.
8. **When it updates**: when setting the default through the interface, an Explorer window opened afterwards already shows the new icons; installing/uninstalling without touching
   the association changes nothing (the choice is the user's).

## Type × application × icon table (contents of `shots/` and `icons/`)

`matrix-icons.png` (one row per type; columns 16/32/48/256→64, factory | after) and `icons/sheet-*.png` show the images. Description:

| Type | Factory: ProgID / icon origin | Icon (16 → 256) | After (Notepad++ / VLC) |
|---|---|---|---|
| `.txt`, `.log` | Notepad (`AppX…`, `txtfile.png`) | white sheet with lines | **Notepad++**: `notepad++.exe` icon (chameleon and pencil; 16 px: green notepad) |
| `.ini` | Notepad (`inifile.png`) | sheet with a gear | Notepad++ (same as `.txt`) |
| `.json .md .csv .py` | **no application** | generic white sheet | Notepad++ |
| `.cfg .cpp .docx` (no Office), no extension, unknown extension | no application | generic white sheet | (did not change: no application) |
| `.mp4 .mkv .avi .mp3 .flac` (and `.m4a .mov .webm .wav .ts`) | Media Player (`MediaPlayerFileExtension.png`) | sheet with the “play” logo | **VLC** (`.mp4 .mkv .avi .mp3 .flac`): **orange cone alone** (`vlc.exe,0`); the others stay on Media Player |
| `.png`, `.jpg` | Photos (`PhotosLogoExtensions.png`) | teal tile (16/32: small sheet) | (did not change) |
| `.pdf` | Edge (`msedge.exe,11`) | red “PDF” sheet | (did not change) |
| `.html`, `.xml` | Edge (`msedge.exe,0`) | Edge logo, no sheet | (did not change) |
| `.zip` | Explorer (`CompressedFolder`, `zipfldr.dll`) | folder with a zipper | (did not change) |
| `.exe` | `exefile` (`%1`) | the executable's own icon (generic blue window when it has none) | (did not change) |
| `.dll`, `.bat`, `.js` | `dllfile`/`batfile`/`JSFile` (`imageres.dll`, `WScript.exe,3`) | sheet with gears / window with gears / scroll | (did not change) |

Views (all with the same icons): Details/List/Small 16 px; Tiles and Medium 48; Large 96 (box; the Notepad++ icon fills ~88×92); Extra large 256.

## Consequence for the app

What the user described **is** Explorer's behavior, with one clarification: it is not “sheet + badge”. The **application's** icon (that of the executable/ProgID)
**takes the place** of the type icon; only types without an application keep the generic sheet; the thumbnail continues and, on videos of a classic program, gains the
application icon as a corner stamp. Folders, drives, shortcuts and executables get nothing (Windows' rule for `.exe`/`.dll` is the icon itself).

## Final VM state (restoration)

See `.state/p8/w47/vm/00-initial-state.txt` × `99-final-state.txt`. Powered on by this agent (it was off); lock `/tmp/vm-operator.lock` created and removed; initial
dark theme kept (light only during the captures, restored); Notepad++ and VLC **uninstalled** (no `VLC.*` in `HKLM\Classes`, `HKCR\.mp4` etc. back
to Media Player, `Program Files\VideoLAN` folder removed); user associations undone through the same interface (`.mp4 .mkv .mp3 .avi .flac` → Media Player,
`.txt .log .ini` → Notepad, `.png` → Photos; `.json .md .csv .py` and a `.mdc` created by mistake with no choice); classes/`OpenWithList` created by Windows for
Notepad++ removed; test folder, installers and scheduled task removed. Proof: the 128 frames 16/32/48/256 of the restored state are equal to the factory ones
(maximum difference 1).

---

# Part 2: the design in the app (Linux)

## Decision

A file's icon becomes that of the **default application of its MIME type**, in place of the type icon, as Explorer measures (Part 1, items 2-3): it is **not** “sheet + badge”.
With no default application (or an application whose icon cannot be found), the icon is the generic one from the app's icon theme (Fluent, Windows/Hayden), exactly as before.
There is no option in Preferences: Windows has none (the icon is a consequence of the user's association). New texts: none (nothing in i18n).

| Item | Rule |
|---|---|
| Who gets it | regular files whose type has a default application (`g_app_info_get_default_for_type`, which reads `~/.config/mimeapps.list` and the `.desktop` files) |
| Who does **not** get it | folders, drives, shortcuts (`.lnk`, links), `.desktop`, programs and scripts (`application/x-executable` and subtypes, like Windows' `.exe`/`.bat`), types without an application |
| Icon origin | the `.desktop`'s `Icon=` resolved in the **system icon theme** (the user's desktop one, read before the app installs its own: `QIcon::themeName()` in `Application::init`) and in the themes it inherits from, then `hicolor` and `/usr/share/pixmaps`; `Icon=/absolute/path` counts as a file. **Nothing is copied into the repository or the package** |
| Size | the file in the theme directory closest to the size in **device pixels** (specification rule: Fixed/Scalable/Threshold; a source smaller than requested costs double); vector SVG at the exact size; cache per (size, DPR, mode) inside the icon |
| Thumbnails | image: the thumbnail, with nothing (measured: Notepad++ as the `.png` default does not change the thumbnail). **Video**: the frame continues and the application icon becomes the **stamp in the bottom right corner**: 16 px up to 64 px of thumbnail (Medium), 24 up to 128 (Large), 48 above (Extra large) — the measured frames |
| App themes | Fluent, Windows/Hayden and redesign: the application icon is the same in the three and in both schemes (Windows' too); the **generic** one for those without an application follows the theme and the scheme (test `theAppIconDoesNotDependOnTheIconTheme`) |
| Where it appears | the same `ExplorerFolderProxy::data(DecorationRole)`: Details/List/Tiles/Icons, the Trash, the Open/Save dialog (`FdProxy` inherits) and the details pane (`fileIcon`) |
| “Tipo” (Type) column | wave 49, Part 3: the type text becomes “<type> (<application>)” |

## Cost (the performance rules)

* **One resolution per MIME type, never per file**: `explorerappicons.cpp` keeps one `Entry` per `Fm::MimeType*`; `forFile` is a `QHash` by pointer (no allocation, no atomic count: the type's `shared_ptr` is read by reference). A folder of 50,000 files of 30 extensions: **27 resolutions in 3-5 batches** (measured by the `resolutionCountForTests` hook, which the test limits to 30); the 2nd and 3rd scans resolve 0.
* **Nothing blocks the GUI**: new types go into a queue and **one batch** (detached `pthread`, no exceptions in the core) resolves them all and finds the icon files (each theme's tree is read **once**: `index.theme`, `Applications` directories). The GUI painter draws the generic one until the batch returns (signal `Notifier::changed` → `dataChanged(DecorationRole)` only on the open models; the views repaint only the visible rows). Measured: `g_app_info_get_default_for_type` costs ~65 µs per type (25 types: 1.4 ms after the first batch of 3.3 ms).
* **Updates by itself, no F5, no polling**: a single set of `GFileMonitor` (GIO's shared inotify; **0 new instances**, tested counting `anon_inode:inotify` with 3 windows) on the user's `mimeapps.list`, `<XDG_DATA_HOME>/applications`, `<dir>/applications` of each `XDG_DATA_DIRS` and the system `mimeapps.list` files (≈ 7-9 watches); writing by *rename* (every writer) is followed by name. Events from `*.desktop`, `mimeinfo.cache`, `mimeapps.list`, `defaults.list` arm a **400 ms** timer (a burst of 8 writes in 240 ms = 1 batch) that re-resolves **only the types already seen** and repaints only if something changed. Measured latency: ~430-590 ms from the `rename` to the new icon. Removing the `.desktop` goes back to the generic one; installing again brings the icon back.
* **Idle**: no active timer, empty queue; test `restStaysIdle`: 3.3 ms of process CPU in 2 s (= the process floor without the feature).

## Bench (50,000 folder, w38's `bench/`; debug binary, the SAME binary turned on/off by `EXPLORER_APPICONS_OFF=1`, 2 runs × 2 repetitions, process CPU, pinned core)

| step | off (CPU s / mallocs k) | on (CPU s / mallocs k) |
|---|---|---|
| open Details 50k | 3.09 / 9015 and 3.08 / 9014 | 3.05 / 9014 and 3.12 / 9014 |
| sort size / date / name | 0.31 / 0.30 / 0.97 | 0.30 / 0.29 / 1.02 and 0.31 / 0.30 / 0.97 |
| icons, scroll, back to Details, select all | 0.10 / 0.09-0.12 / 0.06 / 0.23-0.25 | 0.09-0.11 / 0.10-0.11 / 0.06 / 0.24 |
| idle (10 s) | **0.00 ms/s** | **0.00 ms/s** (wakeups/s 1.3-2.1 vs 1.3-1.7: environment noise) |
| RSS after opening | 276-277 MB | 279 MB (+2-3 MB: the 9 watches, the type table and the loaded QtSvg) |

CPU difference of “open 50k”: within the run-to-run noise (−1.3 % and +1.0 %); identical mallocs (±1 k); the icon's cost per painted row is ~110-120 ns (test `fiftyThousandFilesResolveOncePerType`: `QHash` per type; the view paints ~50 rows, never 50,000). The w38 reference of ~2.6 s/9.0 M was from an optimized binary; here the same scenario in debug gives 3.1 s and the same 9.0 M allocations.

## Tests (`tests/appicons`, ctest `appicons`, `-dpr-1.5`, `-dpr-2`)

**Private** XDG tree (HOME, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_DATA_DIRS` = only the private folder with fake `.desktop` files `fake-notepad`/`fake-player`/`fake-viewer`, a fake icon theme with inheritance and a private `mimeapps.list`; nothing is launched). RED→GREEN: with the feature off (same binary) the icon of `a.txt` is the generic one; on, it is the fake application's **pixel by pixel** at 16/24/32/48/96/256 and at DPR 1.5/2; a type without an application = generic; folders/scripts/shortcuts do not get it (even with `inode/directory` and `x-shellscript` mapped in `mimeapps.list`); `mimeapps.list` swapped from outside → the icon changes (3 times in a row, proof of the re-watch); `.desktop` removed/recreated; cache (50 thousand files × 30 extensions ≤ 30 resolutions; loop CPU ≤ 5 % or ≤ 250 ns/row); video thumbnail with a 16/24/48 stamp and image without a stamp; same icon in Fluent/Windows × light/dark; details pane; 0 new inotify instances and ≤ 12 watches; idle. Mutations (each one breaks the cited tests): no cache (9 failures), no `mimeapps.list` watch (6), no applications watch (1), badge on folder/script (`whichTypes…`, `foldersAndScripts…`), stamp on image, no coalescing (`aBurstOfChangesIsOneRefresh`).
`explorer-large-icons*` measures the theme's icon set (ink at 96/106 px): with the icon of a real system application (soft shadow) the ink measures differently; the test turns the feature off (`setEnabledForTests(false)`) instead of depending on the machine.

## Known limits

* The application icon comes from the **system** theme at the moment the app starts; changing the system theme with the app open does not redo the icons until the next association/installation event (there is no theme watcher, on purpose).
* `Icon=` without a file in the theme (name only): uses `QIcon::fromTheme` (the app's theme); if there is none either, the generic icon.
* Without a video thumbnail loaded yet, the application icon appears in its place until the frame arrives (like Explorer).

---

# Part 3: the “Tipo” (Type) column follows the application (wave 49)

User request: “Column "Type" following the application”. Continuation of Part 2: the same default application that changes the icon changes the Type text.

## What the VM measured (already recorded in `.state/p8/w47/vm/icons/icons-*/table.json`, field `type`, and in the captures `shots/after-dark-x-*.png`; the VM was not powered on again in this wave)

| File | factory | VLC default (`.mp4 .mkv .mp3 .avi .flac`) | Notepad++ default (`.txt .log .ini .json .md .csv .py`) | orphan / restored |
|---|---|---|---|---|
| `.avi` | `Arquivo AVI` (AVI File) | **`AVI Video File (VLC)`** | — | `Arquivo AVI` |
| `.mkv` `.mp3` `.mp4` `.flac` | `Arquivo MKV` … | **`MKV Video File (VLC)`**, `MP3 Audio File (VLC)`, `MP4 Video File (VLC)`, `FLAC Audio File (VLC)` | — | `Arquivo <EXT>` |
| `.txt` | `Documento de Texto` (Text Document) | — | **`Arquivo TXT`** | `Documento de Texto` |
| `.log` | `Documento de Texto` | — | **`Arquivo LOG`** | `Documento de Texto` |
| `.ini` | `Parâmetros de configuração` (Configuration settings) | — | **`Arquivo INI`** | `Parâmetros de configuração` |
| `.json .md .csv .py` (no application) | `Arquivo JSON` … | — | `Arquivo JSON` … (same) | same |
| `.wav .mov .webm .m4a .ts` (VLC is not the default) | `Arquivo <EXT>` | same | — | same |
| `.zip` `.pdf` `.html` `.png` `.jpg` `.exe` `.dll` `.bat` `.js`, folder | their own | same | same | same |

Reading (the mechanism is the `FriendlyTypeName` text of the effective ProgID, the same as Part 1, item 2):

1. **An application that registers a description for the type (VLC)**: the text is its description followed by the application's short name in parentheses, “`<description> (<application>)`”. The text comes from the VLC installer (in English; Windows does not translate it).
2. **An application chosen through “Escolha um aplicativo no seu PC” (Notepad++)**: the ProgID created by Windows has no description; the type falls back to the generic text “Arquivo <EXT>” and **loses** the specific description of the previous app (`Documento de Texto`, `Parâmetros de configuração`).
3. **Only the types whose default changed** change; the rest of the folder stays the same. Going back to the previous association (orphan, restored) brings back the earlier text.
4. **Same text everywhere**: Type column (Details), details pane (`Tipo   MP4 Video File (VLC)`), Open dialog (`AVI Video File (VLC)` in the Type column). The column truncates with an ellipsis when narrow (`FLAC Audio File (...`).
5. Sorting by Type compares the displayed text (the app has done this since debug round 6).

## What the app does (Linux)

Format: **`<current type text> (<Name= of the default application's .desktop>)`**, e.g. `Documento de Texto (Editor de Texto)`, `Arquivo MP4 (VLC media player)` (pt-BR app strings).

| Decision | Why |
|---|---|
| Follows the VLC case (item 1), not the Notepad++ one (item 2) | every application with a `.desktop` is “registered”; Windows' “no description” case equals, here, a **type without an application**, which already stays as today |
| The type text stays the current one (`Arquivo AVI`, `Documento de Texto`, `Pasta compactada` (Compressed folder), per extension, translated in the 53 languages) and the application comes after | Windows uses the description the application brought; Linux has no such text per type (`.desktop` does not carry it), so the existing label plays that role and nothing is lost or changes group when sorting |
| Application name = `Name=` of the `.desktop` (`g_app_info_get_name`: translated by the system through GLib) | it is the name the user sees in the rest of the desktop (VLC shows “VLC”, here “VLC media player”) |
| Same eligibility as the icon (`ExplorerAppIcons`): regular files with a default application; **not** folders, shortcuts, `.desktop`, programs and scripts, nor types without an application | measured: none of that changes on Windows |
| Application without an icon in the theme: the name appears anyway (generic icon) | the text comes from the `.desktop`, not from the icon |
| **No new text**: the `%1 (%2)` pattern already exists and is translated (context `QObject`, the one of “name (n items)”), `explorerTypeTextWithApp` reuses it | in RTL the parentheses mirror through bidi; no new `.ts`/batch |

Where: `explorerTypeTextOfInfo` (column, `ExplorerFolderProxy::data`), sort cache `typeTextOfInfo`/`lessThan` (key: MIME type + suffix), tooltip (`explorerInfoTipText`), details pane (`describe`), and by inheritance the search, the Trash (“Tipo de item” (Item type)) and the Open/Save dialog (`FdProxy`), which use the same `data()`.

### Cost and updating

* **Nothing per file**: the name comes from the same per-MIME-type `Entry` as the icon (`appNameFor` → `QHash` by pointer; one resolution per type, 27 for 30 extensions in 50,000 files, the same batch as Part 2). Sorting builds the text **once per (type, suffix)**: 30 texts in 50,000 rows (`explorerTypeTextBuildsForTests`), never per comparison; two rows of the same (type, suffix) share the same `QString` and do not even go through the `QCollator`.
* **No F5**: when a type's resolution changes name (first answer, `mimeapps.list` swapped, `.desktop` removed/installed), `Notifier::namesChanged` makes each proxy emit `dataChanged` for the Type column, forget the cache and, if sorted by Type, `invalidate()`: the text and the order follow. A rewrite that changes no name (a burst of writes of the same `mimeapps.list`) emits **nothing**. The details pane already updates through the model's `dataChanged`.
* When opening a folder sorted by Type, the first sort uses the text without the application (the types are not resolved yet) and a second sort happens when the batch returns (~a few ms, once per new type and per default change).

### Measurement (50,000 files, 30 extensions; `tst_apptype`, debug binary, the SAME binary with the feature on/off, thread CPU, best of 3)

| | off | on |
|---|---|---|
| sort by Type (ms) | 694-730 | 700-712 (ratio 0.98-1.02) |
| application resolutions | 0 | 27 (≤ 30) |
| texts built in the sort | 30 | 30 |

Test limit: on ≤ 1.05 × off + 5 ms. The “same `QString` = same text” shortcut makes on and off both come out **below** the previous code in folders with few types.

### Tests

`tests/appicons/tst_apptype.cpp` (ctest `appicons-type`, only with `EXPLORER_TEST_HOOKS`; private XDG, fake applications, nothing executed): text of `a.txt`, `.mp4`, `.mp3`, `.png`, application without an icon; type without an application / folder / script equal to today's (even with `inode/directory` and `x-shellscript` in `mimeapps.list`); tooltip and details pane; swapping `mimeapps.list` from outside changes the text **and the order** (two files without an extension, same “Arquivo” label, different types: the application decides), three times in a row; `.desktop` removed/recreated; rewrite with no effect; 50,000 files (resolutions, built texts, CPU). Mutations (each one breaks): old text (RED: 7 tests), no sort cache (`builds`), text on a folder (`theTypeColumn…`), no re-sort (`changingTheChoice…`), no cache discard when names change, `namesChanged` always (`aRewrite…`), no per-type cache (4 tests).

### What could not be checked on the VM (powered off in this wave)

* The real order of the Type column with VLC's text (it is assumed, as in debug round 6, that Windows compares the displayed text).
* Windows' Type in the Trash and in the tooltip (`infotip`) with VLC as the default (there was no capture: the app uses the same text as the column).
* Long application names: Windows' column truncates with an ellipsis (seen in `FLAC Audio File (…`); the app already truncates the column text the same way.
* “Packaged” applications (Notepad, Media Player, Photos) do **not** append the name on Windows (factory: `Documento de Texto`, `Arquivo AVI`); on Linux there is no such distinction (every default is a `.desktop`), so every default application appears.
* The delete confirmation box and “Propriedades” (Properties) (`Tipo de arquivo: … (.ext)` (File type), which on Windows shows “Abre com” (Opens with) separately) stay as they were.

### Known limits

* The name comes from `Name=` in the **system** language (GLib), not the language chosen in the app.
* Changing only the `Name=` of an installed `.desktop` goes through the same watcher (`*.desktop` event) and re-resolves the type (by construction; the test covers removing/recreating the file, not editing the `Name=`).
* The tests that compare the Type text of a real file (`explorer-hover`, `explorer-details`) accept the “ (application)” that the test machine has as default; `filedialog-look` (width of the dialog's columns) turns the feature off (hook) because no fixture knows the machine's application. In practice, a long text (`Documento de Texto (Editor de Texto)`) is cut in the middle in the Open/Save dialog with the full text in the tooltip, as Windows cuts `FLAC Audio File (…`; the dialog's column was not widened because of the application.
