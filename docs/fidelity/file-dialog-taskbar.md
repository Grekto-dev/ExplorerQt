# The file dialog on the caller's taskbar button

When another program asks ExplorerQt for an Open/Save dialog (the desktop portal's `FileChooser`, which runs
`explorerqt --file-dialog ... --parent-xid N`), the dialog window is listed on the taskbar **as its own window inside the caller's group**, not
as an ExplorerQt window and not hidden. This page records what decides that on Cinnamon (the reference desktop of the project) and which X11
properties the dialog carries.

## What Windows does

The common dialog runs inside the calling application's process and is an *owned* window of the caller's window. The taskbar files windows
by application (the process' AppUserModelID: "Any window in that process that was not explicitly labeled with the window-level
AppUserModelID inherits the AppUserModelID of the process", <https://learn.microsoft.com/en-us/windows/win32/shell/appids>), so the dialog
belongs to the caller's taskbar button, never to another application. The documented rule for buttons is "The Shell creates a button on the
taskbar whenever an application creates a window that isn't owned"
(<https://learn.microsoft.com/en-us/windows/win32/shell/taskbar>, *Managing Taskbar Buttons*).

The owner of this project asked for the dialog to be a **separate entry inside the caller's group** (the caller's normal window plus the
dialog as an autonomous window). Being grouped under the caller is the Windows behaviour; the separate entry inside the group is the owner's
choice. Whether the Windows 11 thumbnail list of a button shows an owned dialog as an entry of its own was **not measured** on the reference VM.

## What Cinnamon 6.6 uses

Sources: Cinnamon 6.6.9 `src/cinnamon-window-tracker.c`
(<https://github.com/linuxmint/cinnamon/blob/6.6.9/src/cinnamon-window-tracker.c>), Muffin 6.6.3 `src/core/window.c`,
`src/x11/window-props.c` and `src/x11/window-x11.c` (<https://github.com/linuxmint/muffin/tree/6.6.3/src>), Cinnamon's
`/usr/share/cinnamon/js/ui/main.js` (installed 6.6.9).

1. **Is it listed?** Window lists call `Main.isInteresting(w)` (`main.js:1564`): true when
   `cinnamon_window_tracker_is_window_interesting()` is (`cinnamon-window-tracker.c:143-183`: not override-redirect, **not skip-taskbar**,
   a NORMAL / DIALOG / MODAL_DIALOG / UTILITY... type), or for a DIALOG that has no app.
2. **Skip-taskbar.** Muffin's `meta_window_recalc_skip_features()` (`window.c:6150-6190`) forces skip-taskbar on a DIALOG or MODAL_DIALOG
   **that has a transient parent** and ignores the application's hint for those types ("only skip taskbar if we have a real transient
   parent"); a NORMAL window is skip-taskbar only when it asks for `_NET_WM_STATE_SKIP_TASKBAR`. A `WM_TRANSIENT_FOR` that names a window
   Muffin does not manage is dropped (`window-props.c:1744-1762`, "Invalid WM_TRANSIENT_FOR").
3. **The type** is the FIRST atom of `_NET_WM_WINDOW_TYPE` that Muffin recognises (`window-props.c:246-290`, "We break as soon as we find
   one we recognize"); without the property, a window with a transient parent is a DIALOG (`window-x11.c:3752-3755`).
4. **Which app?** `cinnamon_window_tracker_get_window_app()` (`cinnamon-window-tracker.c:839-853`), the call the window lists make
   (Cinnamon's own and the owner's *Win11 Window List*, `applet.js:761-768` `_identify`), **answers the app of the `WM_TRANSIENT_FOR`
   window** when there is one. The tracker's own window → app table (`get_app_for_window`, `cinnamon-window-tracker.c:524-604`, used by
   `app.get_windows()`, Alt+Tab and the stock grouped list's window counts) tries, in order: a Flatpak sandbox of the window's PID,
   **`_GTK_APPLICATION_ID`**, **`WM_CLASS`** (instance, then class, against `StartupWMClass` and `.desktop` names), the PID of a running
   app, startup notification, the window group, and finally a window-backed app. `WM_TRANSIENT_FOR` is not used there.
5. The owner's applet groups by that app; for a window-backed app it groups by `'win:' + WM_CLASS` of the window itself
   (`applet.js:767-768`).

## What the dialog had before (measured)

Private Xephyr + metacity (same skip-taskbar rule as Muffin, it writes the result into `_NET_WM_STATE`), the binary built before this change, a fake Firefox
window (`WM_CLASS firefox/Firefox`) as the parent (`tests/test_fd_taskbar_group.py` with `FDTB_DUMP=1`):

| | `--parent-xid` of the Firefox window | no parent |
| --- | --- | --- |
| `WM_CLASS` | `explorerqt` / `explorerqt` | same |
| `_GTK_APPLICATION_ID`, `_KDE_NET_WM_DESKTOP_FILE` | `explorerqt` (Qt writes the executable's name) | same |
| `WM_TRANSIENT_FOR` | the Firefox window | Qt's hidden client leader (not managed: dropped) |
| `_NET_WM_WINDOW_TYPE` | `DIALOG, _KDE_NET_WM_WINDOW_TYPE_OVERRIDE, NORMAL` | same |
| `_NET_WM_STATE` (from the window manager) | `MODAL, SKIP_TASKBAR` | `MODAL` |
| Result on Cinnamon | **not listed at all** (skip-taskbar) | listed, filed under **ExplorerQt** |

The portal backend did not even pass the parent (`kPassParentWindow=false`), so a dialog asked by Firefox was the right column: a separate
ExplorerQt button.

## What the dialog has now

With `--parent-xid N` on X11, when N is a window of the display (not the root; an id nobody owns changes nothing):

| Property | Value | Why |
| --- | --- | --- |
| `WM_TRANSIENT_FOR` | N | stays over the caller; `get_window_app()` answers the caller's app |
| `_NET_WM_WINDOW_TYPE` | `NORMAL` first (Qt's `DIALOG` follows it for other window managers) | a DIALOG with a transient parent is skip-taskbar in Muffin/Metacity |
| `WM_CLASS` | the caller's (kept when the caller has none) | the tracker's table and window-backed groups use it |
| `_GTK_APPLICATION_ID`, `_KDE_NET_WM_DESKTOP_FILE` | the caller's, **deleted** when the caller has none | Cinnamon reads `_GTK_APPLICATION_ID` before `WM_CLASS`; Qt's `explorerqt` would file the window under ExplorerQt |
| `_NET_WM_ICON` and the title glyph | the caller's icon (all sizes it gives, at most 1024 px each, 4 MiB read) | the Windows common dialog shows the application's icon |
| `_NET_WM_PID`, `WM_CLIENT_MACHINE`, `WM_CLIENT_LEADER`, `WM_HINTS` group | **ExplorerQt's own** | a "force quit" of the dialog must never reach the caller |

The properties are written at every `Show` of the dialog (before the window is mapped and after any re-creation of the native window),
`pcmanfm/explorerfdcli.cpp` (`adoptCaller`, `CallerTaskbarIdentity`). The portal backend now passes an `x11:<hex>` parent of at most 32 bits
(`portal/portalservice.h` `kPassParentWindow=true`); `wayland:` handles and an empty parent change nothing.

**PROVEN** `tests/test_fd_taskbar_group.py` (CTest `fd-taskbar-group-xephyr`): the real dialog in a private Xephyr with metacity; with a fake
Firefox parent the window has Firefox's `WM_CLASS`, `WM_TRANSIENT_FOR` = the parent, `NORMAL` first, no `SKIP_TASKBAR` in the state the window
manager wrote, the dialog process' own `_NET_WM_PID` and the parent's icon; a `_GTK_APPLICATION_ID` of the parent is carried; a parent without
`WM_CLASS` still groups through the transient parent; without a parent and with an id that is not a window the old properties stay. Portal side:
`portal/tests/test_session.py` `test_only_an_x11_parent_window_is_passed`.

## Limits

* Cinnamon itself was not run in the tests (Metacity stands in for Muffin's skip-taskbar rule; the app lookup is replayed in the test from the
  sources above). `tools/fd-taskbar/cinnamon-window-apps.py` lists, in the user's real session and read-only, which app Cinnamon gives each
  window and whether it is listed; `--open-for-window` asks the portal for a dialog with a clicked window as the parent.
* A Flatpak caller: Cinnamon's table checks the sandbox of the window's PID (ExplorerQt's, not sandboxed), so `app.get_windows()` may file the
  dialog under the host app of the same `WM_CLASS` or a window-backed app; `get_window_app()` (the window lists) still answers the caller's app
  through the transient parent.
* The caller chooses the parent: a program could name another program's window and get its dialog listed in that program's group (it could
  already make the dialog transient for it).
* Wayland: no parent is passed (`wayland:` handles are not supported by the dialog), the dialog stays an ExplorerQt window.
* Placement is unchanged (centred on the screen); Windows opens it at the owner's corner + (8, 31).
* `QNativeInterface::Private::QXcbWindow` is a private Qt interface: it is tied to the bundled Qt (6.8.3).
