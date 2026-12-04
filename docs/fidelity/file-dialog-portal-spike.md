# Spike: ExplorerQt's `FileChooser` portal backend — measured feasibility

Date: 2026-11-30. Machine: Linux Mint / Cinnamon (`XDG_CURRENT_DESKTOP=X-Cinnamon`), `xdg-desktop-portal 1.20.0+ds-2ubuntu1`, backends `xapp` and `gtk`, `dbus-daemon 1.14.10`.
Everything was measured in a **private session** (HOME/XDG_*/TMPDIR/XDG_RUNTIME_DIR in `~/.hermes/cache/scratch/w31-portal-xPgB`, own `dbus-daemon` on its own socket, system bus pointed to a nonexistent socket, Xephyr on `:77`).
Nothing was written to `~/.config`, `~/.local` or `/usr`; the real session's `xdg-desktop-portal` was neither touched nor restarted. Scripts in `tools/portal-spike/`.

**Short answers**

| # | Question | Measured answer |
|---|---|---|
| 1 | Is a `.portal` in `~/.local/share/xdg-desktop-portal/portals/` discovered? | **NO** in 1.20.0 (it reads only `/usr/share/xdg-desktop-portal/portals`). The project's §4.3 was wrong. It works via **`XDG_DESKTOP_PORTAL_DIR`** (environment variable of the service) |
| 1 | Does `~/.config/xdg-desktop-portal/portals.conf` win over the system's `x-cinnamon-portals.conf`? | **YES**, and it **replaces** (does not merge): the keys of the system file have to be copied |
| 2 | full route client → portal → backend → client | **WORKS** (Python-Gio, `zenity` with `GTK_USE_PORTAL=1`, Qt 6.8.3 with `QT_QPA_PLATFORMTHEME=xdgdesktopportal`), with 1 serious trap (race in Qt, §2.4) |
| 3 | Does `~/.local/share/dbus-1/services/*.service` activate the backend? | **YES** in the private dbus-daemon; in the real one (`dbus-daemon` 1.14, not dbus-broker) the `dbus-daemon(1)` doc lists this directory (I did not change the real one) |
| 4 | reversible? | **YES**: few files (+ generated symlinks); the portal only rereads the configuration **at startup** |
| 4 | who does the fallback if the backend fails? | **NOBODY in the portal**: it uses **only one** backend per interface; failure = error/`response 2` or a hang. Fallback only if **our backend** does it (delegating to `gtk`) |
| 5 | apps that use the portal without configuration | **only Flatpak** for sure; GTK3 only with `GTK_USE_PORTAL=1`; Firefox/Electron UNCERTAIN |
| 6 | `QPlatformTheme` plugin | **unnecessary**: Qt 6.8.3's `xdgdesktopportal` theme reaches the backend; the system's Qt 6.4.2/5.15 have neither this plugin nor private headers |

---

## 1. Discovery and backend choice (xdg-desktop-portal 1.20.0 installed)

### 1.1 `portals.conf` search order: documented vs. observed
Doc (`portals.conf(5)`, downloaded from `flatpak.github.io/xdg-desktop-portal/docs/portals.conf.html`): by location (highest precedence first) `$XDG_CONFIG_HOME`, `$XDG_CONFIG_DIRS`, `sysconfdir`, `$XDG_DATA_HOME`, `$XDG_DATA_DIRS`, `datadir`; in each location it looks for `xdg-desktop-portal/<desktop>-portals.conf` and, if there is none, `portals.conf`.
Observed (`G_MESSAGES_DEBUG=all xdg-desktop-portal -v`, baseline without any file of mine):

```
XDP: Looking for portals configuration in '$XDG_CONFIG_HOME/xdg-desktop-portal/x-cinnamon-portals.conf'
XDP: Looking for portals configuration in '$XDG_CONFIG_HOME/xdg-desktop-portal/portals.conf'
XDP: Looking for portals configuration in '/etc/xdg/xdg-desktop-portal/x-cinnamon-portals.conf'   (… /etc/xdg-desktop-portal/…, $XDG_DATA_HOME/…, /usr/local/share/…)
XDP: Looking for portals configuration in '/usr/share/xdg-desktop-portal/x-cinnamon-portals.conf'
XDP: Preferred portals for interface 'default': xapp, gtk
XDP: Using portal configuration file '/usr/share/xdg-desktop-portal/x-cinnamon-portals.conf' for desktop 'x-cinnamon'
XDP: load portals from /usr/share/xdg-desktop-portal/portals
```
With my user `portals.conf` (`FileChooser=explorerqt;gtk;`): `Using portal configuration file '<cfg>/xdg-desktop-portal/portals.conf' for non-specific desktop`. **The user's file wins over the system's `x-cinnamon-portals.conf`** (precedence is by *location* before the desktop-specific name). **The first file found wins, without merging**: with a `portals.conf` containing only the FileChooser line, the `default=` disappears and the portal falls back to the old `UseIn` mechanism (`Choosing xapp.portal for …Settings via the deprecated UseIn key`, `Choosing gtk.portal … as a last-resort fallback`). So the user's conf **has to copy** `default=xapp;gtk;` and `Secret=gnome-keyring;` from the system's.

### 1.2 Where the `.portal` lives: what does **not** work and what does
Scenario T1 (`explorerqt.portal` in `$XDG_DATA_HOME/xdg-desktop-portal/portals/` + user `portals.conf`):
```
XDP: Preferred portals for interface 'org.freedesktop.impl.portal.FileChooser': explorerqt, gtk
XDP: load portals from /usr/share/xdg-desktop-portal/portals         <- this directory only
XDP: Found 'explorerqt' in configuration for org.freedesktop.impl.portal.FileChooser
XDP: Requested explorerqt.portal is unrecognized
XDP: Found 'gtk' in configuration for org.freedesktop.impl.portal.FileChooser
XDP: Using gtk.portal for org.freedesktop.impl.portal.FileChooser (config)
```
T2 (`.portal` in another directory of `XDG_DATA_DIRS`): identical, **not discovered**. An unknown `.portal` is ignored and the portal uses the **next** in the list (`gtk`), with no visible error.
T3/T4 (`XDG_DESKTOP_PORTAL_DIR=<folder>`, the portal's own test variable; `strings /usr/libexec/xdg-desktop-portal` shows `XDG_DESKTOP_PORTAL_DIR`): the portal starts reading **`.portal` and `portals.conf` only from that folder** (the `.conf` files of `$XDG_CONFIG_HOME` and of the system are no longer seen; T3 without a conf in the folder fell back to `UseIn`):
```
XDP: Looking for portals configuration in '<folder>/x-cinnamon-portals.conf'
XDP: Looking for portals configuration in '<folder>/portals.conf'
XDP: load portals from <folder>
XDP: Found 'explorerqt' in configuration for org.freedesktop.impl.portal.FileChooser
XDP: Using explorerqt.portal for org.freedesktop.impl.portal.FileChooser (config)
```
Conclusion: **without root, the only way found to register a new backend is to define `XDG_DESKTOP_PORTAL_DIR` in the environment of the `xdg-desktop-portal` service** (systemd user drop-in, §7) and populate that folder with symlinks of the system's `.portal` files + ours + a `portals.conf`. Side effect: while the variable exists, new `.portal` files installed by apt only show up after `refresh` (hence the `ExecStartPre=-… refresh`).
Only the first item of the list is used: `explorerqt;gtk;` → `Using explorerqt.portal …`; `gtk` does **not** become a runtime spare (proved in §4).

## 2. Fake backend + full route

`tools/portal-spike/fake_filechooser_backend.py` (Python3 + the system's `gi`/Gio: `/usr/bin/python3 -c 'import gi'` → 3.48.2; `python3-dbus` 1.3.2 also exists; the `python3` in PATH is another one and does **not** have `gi`). It exports on `/org/freedesktop/portal/desktop` the interface `org.freedesktop.impl.portal.FileChooser` (`OpenFile/SaveFile/SaveFiles` + property `version`) and `org.freedesktop.impl.portal.Request.Close` on the `handle`. The installed **frontend**'s version is 4 (`gdbus … Properties.Get org.freedesktop.portal.FileChooser version` → `<uint32 4>`); for the backend (`impl`) I export `1` (UNCERTAIN whether the gtk backend exports another: I did not introspect).
Modes (file `mode` read at every call): `ok`, `cancel`, `other`, `hang`, `slow:N`, `dbuserror`, `crash`, `delegate:<dbus-name>`.
Client: `tools/portal-spike/portal_client.py` (subscribes to `Response` on the expected handle before calling, as GTK does).

### 2.1 Full call with all options (Python client)
```
CALLED handle=/org/freedesktop/portal/desktop/request/1_25/spike1796042604136
RESULT response=0 results={'uris': ['file:///tmp/portal-spike/x.txt']} elapsed=0.00
```
What the backend recorded (JSON-lines; the portal adds `modal`, `multiple`, `directory` and `current_folder` arrives with a NUL):
```
OpenFile app_id='' parent_window='x11:0x4a00007' title='Abrir arquivo do spike'
 options: accept_label='Escolher' modal=true multiple=true directory=false
  filters=[['Texto',[[0,'*.txt'],[0,'*.[mM][dD]']]],['Imagens',[[1,'image/png']]]]
  current_filter=['Texto',[[0,'*.txt'],[0,'*.[mM][dD]']]]
  choices=[['enc','Codificação',[['utf8','UTF-8'],['l1','Latin-1']],'utf8']]
  current_folder=[47,104,111,109,101,…,115,0]  (= "/home/pedro/Documentos\0")
SaveFile  options: accept_label='Salvar' current_name='relatório.txt' current_file="/home/pedro/velho.txt\0" current_folder="/home/pedro\0"
SaveFiles options: files=[b"a.txt\0", b"b.txt\0"] current_folder="/home/pedro\0"
OpenFile  options: {directory: true}
```
The **frontend validates** `filters` (`Expected type 'a(sa(us))' for option 'filters'`) and requires `current_filter` to be present in `filters` (`InvalidArgument: current_filter, if specified, must be present in filters list`): the backend never sees invalid input. `app_id` comes **empty** for a non-sandboxed app (`Adding derived host app ''`).

### 2.2 Answers and failures (client → portal → backend)
| Backend mode | What the client received |
|---|---|
| `ok` | `response=0 uris=[file://…/x.txt]` (SaveFile, SaveFiles and `directory` likewise) |
| `cancel` | `response=1 results={'uris': []}` (the portal adds an empty `uris`) |
| `other` | `response=2` |
| `dbuserror` (D-Bus error in the method) | `response=2`: the portal swallows the error |
| `slow:3` | `response=0` after 3.01 s (the portal does not impose a short deadline) |
| `hang` (never answers) | **no answer for 40.04 s** (my client's limit); the portal has no *timeout*; on calling `Request.Close` the backend received `Request.Close`. **No fallback** to another backend |
| `crash` (backend dies with the call pending) | immediate `response=2` (`Backend call failed: Message recipient disconnected from message bus without replying`) |
| **absent** backend (no process and no `.service`) | immediate `response=2` (`The name …explorerqt was not provided by any .service files`) |
| `.service` with `Exec=/bin/false` or a nonexistent binary | **the `OpenFile` call to the portal itself fails**: `DBUSERR …Spawn.ChildExited: Erro ao chamar StartServiceByName … exited with status 1` |
| `.service` with `Exec=/bin/sleep 300` (the process starts and **never registers the name**) | `OpenFile` stayed **without a return for >10 s** (my client's method deadline; `session.conf` has `service_start_timeout=120000`). The portal **kept answering** other interfaces (`Settings.Read` in 7 ms). Exact time until the error: **UNCERTAIN** (I measured >10 s; 120 s is the config value, not observed to the end) |

### 2.3 Real clients
* **GTK3 (`zenity 3.44.2`) with `GTK_USE_PORTAL=1`**: `zenity --file-selection` → output `/tmp/portal-spike/x.txt`, exit 0; `--save` likewise (`current_name='novo.txt'`, `current_folder`); cancelling → exit 1. The backend received `OpenFile title='Zenity via portal' options: accept_label='_OK' modal=false multiple=false directory=false filters=[['Texto',[[0,'*.txt'],[0,'*.md']]],['Todos',[[0,'*']]]]`. **Without `GTK_USE_PORTAL=1` zenity opened GTK's own dialog** (it stayed open until the `timeout 5`, 0 calls to the backend).
* **Qt 6.8.3 (the repo's SDK) with `QT_QPA_PLATFORMTHEME=xdgdesktopportal`** (`qt_open_test.cpp`): `QFileDialog::getOpenFileName/getOpenFileNames/getSaveFileName/getExistingDirectory` → the fake backend received `OpenFile title='Abrir (Qt spike)' options: modal=true multiple=false directory=false filters=[['Texto ',[[0,'*.txt'],[0,'*.md']]],['Todos ',[[0,'*']]]] current_folder="/home/pedro\0"` and the app printed `RESULT <x.txt>`; `SaveFile current_name='novo.txt'`; `directory=true`; `multiple=true`; cancelling → empty string. (Qt sends the filter name with a trailing space: `'Texto '`.)

### 2.4 TRAP: `Response` race in Qt 6.8, a backend that is too fast hangs the app
Qt's `QXdgDesktopPortalFileDialog` (source `qxdgdesktopportalfiledialog.cpp`, v6.8.3) only subscribes to `Response` **after** receiving the call's handle. With the backend answering in ~1 ms the signal arrives before the subscription and the app is left hanging. Measured (8 runs, `timeout 6 s`):

| backend latency | answered | hung |
|---|---|---|
| instantaneous (`ok`) | 1/8 | 7/8 |
| instantaneous `cancel` | 2/8 | 6/8 |
| 50 ms | 8/8 | 0 |
| 300 ms | 8/8 | 0 |
| `--min-reply-ms 150` (`ok` and `cancel`) | 8/8 and 8/8 | 0 |

GTK3 (zenity) does not suffer (it subscribes first). **Design rule: never answer before ~150 ms**, including on the error/cancel paths (a real dialog takes seconds; the risk is in the "fast failure" paths).
Two other Qt peculiarities: (a) it reads `FileChooser.version` **asynchronously** at startup; if the app opens a dialog before the first event loop cycle, it falls to the base theme (GTK3): `qt_open_test` spins the loop 600 ms beforehand (`SPIKE_NO_WARMUP=1` turns it off); (b) if the `OpenFile` **call** to the portal returns a D-Bus error (e.g. a broken `.service`), Qt **falls back to the base theme's dialog** (code `failedToOpen`); if `response 2` comes, it just rejects.

## 3. Activation by `.service`

**Private session** (own dbus-daemon with the system's `session.conf`, `<standard_session_servicedirs/>`): with the backend stopped, `$XDG_DATA_HOME/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` (`Exec=` with arguments) was used by the first call:
```
RESULT response=0 results={'uris': ['file:///…/x.txt']} elapsed=0.05        # 1st call: activated the backend (0.05 s)
org.freedesktop.impl.portal.desktop.explorerqt  37746 fake_filechoose …      # activated process (busctl --user list)
RESULT response=0 … elapsed=0.00                                              # 2nd call, already active
… (idle-exit) …  busctl: explorerqt   (activatable)                           # back to "activatable"
```
The `dbus-1/services` directory **did not exist** when the daemon started and was created afterwards: activation worked anyway. `Exec` does not go through a shell: absolute path + space-separated arguments.
**Real session (read-only)**:
* `dbus-daemon 1.14.10` (**not** dbus-broker): `/usr/bin/dbus-daemon --session --address=systemd: --nofork --nopidfile --systemd-activation --syslog-only` (pid 1371).
* `man dbus-daemon`: default directories of the session bus = `$XDG_RUNTIME_DIR/dbus-1/services`, **`$XDG_DATA_HOME/dbus-1/services` (default `~/.local/share`)**, `$XDG_DATA_DIRS/dbus-1/services`, `${datadir}`; "if found in more than one, **the first wins**": a user `.service` with the same name **overrides** the system's (never use the name `…desktop.gtk`).
* The real daemon has `XDG_DATA_DIRS=/home/pedro/.local/share/flatpak/exports/share:/var/lib/flatpak/exports/share:/usr/local/share/:/usr/share/:/var/lib/snapd/desktop` and **no** `XDG_DATA_HOME` ⇒ the default `~/.local/share` applies. Today `~/.local/share/dbus-1` **does not exist**.
* With `--systemd-activation`, services **with** `SystemdService=` are started by systemd; those without that field (ours) are run directly by the dbus-daemon, **inheriting the daemon's environment**, which (keys read from `/proc/1371/environ`) only has `XDG_DATA_DIRS`, `XDG_RUNTIME_DIR`, `DBUS_SESSION_BUS_ADDRESS`: **no `DISPLAY`/`XAUTHORITY`**. The manager's environment (`systemctl --user show-environment`) **has** `DISPLAY`, `XAUTHORITY`, `XDG_CURRENT_DESKTOP`. A backend with a Qt/xcb UI needs `DISPLAY`: either the `.service` uses `SystemdService=` with a user unit (like gtk: `xdg-desktop-portal-gtk.service`), or the backend imports systemd's environment at startup. **UNCERTAIN/NOT TESTED on the real system.** (My private test worked because the private dbus-daemon inherited `DISPLAY=:77`.)
* `~/.config/systemd/user/` **already exists** (there are user units): the drop-in does not create a new top-level directory.

## 4. Reversibility, restart and coexistence

**Reread**: `xdg-desktop-portal` reads `portals.conf`/`.portal` **only at startup**. Test: with the portal running on `explorerqt`, I changed the line to `FileChooser=fakegtk;` **without restarting**: the next call still went to `explorerqt` (`…/x.txt`). After restarting the portal (`xdg-desktop-portal -v -r`, the private equivalent of `systemctl --user restart`) it went to `fakegtk` (`…/gtk.txt`; `Using fakegtk.portal for …FileChooser (config)`). `FileChooser=none` + restart: the interface `org.freedesktop.portal.FileChooser` **disappears** (`UnknownMethod`; `gdbus introspect | grep -c` → 0), so **`none` does not serve as "turn off"**.
**Safe restart command (documented, NOT run on the real system)**: `systemctl --user daemon-reload && systemctl --user restart xdg-desktop-portal` (real unit: `Type=dbus`, `BusName=org.freedesktop.portal.Desktop`, `FragmentPath=/usr/lib/systemd/user/xdg-desktop-portal.service`, no drop-ins). A dialog open at that instant is aborted.

**Who does the fallback if ours fails?** Measured: nobody, in the portal. List `explorerqt;gtk` ⇒ the portal uses **only the 1st that exists**; `gtk` only comes in if the 1st's `.portal` is **unknown** (missing file), never because of a failure/hang at run time. For GTK/Electron/Flatpak apps via portal: `crash`/absent → `response 2` (the app shows error/cancelled); `hang` → the app **waits without a deadline**; broken `.service` → error opening the dialog. Only Qt has its own fallback (§2.4b).

**Safe failure mode (implemented and tested in the fake): a wrapper that delegates.** `explorerqt --portal-backend` must, on receiving `OpenFile/SaveFile/SaveFiles`:
1. try to open the ExplorerQt dialog (child process with a startup deadline, e.g. 3 s);
2. if it cannot (no display, child crash, incompatible version), **forward the same call** to `org.freedesktop.impl.portal.desktop.gtk` and return its answer;
3. if not even that, answer `response 1` (cancel), **never stay mute**, always with ≥150 ms (§2.4);
4. forward `Request.Close` to the child/forward.

Tests (`delegate:` mode): target `…fakegtk` → `response=0 uris=[…/gtk.txt] elapsed=0.16` (Python client) and via Qt `RESULT …/gtk.txt`; nonexistent target `…nope` → `response=1` in 0.15 s, log `delegate-failed … ServiceUnknown`, and Qt 8/8 without hanging. **Limits**: the real delegate (gtk) was not exercised; forwarding `Close` to the target is not in the prototype; delegating to `gtk` presupposes `xdg-desktop-portal-gtk` installed (today it is; it is the default of `x-cinnamon-portals.conf`).
Switch without deleting files: `portal-optin.sh off` (regenerates `portals.conf` **without** the FileChooser line ⇒ back to the system default, `gtk`) + portal restart.

## 5. Which apps use the portal on this machine without configuration (package/environment facts)

Read (read-only):
* `systemctl --user show-environment`: **`QT_QPA_PLATFORMTHEME=kde`** (+ `plasma-integration 5.27.11`, `KDEPlasmaPlatformTheme.so` in Qt5); `GTK_USE_PORTAL`/`GDK_DEBUG` **not** defined.
* System Qt: `libqt6gui6t64 6.4.2`, `libqt5gui5t64 5.15.13`; Qt6's `platformthemes/` only has `libqgtk3.so`; Qt5's has `KDEPlasmaPlatformTheme.so`, `libqgtk2.so`, `libqgtk3.so`; **no `libqxdgdesktopportal.so`**. Test: `qt_open_test_qt5` (Qt 5.15.13) with theme `xdgdesktopportal`/`kde`/`gtk3` → **0 calls** to the backend. The repo's 6.8.3 SDK **has** `libqxdgdesktopportal.so`.
* Installed Flatpaks (`flatpak list`): **Google Chrome**, Emote, Bottles, Packet, PeaZip, Mission Center. The Chrome Flatpak's metadata declares `QT_QPA_PLATFORMTHEME=xdgdesktopportal`. That every Flatpak app (GTK/Chromium) uses the portal: **UNCERTAIN** per app (from memory; it is Flatpak's design).
* **Firefox** 160.0.1 (Mint deb): `libxul.so` contains the preferences `widget.use-xdg-desktop-portal.file-picker`/`…open-uri` and `GTK_USE_PORTAL`; the **default value** is **UNCERTAIN** (I did not find it in `omni.ja`; from memory, "auto: only in a sandbox"). I did not run the browser.
* **Electron**: `claude-desktop 6.28899.6` (deb) and `/opt/Antigravity`; portal use depends on the Electron version and flags (`--ozone-platform`, `GTK_USE_PORTAL`): **UNCERTAIN**. (Incident: when trying `antigravity --version` the app *opened* under the private HOME and was ended by the timeout; nothing was written outside the scratch.)
* GTK3: **only with `GTK_USE_PORTAL=1`** (measured). GTK4: **UNCERTAIN** (no test app).
* Summary: **without configuration, only Flatpak apps go through the portal for sure** (maybe Firefox/Electron). Native GTK/Qt apps use their own dialogs. A portal backend **alone does not change** Cinnamon's day-to-day; it covers Flatpak and whatever the user configures (`GTK_USE_PORTAL=1`, `QT_QPA_PLATFORMTHEME=xdgdesktopportal` in a Qt that has the plugin).

## 6. Qt: `QPlatformTheme` plugin (option b) vs. portal

Measured numbers: system Qt6 **6.4.2** (`libQt6Gui.so.6.4.2`; **without** `qt6-base-dev`/`qt6-base-private-dev`: `/usr/include/x86_64-linux-gnu/qt6` does not exist), system Qt5 **5.15.13** (`qtbase5-dev` installed, **without** `qtbase5-private-dev`: `find /usr/include -name qplatformtheme.h` empty), ExplorerQt SDK **6.8.3** (`.deps/Qt/6.8.3/gcc_64`, with QPA headers in `include/QtGui/6.8.3/QtGui/qpa/`). The QPA ABI changes per minor version (doc `qpa.html`), so a plugin compiled against 6.8.3 does not serve 6.4.2/5.15.13, and for these the private headers are missing (it does not compile without root). **There is no single plugin.**
**Recommendation**: the portal **already covers** the Qt apps **whose Qt has `libqxdgdesktopportal.so`** (proved with 6.8.3: `getOpenFileName` landed on the fake backend with filters/folder/title, §2.3). The system's Qt 6.4.2/5.15 do not have the plugin in this distribution: they do not reach the portal and the `QPlatformTheme` plugin would not reach them either without private headers. Conclusion: **plugin unnecessary** (discard); the system's Qt apps stay out of reach (UNCERTAIN whether a package exists that brings the plugin for 6.4.2/5.15: I did not query `apt-cache`).

## 7. Recommended design of the opt-in installer (prototype tested only in a file sandbox)

`tools/portal-spike/portal-optin.sh` — commands `status | install --exec "<cmd>" | refresh | off | on | uninstall`; it does **not** call `systemctl` unless `PORTAL_OPTIN_SYSTEMCTL=1`. Files created (all the user's, exactly these):

| File | Contents |
|---|---|
| `~/.local/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` | `[D-BUS Service]` `Name=org.freedesktop.impl.portal.desktop.explorerqt` `Exec=<abs>/explorerqt --portal-backend` (see §3 about `DISPLAY`/`SystemdService`) |
| `~/.local/share/explorerqt/portal/explorerqt.portal` | `[portal]` `DBusName=org.freedesktop.impl.portal.desktop.explorerqt` `Interfaces=org.freedesktop.impl.portal.FileChooser;` `UseIn=none-explorerqt` (without a real `UseIn`, so the portal never picks ours by inheritance) |
| `~/.local/share/explorerqt/portal/portals.conf` | copy of `/usr/share/xdg-desktop-portal/<desktop>-portals.conf` (today `default=xapp;gtk;` and `Secret=gnome-keyring;`) **+** `org.freedesktop.impl.portal.FileChooser=explorerqt;gtk;` (the 2nd item is documentation only: the portal uses 1) |
| `~/.local/share/explorerqt/portal/*.portal` (symlinks) | one per `/usr/share/xdg-desktop-portal/portals/*.portal` (4 today) |
| `~/.local/share/explorerqt/portal-state` | `on`/`off` + `Exec=` line |
| `~/.config/systemd/user/xdg-desktop-portal.service.d/explorerqt.conf` | `[Service]` `Environment=XDG_DESKTOP_PORTAL_DIR=%h/.local/share/explorerqt/portal` `ExecStartPre=-<abs>/portal-optin.sh refresh` (the `-` ignores failure: if ExplorerQt goes away the portal starts all the same; `refresh` rereads the system's `.portal` files and conf at every startup) |

Flow: `install` creates the files and regenerates the folder → the user (or the installer, **with confirmation**) runs `systemctl --user daemon-reload && systemctl --user restart xdg-desktop-portal`. `uninstall` removes exactly those files (+ `rmdir` of the empty directories) and asks for the same restart. `off` = switch without deleting. `status` lists `[x]/[ ]` per file + state.
Prototype test (file sandbox, private `HOME/XDG_*`): 0 files → `install` created 4 files + 4 symlinks; `off` took the FileChooser line out of the generated conf; `on` put it back; `uninstall` → **0 files left**. The `systemctl`/drop-in part **was not exercised** (there is no private systemd): **UNCERTAIN** that the drop-in's `Environment=` reaches the activated process (the system unit is activated via `SystemdService=`, so drop-ins apply: documented systemd behavior, not tested here).
**What the user sees**: nothing changes until it is turned on; once on, the file dialog of Flatpak/apps with a portal becomes ExplorerQt's; turning it off (`off` or `uninstall` + portal restart) gives the GTK dialog back. If ExplorerQt is uninstalled without `uninstall`, the `.service` points to a nonexistent binary ⇒ `OpenFile` fails with `Spawn.ChildExited` (apps without a fallback are left without a dialog) ⇒ the package must call `portal-optin.sh uninstall` in post-removal.

## 8. Risks
1. **A resident service = single point of failure** for every app via portal (hang without a deadline, §2.2). Mitigation: a wrapper that delegates to `gtk`, a 3 s startup deadline, an answer ≥150 ms, a health probe in `status`.
2. **`XDG_DESKTOP_PORTAL_DIR` is a test variable of the portal** (not documented for users): it may change in a future version; it **replaces all** configuration (the system's and the user's conf stop applying) ⇒ `refresh` has to recopy the system conf at every startup.
3. Qt's race (§2.4) and `DISPLAY` in the activation environment (§3).
4. The dialog sees the whole disk and serves sandboxed apps: return only `file://`; for Flatpak, the portal needs to translate via `xdg-document-portal` (**UNCERTAIN**, I did not test a real Flatpak).
5. Restarting the portal drops dialogs in progress.
6. A system update that swaps `x-cinnamon-portals.conf`: `refresh` recopies it at the next startup.

## 9. UNCERTAIN / not proved
* Exact time of the error when the activated process never registers the name (I measured >10 s; 120 s only from the config).
* Real drop-in/`systemctl --user` (nothing run on the real system).
* `DISPLAY` of the backend activated directly by the real dbus-daemon; choice between `SystemdService=` and direct exec.
* Version of the `impl.FileChooser` interface exported by `xdg-desktop-portal-gtk` (I used `1`).
* Portal use by Firefox/Electron/Chromium/GTK4 (package facts only).
* Real Flatpak (document portal/`file://`); `parent_window` `x11:<XID>`/`wayland:` (I did not read "Window Identifiers": I only forwarded `x11:0x4a00007`, which the backend received intact).
* Delegation to the real `xdg-desktop-portal-gtk` and forwarding of `Close`.
* A package with `libqxdgdesktopportal.so` for the distribution's Qt 6.4.2/5.15.

## 10. Reproduction
`tools/portal-spike/`: `session.sh start|stop|env <scratch>` (Xephyr `:77` + private dbus), `helper-startportal.sh`, `helper-startbackend.sh`, `fake_filechooser_backend.py`, `portal_client.py`, `qt_open_test.cpp`, `helper-qt-loop.sh`, `helper-mon.sh`, `helper-shot-during.sh`, `portal-optin.sh`. The `helper-*` scripts expect `$S` (scratch) and a copy without the `helper-` prefix in `$S/bin`.
Sources: `flatpak.github.io/xdg-desktop-portal/docs/` (`portals.conf`, `writing-a-new-backend`, `doc-org.freedesktop.impl.portal.FileChooser`, `doc-org.freedesktop.portal.FileChooser`), qtbase v6.8.3 (`qxdgdesktopportaltheme.cpp`, `qxdgdesktopportalfiledialog.cpp`, via raw.githubusercontent.com), local `man dbus-daemon`, logs `G_MESSAGES_DEBUG=all xdg-desktop-portal -v`.
