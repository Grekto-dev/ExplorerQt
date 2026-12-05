# Wave 12 integration (L2, L3, L4, L7, L5, L8, vmsum)

Author: Grekto. Branch `phase8/w12-int` (base `phase8/w11-ui`), `--no-ff` merges in this order: L2 (again, `da79e60`), L3, L4, L7, L5, L8, vmsum.
Index of the wave's documents: [message-boxes.md](message-boxes.md) §11 (L1/L2), [rename-inline.md](rename-inline.md) (L3), [net-errors.md](net-errors.md) (L4),
[transient-menus.md](transient-menus.md) (L7), [dialog-skin.md](dialog-skin.md) (L5), [dialogs-l8.md](dialogs-l8.md) (L8), [vm-w11-summary.md](vm-w11-summary.md) (measurements),
[i18n-l6.md](i18n-l6.md) (catalogs).

## Text conflicts (all additive)

* `pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt`: each batch added sources / `add_subdirectory`; both lists were kept (`explorerfileprompts`, `explorerrenameprompts`,
  `explorerneterrors`, `explorerdialogskin`, `explorerframeddialog`, `explorerchooser`; `fileprompts`, `rename`, `neterrors`, `dialogskin`, `dialogs`).
* `tools/i18n/en_catalog.py`: the `add(...)` blocks of each batch, all kept (the common ending `])` forced closing the previous block by hand at every merge).
* `pcmanfm/explorerstyle_nav.cpp` (`#include`), `pcmanfm/application.cpp` (L7's `ExplorerTransient::install` and L5's `ExplorerDialogSkin::install`): both were kept.
* `pcmanfm-qt_en.ts` / `_en_GB.ts`: `ours` side at each merge and, at the end, regenerated (`lupdate` + `ts_merge_new.py` + `fill_en.py`): no new message was left untranslated.

## Coexistence of the filters (tested in `tests/w12int`, CTest `w12int-dpr-{1,2}`)

* L2's boxes (delete / empty Trash), L3's (rename, extension, in use, access denied, merge) and L4's (navigation / eject errors) are `ExplorerMessageBox`
  (L1 engine, no `QMessageBox`): L5's filter does not dress them (`isDressed` false) and each one has exactly one `ExplorerDialogChrome`.
* `ExplorerFramedDialog` (L8) and a plain `QMessageBox`: a single frame (L8's; L1 filter's); a generic `QDialog` is still dressed by L5.
* Contrast >= 4.5:1 measured in pixels, with the app's real stylesheet (`explorerStyleSheet`), in light and dark, on text, informative, data rows, title and buttons of the 11 new boxes.

## Catalogs en / en_GB

Messages: en 1499 (481 untranslated = source text already in English, inherited from upstream), en_GB 1499 (43 untranslated); finished: en 1018, en_GB 1456.
Before the wave (16f0771): en 1377 messages, 481 untranslated.
