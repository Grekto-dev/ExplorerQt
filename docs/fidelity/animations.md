# Open/close animations (menus, flyouts, tool tips, windows)

Reference: Windows 11 26H2 VM, dark theme, frame-by-frame capture with DXGI Desktop Duplication (December 2026). The fixture with every
frame and fit is `tests/popupanim/anim-measure.json` (sha256 pinned by `tests/popupanim/tst_animpolicy.cpp`); no VM image is in the repository.

## What Windows does (measured)

The VM's DWM only composed a new frame every ~13-70 ms during an animation (~17-25 fps, software rendering), so every duration below is
"settled N ms after the first changed frame": a lower bound, with an uncertainty of about one frame interval (~30-60 ms). Curve shapes are
only reliable where the fit rms is <= 0.05 (dialogs, minimize/restore, maximize); the menu curves were NOT resolved.

| Surface | Open | Close | What moves |
|---|---|---|---|
| Context menu (modern list, classic, background) | fade, median 155 ms (77-229) | instant (Esc, click outside, item chosen) | opacity only, shadow with it; no slide, no scale |
| Submenu (View, New) | reveal top-to-bottom + fade, 180-270 ms | instant | after 400 ms of hover (MenuShowDelay; measured 420 ms incl. VM latency) |
| Command-bar drop-downs (New, Sort, View, "...") | reveal + fade, median 216 ms | **fade, median 204 ms** | the only menus with an exit animation |
| Address-bar flyout | inconclusive (3 of 5 in one frame) | ~instant (33 ms, one frame) | |
| Tool tip (item infotip) | fade, median 188 ms | ~60 ms (mixed with the next tip) | opacity only |
| New window / close | grows from ~97-98 % + fade, 110-190 ms / fade 140-225 ms | | drawn by the window manager |
| Minimize / restore / maximize | 153 / 148 / 172 ms | | drawn by the window manager |
| Properties / Delete box / Folder Options | 160 / 284 / 198 ms open, 137 / 151 / 123 ms close | | fade (scale not measured) |

## What the app does

`pcmanfm/exploreranimationpolicy.{h,cpp}` holds the widget-free rules (durations, curve, when to animate) and is tested against the JSON;
`pcmanfm/explorerpopupmotion.{h,cpp}` applies them.

- **Context menus open at once (a deliberate difference from Windows).** Windows fades its context menus in (155 ms, above); ExplorerQt
  does not, by the owner's decision, for speed on old hardware: the fade was the only thing between a right click and a menu that is fully
  visible (Debug build, private Xephyr with a stand-in compositor, median of 5 launches: mapped 8-9 ms after the click, fully opaque only
  ~136 ms after it; now fully opaque when mapped, 7-10 ms, and ~2-3 ms less CPU per right click). This covers every right-click menu (file, folder, folder background,
  navigation pane, This PC, tabs, the drop menu; modern list and classic) and every menu opened from one (New, Open with, Send to, View,
  Sort by, Group by, the Send to menu of the Share row). The policy kind `ContextMenu` has no motion (`motionFor` = 0/0, `animates()` false):
  the popup is not watched at all (no event filter, no animation object, its window opacity is never set, so no `_NET_WM_WINDOW_OPACITY`),
  i.e. it costs what a plain `QMenu` costs. A menu that opens while a context menu is open stays instant whatever it was styled as
  (`cascadeKind`). The menus opened by a button (command-bar drop-downs, the `...` menu, the corner menu, file-dialog menus: kind `Menu` or
  `CommandMenu`), their submenus, the address-bar flyout and the tool tips keep the fades below.
- **Popups fade in by window opacity only** (`setWindowOpacity` -> `_NET_WM_WINDOW_OPACITY`, blended by the compositor): no repaint of the
  menu per frame, no geometry change. The opacity is set in the Show event, before the window is mapped, so the first composited frame is
  already transparent. Durations = the measured medians: menu opened by a button 155 ms (Windows' context-menu fade), submenu 225 ms (centre of 180-270), command-bar drop-down
  216 ms, address-bar overflow flyout 216 ms (treated as a command-bar flyout), tool tip 188 ms. Curve: cubic ease-out `1 - (1 - t)^3`
  (the menu fits are not reliable; the reliable fits of the same captures are ease-out; on the context-menu frames it is closer than a linear
  ramp). A faded popup's companion window (the classic menu's shadow) fades with it.
- **Closing is instant** for context menus, plain menus, submenus, flyouts and tool tips, as on Windows. **Command-bar drop-downs fade out in 204 ms**
  through a separate input-transparent picture of the menu (`explorerPopupGhost`: `Qt::ToolTip`, `WindowTransparentForInput`,
  `WA_TransparentForMouseEvents`): the menu itself hides at once, so the chosen action runs immediately, the popup grab is released, and the
  next click or key goes to the window below. Re-opening the menu during its exit fade removes the picture and fades in from the opacity that
  was on screen (no flash).
- **Submenus open after 400 ms** (`SH_Menu_SubMenuPopupDelay` in the application style and in the two menu styles; Qt's default was used
  before).
- **Not implemented: the vertical reveal** of submenus and command-bar drop-downs. A per-frame `setMask` changes the X window shape and makes
  Qt repaint the menu on every frame, which is the cost the fade avoids; it was not measured in this round, so only the fade is done.
- **Libfm's own address-bar chevron menus** (child folders of a crumb) are created inside libfm-qt and are not reached; only the app's hidden
  ancestors flyout fades.
- One `QVariantAnimation` per visible popup, created at show and deleted when it ends or the popup hides (or re-opens); no timer or object
  is alive at rest. Qt's own menu/tool-tip effects (`UI_FadeMenu`, `UI_AnimateMenu`, `UI_FadeTooltip`, `UI_AnimateTooltip`, which grab the
  screen and blend on a 1 ms timer) are switched off.
- Qt's xcb plugin queues a property change until something else flushes the connection; during a fade nothing else does, so the change is
  flushed explicitly (`xcb_flush`, one write per frame). Without it a private Xephyr showed the compositor 0 and then 1 after 155 ms.

### When nothing animates

- No compositor (no owner of `_NET_WM_CM_S<screen>`, read from Qt's xcb plugin, which follows it through XFixes events: no round trip):
  opacity has no effect, popups show and hide at once.
- Not X11 (Wayland ignores a popup's opacity; offscreen/minimal): at once.
- System animations off: GSettings `enable-animations` of `org.cinnamon.desktop.interface` and `org.gnome.desktop.interface` (each only if the
  schema exists, looked up with `g_settings_schema_source_lookup`), read once and followed by the `changed` signal (no polling).
- `EXPLORER_ANIMATIONS=0` forces everything off, `=1` forces the fades on (tests, users).

### Windows and dialogs: left to the window manager

On Linux the window manager animates mapping, closing, minimizing and maximizing top-level windows. Cinnamon 6.6 (`js/ui/windowManager.js`,
`_shouldAnimate`): NORMAL windows when `org.cinnamon desktop-effects` is on, DIALOG/MODAL_DIALOG when `desktop-effects-on-dialogs` is on,
MENU/DROPDOWN_MENU/POPUP_MENU/tool tips never (so the app's popup fades are not doubled); the "traditional" map effect is scale 0.94 -> 1 +
fade, 120 ms x `window-effect-speed`, ease-out quad; minimize goes to the panel icon. The owner's settings: desktop-effects true,
effects-on-dialogs true, map/close/minimize 'traditional'. The app therefore never animates a top-level window
(`appAnimatesTopLevelWindows() == false`): no double animation, and a user who turned the WM effects off gets no motion from the app either.
The transfer window's own 120 ms fade was removed for the same reason.

## Submenus without a fade: placed before they are shown

With the context-menu fade gone (0.3.1), the first frame of every submenu is on screen at once, so whatever the native window holds when it is
mapped is visible. The classic menu nudges each submenu to the measured offsets (3 px / 5 px above the parent row, overlap at the right edge)
from the submenu's Show event. Qt has already marked the popup visible by then, so a plain `QWidget::move()` reaches the native window as
"new position + the size it still had": 100 x 30 for a submenu never shown before. An X event monitor in a private Xephyr with a compositing
window manager showed `Create 100x30 -> Configure(final position, 100x30) -> Configure(final size) -> Map` in 0.3.0, 0.3.1 and 0.3.2; 0.3.0
hid it behind the fade (opacity 0 at map), 0.3.1 and later showed it (a one-row strip of Sort by / New / View, longer on a slow machine).
The nudge now gives the native window the whole rectangle in one request before moving the widget. Test:
`tst_ctxmenu hoveredSubmenusAreShownWholeFromTheFirstFrame` (classic and modern, middle and bottom of the screen, DPR 1/1.5/2).

## Verification

- `popupanim-policy`: durations = medians of the JSON within one frame interval, instant closes where the JSON says 0, 400 ms = SPI
  MenuShowDelay, monotonic ease-out, the when-to-animate matrix; context menus have no motion and every cascade of one stays instant, while
  the cascades of the other menus fade as submenus.
- `explorer-ctxmenu-modernlist` (`contextMenusOpenWithoutAnyFade`): the real file, folder and background menus, modern and classic, with
  the fades and compositing forced on: at the first frame and after it, the menu, its shadow and every submenu opened from it have opacity 1,
  no window opacity ever set, no animation object and no fade-engine filter.
- `popupanim-widgets` (offscreen, fades forced, the animation clock stepped by `setCurrentTime`): monotonic 0 -> 1 along the curve in the
  configured time (plain menu, command menu, submenus of both, tool tip), context menus and their cascades untouched, Esc mid-fade closes at once, arrows/Enter work during the fade, the command
  menu's action runs before any exit frame and the picture is input-transparent, re-opening mid-exit continues from the on-screen opacity,
  no animation alive afterwards, off/no compositor -> opacity 1 at once, identical pixels of the open menu with and
  without the fade.
- Private Xephyr with a stand-in compositor (a client owning `_NET_WM_CM_S0`, no blending), before context menus became instant: the
  `_NET_WM_WINDOW_OPACITY` of the classic menu and its shadow went 0 -> 0.34 -> 0.59 -> 0.69 -> 0.84 -> 0.89 -> 0.96 -> 0.99 -> 1 in ~155 ms
  (the same fade now runs on the menus opened by a button), the command menu's picture 1 -> 0 in ~204 ms; without the selection owner the
  property is never set. After the change the context menus carry no `_NET_WM_WINDOW_OPACITY` at all (right-click bench, same setup). The visual blending itself was NOT seen (no compositor is installed on this machine).
