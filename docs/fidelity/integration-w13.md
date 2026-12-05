# Wave 13 integration (w13-del, w13-ren)

Author: Grekto. Branch `phase8/w13-int` (base `phase8/w12-int` `10c4b7c`), `--no-ff` merges in this order: `phase8/w13-del` (`6458122`), `phase8/w13-ren` (`6a557e4`).
Documents from each side: [message-boxes.md](message-boxes.md) §M4 (w13-del), [rename-inline.md](rename-inline.md) and [dialogs-l8.md](dialogs-l8.md) (w13-ren).

## Conflicts and how they were resolved

* `pcmanfm/explorersafetext.h` (add/add): `w13-del` created `explorersafetext.{h,cpp}` with `PCManFM::explorerSafeText()`; `w13-ren` created a
  header-only `explorersafetext.h` with `ExplorerSafeText::safeName()` (inline). Result: ONE `explorersafetext.h` with both APIs and ONE implementation
  (`explorersafetext.cpp`, the one from `w13-del`); `ExplorerSafeText::safeName` is an inline that calls `PCManFM::explorerSafeText`. The callers on both sides
  were left as they were (`explorerfileprompts.cpp`, `explorertransferdialog.cpp` use `explorerSafeText`; `explorerrenameprompts.cpp`, `explorerchooser.cpp`,
  `explorerneterrors.cpp` use `safeName`). Single rule: controls, line breaks and bidi formatting become U+FFFD; ZWJ/ZWNJ stay.
* `pcmanfm/explorertransferdialog.cpp` (content): both sides replaced the local `safeName` with a delegate and included the header; the one from `w13-del` was kept
  (`return PCManFM::explorerSafeText(name)`) together with a single `#include "explorersafetext.h"`.
* `pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt`, `docs/fidelity/message-boxes.md`, `pcmanfm-qt_en.ts`, `pcmanfm-qt_en_GB.ts`, `tools/i18n/en_catalog.py`: git
  merged them without conflict (each side touched a different part: `w13-del` in `explorersafetext.cpp` and `tests/delpaths`; `w13-ren` in the catalogs). `explorersafetext.cpp`
  stayed in the CMake list, and so did both sets of tests (`delpaths`, `fileprompts`, `nav`; `rename`, `dialogs`, `neterrors`, `transient`). The `.ts` files were checked
  against `lupdate` + `ts_merge_new.py`: +0 messages, 1502 in each (see [i18n-l6.md](i18n-l6.md)).

## Integration test (`tests/w13int`, CTest `w13int-dpr-{1,2}`)

* `bothApisAreTheSameFunction`: `ExplorerSafeText::safeName` and `explorerSafeText` give the same result on hostile names; ZWJ stays, RLO becomes U+FFFD, `<b>` goes through as text.
* `theRuleIsDefinedOnce`: only `explorersafetext.cpp` contains the category test (no second copy).
* `aLinkOverAFolderAsksTheTakenNameBoxWithTheUnifiedSafeName`: a link to a folder renamed over a folder (name with RLO) does NOT merge ("Renomear Arquivo" (Rename File) box,
  not "Confirmar substituição de pasta" (Confirm folder replace)), the box shows the already-cleaned name and nothing changes on disk.
* `theDeleteBoxNamesAnItemThroughTheSameFunction`: the lines of the delete/Trash box carry neither bidi nor controls.
