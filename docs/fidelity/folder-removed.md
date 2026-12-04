# Open folder deleted from outside (debug round 4)

## The problem

Exploratory QA of the installed app: with ONE tab open on a folder, `rm -rf` OF THE FOLDER by another process closed the window and **ended the application**
(window list went from `['vanish — ExplorerQt']` to `[]`; log `folder removed` and `aboutToQuit`).

## Root cause (proven)

`TabPage::onFolderRemoved` (inherited from upstream) read the `closeOnUnmount` option from Preferences ("Quando a mídia removível for desmontada: fechar a aba / ir para a
pasta pessoal", i.e. "When removable media is unmounted: close the tab / go to the home folder"), whose default is **true** (`settings.cpp`, `CloseOnUnmount` = true), and then did `deleteLater()` on the tab. With a single tab, the tab goes away, the window
closes and the app exits. The same option, meant for UNMOUNTING media, was also being applied to the deleted folder (libfm's `removed` signal is only emitted by the `DELETED` event of the
folder's own monitor; unmounting is another signal, `unmount`). With the option off the destination was the home folder, never the ancestor.

RED (before the fix, `tst_folderremoved`, 4 slots): `(window gone)` with one tab, with two tabs on the same folder, with one tab in a subfolder and with the parent folder deleted along with it.

## Windows 11 (what the app imitates)

NOT MEASURED in this round: the VM was under a person's control at the console (`ControlStatus` = `user`, `CONTROL_PREEMPTED`); the VM was not contested. Known behavior
of Windows 11 Explorer: the window whose folder is deleted by another process **does not close**; it goes up to the parent folder (and, if that does not exist either, to the next one above).
When the folder disappears because the DRIVE was ejected/disconnected, Windows closes the window (see `eject-commandbar.md`). To be measured on the VM when it is free: create `C:\\...\\parent\\child`,
open `child` in Explorer, `cmd /c rmdir /s /q`, read `Shell.Application.Windows()` (`LocationURL`) and the screenshot.

## What the app does now

* **Deleted folder** (`removed`): each tab showing the folder (or a subfolder of it) goes, by itself, to the **nearest existing ancestor** (`nearestExistingAncestor`,
  `tabpage.cpp`): the parent, otherwise the one above, up to the root; the home folder only if no native ancestor responds. It never closes the tab or the window, with one or several tabs,
  whatever the value of `closeOnUnmount`. The window updates the address bar, title and tab icon (`folderRemovalFallbackFinished` now calls `updateUIForCurrentPage`;
  before, the tab went to the parent but the address bar stayed on the deleted folder: found by the test).
* **Ancestor existence**: `stat()` off the interface thread and **limited to 400 ms** (`StartupGuard::unresponsiveNativePaths`, now also returns which ones exist),
  in rounds of 8 ancestors; an ancestor that does not respond (dead network mount) is treated as nonexistent and the tab moves on to the one above, without freezing the window.
  Non-native schemes (sftp etc.): the parent, without probing.
* **Unmount/eject** (`onFolderUnmount`, `MainWindow::onFolderUnmounted`, `ejectFromCommandBar`): UNCHANGED. "Close the tab" / "go to the home folder" still apply only
  to unmounting, and the command bar's Eject still takes the tab to This PC (`eject-commandbar.md`).

## Tests

`explorer-folder-removed` (`tests/content/tst_folderremoved.cpp`): real offscreen window, the folder deleted by an `rm -rf` process, waits by condition (QTRY):
one tab (coherent path, title and address bar); two tabs on the same folder; one tab in a subfolder of the deleted one; parent folder deleted along with it; deleted during
opening; `closeOnUnmount=false` does not decide; mute ancestor (1.5 s stat) skipped in < 1.4 s; unmount still closes the tab. Mutations: old behavior (RED:
4 failures), without the address bar refresh (2 failures), ancestor without checking existence (3 failures).
`explorer-content` `visualViewChoiceResyncsAfterFolderRemoval`: the expected destination changed from "home folder" to "existing ancestor".
