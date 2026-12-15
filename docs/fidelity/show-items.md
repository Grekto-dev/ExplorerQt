# "Show in folder" from other programs (org.freedesktop.FileManager1)

Report that started this: with ExplorerQt chosen as the default application for folders, **Downloads > Show in folder** in Google
Chrome opened the downloaded **program/file itself** instead of its folder.

## 1. The chain, proved from the sources

1. **Chrome** (`chrome/browser/platform_util_linux.cc`, Chromium main,
   <https://github.com/chromium/chromium/blob/main/chrome/browser/platform_util_linux.cc>), `ShowItemInFolder`:
   - asks the desktop portal for its `org.freedesktop.portal.OpenURI` version; from version 3 (`kOpenDirectoryMinVersion`) it calls
     `OpenURI.OpenDirectory` with an fd of the file;
   - otherwise it checks `org.freedesktop.FileManager1` (`CheckForServiceAndStart`, which also D-Bus-activates it) and calls
     `ShowItems([file:///…], "")`;
   - only when neither is available, or the call fails, it runs `xdg-open <parent folder>` (`OpenParentFolderFallback`).
   A busy name is not a failure for Chrome: whoever owns `FileManager1` gets the call.
2. **The desktop portal** (`xdg-desktop-portal` 1.20.0, `src/open-uri.c`,
   <https://github.com/flatpak/xdg-desktop-portal/blob/1.20.0/src/open-uri.c>): `OpenDirectory` calls
   `org.freedesktop.FileManager1.ShowItems` with the file's real path as a URI, and opens the folder with the default handler only when
   that name has no owner. On the reporting machine the portal is running and reports `OpenURI` version 5, and Chrome is the Flatpak
   `com.google.Chrome` (its sandbox may also talk to `org.freedesktop.FileManager1` directly): both routes end in `FileManager1.ShowItems`.
3. **Who owns `org.freedesktop.FileManager1`** (read on the reporting machine with `GetNameOwner`/`GetConnectionUnixProcessID`/
   `ListQueuedOwners` only): the Cinnamon desktop process (desktop icons), alone in the queue. Its source (the source tree of the
   desktop's file manager, linuxmint, tag 6.6.3, `src/*-freedesktop-dbus.c`) asks for the name with
   `G_BUS_NAME_OWNER_FLAGS_NONE`: **no `ALLOW_REPLACEMENT`**, so no other program can take it while the desktop runs.
4. **What it does with `ShowItems`**: for each URI it calls `open_location(parent, selection = file)`; the desktop process overrides
   that (`src/*-desktop-application.c`, `*_desktop_application_open_location`) with
   `g_app_info_launch(g_app_info_get_default_for_type("inode/directory"), [selection])`: it **starts the default application for
   folders with the FILE as its argument** (`Exec=… %U` -> `file:///…/name.exe`).
5. **ExplorerQt before this change**: every command-line argument went to `Launcher::launchPaths`, which opens a file with its own
   default application. So `explorerqt file:///…/setup.exe` started the program. That is the reported symptom.

## 2. What changed

- **File arguments are shown, never opened.** An explicit argument (path or `file://` URI, `%20`/UTF-8 escapes decoded) that names a
  local item which is not a folder (or is a dangling link) opens its parent folder with the item selected and scrolled into view
  (`Application::isItemToShow` + `showItemPaths`). Folders, links to folders, remote URIs and the last session's tabs behave as before.
  This is what makes the report work on Cinnamon, with nothing changed in the desktop. It also matches what the desktop's file manager
  does with a file argument.
- **`org.freedesktop.FileManager1` is served** (`pcmanfm/explorerfilemanager1.*`, object `/org/freedesktop/FileManager1`, only the three
  interface methods exported) by the primary instance, and the **name is asked for only while GIO answers that ExplorerQt is the
  default for `inode/directory`** (the user's choice, e.g. the *Default file manager* button). The lookup runs on a worker thread after
  start-up. Flags: `REPLACE_EXISTING | DO_NOT_QUEUE | ALLOW_REPLACEMENT`:
  - an owner that allowed replacement is replaced; the bus puts it back when ExplorerQt quits or lets the name go;
  - an owner that did not (the Cinnamon desktop process) keeps the name; ExplorerQt does not queue and logs one line;
  - nobody owns it: ExplorerQt takes it while it runs.
  The *Default file manager* button asks for the name right after *Set as default* and gives it back after *Revert*.
- **A missing file argument opens its folder.** `explorerqt '/D/nao existe.exe'` (a download deleted since, a moved program) used to
  fail with "no such file or directory" (rc 1) and open nothing. When the folder exists, it opens without a selection, as `ShowItems` does
  with a missing item (rc 0, one line on stderr). A `file://` URI counts as a file whatever its name (programs pass items that way); a plain
  path only when its last component has an extension, so a mistyped folder (`~/Downlods`) keeps its error. No folder either: the error stays.
- `ShowItems`: items are grouped by parent folder, one window (a tab per folder, in the order given), items selected; a missing item
  leaves its folder open without a selection. `ShowFolders` opens the folders. Nothing is ever run.
- The confirmation of the *Default file manager* button no longer says that ExplorerQt does not offer the service.

## 3. Alternatives that were weighed

| Option | Verdict |
|---|---|
| (a) Take the name with `REPLACE_EXISTING` | Done, but it cannot win against the Cinnamon desktop process: it asks with no `ALLOW_REPLACEMENT`. Useful on desktops where the name is free or replaceable. |
| (b) Activation file `~/.local/share/dbus-1/services/org.freedesktop.FileManager1.service` | Not done. D-Bus activates a service only when the name has **no owner** (D-Bus specification, "Message Bus Starting Services"); with the desktop process running it is never used. Where the name is free it would start ExplorerQt for every caller, even when the user has not chosen it: that needs its own opt-in. |
| (c) A resident ExplorerQt process holding the name | Not done: it still loses against a non-replaceable owner, and it costs a process at rest on a one-core machine. ExplorerQt only holds the name while it runs. |
| Change the desktop (stop the desktop icons process, edit its files) | Not done and not proposed: the desktop's own process and files are left alone. The argument fix above makes it unnecessary. |

## 4. Not measured

- Windows' `SHOpenFolderAndSelectItems` reuses an Explorer window that already shows the folder; ExplorerQt opens a new window
  (or reuses the last one when *single window mode* is on). Not measured on the reference VM.
- `startupId` / activation tokens are ignored (as before): the window may open behind the browser on some window managers.
- The real Chrome + portal + desktop process chain was traced in the sources and in the live bus's ownership only; it was not driven
  end to end on the reporting machine (the tests use a private bus).

## 5. Tests

`tests/showitems` (`showitems`, own `dbus-run-session`, private HOME/XDG, the MIME database read-only, a fake "viewer" registered for
`.txt`/`.exe` whose run would leave a marker): file arguments as URI with `%20`, with an accent, as a path (`a b.exe`, `a b.txt`,
`Relatório final.txt`) end selected in their folder and the viewer never runs; a folder argument still opens the folder; GIO default
lookup; not the default -> the name is never asked for; a fake owner with `ALLOW_REPLACEMENT` is replaced, `ShowItems` over the bus
(4 items in 2 folders, one missing) selects them in one window with two tabs, `ShowFolders` opens a folder, the application's own
interface is not reachable on that path, and the name goes back to the fake owner on release; an owner without `ALLOW_REPLACEMENT`
keeps the name and ExplorerQt is not queued; the start-up path (worker lookup, then the name). `isolation-contract` pins the flags
and that no package file mentions the name.
