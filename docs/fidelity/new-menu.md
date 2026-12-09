# The "New" submenu (Windows 11)

Reference: Windows 11 (pt-BR, dark), the background menu of a folder, **Novo ▸** (New) — measured rows in
[context-menu-modern-list.md](context-menu-modern-list.md) section 2.1 (`Novo 187 x 165`, 32 px rows, the submenu opens over the parent's right
edge by about 6 px). A screenshot from the owner (not in the repository) shows the same five rows with an icon each.

| Windows (pt-BR) | Windows (en) | ExplorerQt | Created item (pt-BR / en default name) |
|---|---|---|---|
| Pasta | Folder | same | folder `Nova pasta` / `New folder` |
| Atalho | Shortcut | same: opens **Create Shortcut** | symbolic link (see below) |
| — separator — | | same | |
| Imagem de bitmap | Bitmap image | same | `Novo(a) Imagem de bitmap.bmp` / `New Bitmap image.bmp` |
| Documento de Texto | Text Document | same | `Novo(a) Documento de Texto.txt` / `New Text Document.txt` (empty) |
| Pasta compactada | Compressed (zipped) Folder | same | `Novo(a) Pasta compactada.zip` / `New Compressed (zipped) Folder.zip` |
| — | — | separator + the user's templates (`XDG_TEMPLATES_DIR`, e.g. `~/Modelos`), only when there are any | `Novo(a) <template name>.<ext>` |

* **Where**: ONE builder (`pcmanfm/explorernewmenu.cpp`) feeds every "New" menu: the modern and the classic background menu, the classic menu of a
  selected folder (it creates inside that folder) and the command bar's **New** button (its Folder / Text Document rows are the window's own
  actions, so Ctrl+Shift+N stays). libfm's own "Create New" menu (Folder, Blank File, templates with a name dialog) is no longer shown; its
  "Blank File" row is replaced by Text Document.
* **Behaviour** (same as the rest of the app, [rename-inline.md](rename-inline.md)): the item is created at once in the current folder and the list
  opens its name editor with the base name selected (not the extension). A taken name becomes ` (2)`, ` (3)` ... Creation is `open(O_CREAT|O_EXCL)`
  / `mkdir` through GIO: an existing entry (a symbolic link too, dangling or not) is never followed nor overwritten; the mode is 0666 / 0777 minus
  the umask. In a folder the user cannot write, the rows are disabled (the command bar button already is).
* **Bitmap image — deliberate difference**: Windows creates a 0-byte `.bmp`. Image viewers on Linux (and Qt's reader) refuse an empty BMP, so the
  new file is the smallest valid one: 1 x 1 white pixel, 24 bits, 58 bytes.
* **Compressed folder**: the 22-byte End Of Central Directory record of an empty ZIP, as Windows writes it; Python's `zipfile` and `unzip -l` open it
  (tested). Opening it with the app's Extract all was not tested.
* **Shortcut**: Windows opens the two-page "Create Shortcut" wizard (location + Browse..., then the name). ExplorerQt shows ONE small dialog
  (`Create Shortcut`, skinned by the app's dialog skin): `Type the location of the item:` + `Browse...` (the app's file dialog), `Type a name for
  this shortcut:` (follows the target's name until the user types one), `Finish` / `Cancel`. It makes the same kind of shortcut as **Create
  shortcut** of the classic menu: a symbolic link to the absolute target (`~/` and a path relative to the folder are resolved, `file://` accepted).
  A missing target -> a warning, nothing created. An internet address (`https://`, `sftp://`, any `scheme:`) is refused with a warning: nothing is
  fetched, launched or written for it (Windows would write a `.url` file; a `.desktop` link would need the trust prompt of launchers).
* **Cost**: the rows are made when the submenu opens (never with the parent menu); templates come from libfm's shared Templates list (scanned once
  per process; libfm's FolderMenu already creates it) and are re-listed at each opening.
* Tests: `tests/newmenu` (CTest `newmenu`).
