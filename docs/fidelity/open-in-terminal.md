# Open in Terminal: the terminal starts in the folder

## The problem

"Open in Terminal" always opened the terminal in the home folder on a Debian/Ubuntu/Mint desktop whose `x-terminal-emulator` is an
emulator that ignores the directory it is started in.

Root cause (checked on the owner's machine, 0.3.3):

1. The profile's terminal is `Terminal=xterm`, which is not installed, so `explorerChooseTerminal` (Debug 6, `debug6-qa2.md` F2) falls back to
   `x-terminal-emulator` -> `/etc/alternatives/x-terminal-emulator` -> `/usr/bin/win11terminal` (package win11-like-terminal 0.9.1).
2. The app started it through libfm-qt's `Fm::launchTerminal` (`core/terminal.cpp`): `g_spawn_async` with the folder as working directory and
   `PWD=<folder>`, but no argument naming the folder (`terminals.list` has no entry for `x-terminal-emulator` or `win11terminal`).
3. win11terminal does not use the directory it inherits: `src/view/terminalsession.cpp` starts the shell in
   `m_workingDirectory.isEmpty() ? QDir::homePath() : m_workingDirectory`, and `m_workingDirectory` is only set by its `-d` /
   `--working-directory <folder>` option (`src/main.cpp`).

Also wrong before this change: Tools > Open in Terminal (F4) stayed enabled in a window on a place with no local folder (Recycle Bin, This PC,
Network, a libfm `search://` page). `Fm::launchTerminal` then got no local path and started the terminal in the application's own working
directory (usually the home folder), without a word.

## What the app does now

`Application::openFolderInTerminal` -> `explorerStartTerminal` (`pcmanfm/explorerterminal.cpp`):

- The command (the configured one when its program exists, else the first installed fallback, as before) is split like libfm splits it
  (`g_shell_parse_argv`: quotes and backslashes, no shell) and its program is resolved in the ABSOLUTE entries of `PATH` only.
- The emulator is identified by the file name of the program's final target (`QFileInfo::canonicalFilePath`, so every link is followed:
  `x-terminal-emulator` -> `/etc/alternatives/x-terminal-emulator` -> `win11terminal`); when that name is unknown, the program's own name.
- A known emulator gets its own "start in this folder" option (table below), placed RIGHT AFTER the program, before the arguments the user
  configured (after a `-e <program>` it would belong to that program). When the configured arguments already choose a directory for that
  emulator, nothing is added. The setting itself is never rewritten.
- It is started with `QProcess::startDetached` (program + argument list, no shell): working directory = the folder, `PWD` = the folder, its
  own session (`setsid`), no file descriptor of the app, default signal handlers. The folder name reaches the terminal as one argument,
  byte for byte: spaces, accents, quotes, `$`, `;`, backticks, glob characters, a leading `-`.
- A place without a local folder (`trash:///`, `computer:///`, `network:///`, `search://`) starts nothing (a beep), and Tools > Open in
  Terminal (F4) is disabled on such a page. A folder that cannot be entered shows the error box with the system's reason; it never falls
  back to another folder.

Not kept from libfm's launcher: the `desktop_id`/`launch`/`custom_args` keys of `terminals.list` are no longer read for this command
(the program is started as configured, plus the folder option). The terminal used to RUN programs from `.desktop` files
(`Terminal=true`) still goes through libfm and is unchanged.

## Folder option per emulator

| Emulator (file name of the real program) | Option added | Source | Tested here |
|---|---|---|---|
| `win11terminal` | `-d <folder>` | win11-like-terminal 0.9.1 `src/main.cpp` (`-d`, `--working-directory`) | yes: installed; option read in the source, real binary not started (see below) |
| `gnome-terminal` | `--working-directory=<folder>` | `gnome-terminal --help-all` (GNOME Terminal 3.52.0, installed) | `--help-all` read; fake program in the test |
| `xfce4-terminal` | `--working-directory=<folder>` | `xfce4-terminal(1)` man page (1.1.3, installed) | man page read; fake program in the test |
| `konsole` | `--workdir <folder>` | Konsole handbook, command-line options (https://docs.kde.org/stable5/en/konsole/konsole/command-line-options.html) | not installed: not tested |
| `mate-terminal` | `--working-directory=<folder>` | `mate-terminal(1)` man page | not installed: not tested |
| `lxterminal` | `--working-directory=<folder>` | `lxterminal(1)` man page (https://manpages.debian.org/testing/lxterminal/lxterminal.1.en.html) | not installed: not tested |
| `qterminal` | `-w <folder>` | `qterminal(1)` man page (https://manpages.debian.org/unstable/qterminal/qterminal.1.en.html; `-d` is "dropdown mode" there) | not installed: not tested |
| `alacritty` | `--working-directory <folder>` | `alacritty(1)` man page | not installed: not tested |
| `kitty` | `--directory <folder>` | kitty invocation docs (https://sw.kovidgoyal.net/kitty/invocation/; also `-d`) | not installed: not tested |
| `terminator` | `--working-directory=<folder>` | `terminator(1)` man page | not installed: not tested |
| `tilix` | `-w <folder>` | `tilix(1)` man page (https://man.archlinux.org/man/extra/tilix/tilix.1.en, `-w --working-directory=DIRECTORY`) | not installed: not tested |
| `xterm`, `urxvt`, `st`, `gnome-terminal.wrapper`, `xfce4-terminal.wrapper`, anything else | none: they start in the directory they inherit | the Debian `gnome-terminal.wrapper` (perl, installed) silently drops options it does not know, so a `--working-directory` would be lost there anyway; `gnome-terminal` itself takes the caller's directory | working directory only |

Options that count as "the user already chose a directory" (anywhere before `-e`, `-x`, `--`, `--command`, `--execute`; long forms also as
`--option=value`): win11terminal `-d`, `--working-directory`; kitty `-d`, `--directory`; qterminal `-w`, `--workdir`; tilix `-w`,
`--working-directory`; konsole `--workdir`; the others `--working-directory`.

## Entry points

All of them call `Application::openFolderInTerminal(path)` with:

| Entry point | Folder |
|---|---|
| Tools > Open in Terminal / F4 (`MainWindow::on_actionOpenTerminal_triggered`) | the folder shown (disabled where there is no local folder) |
| Background menu, modern and classic (`View::prepareFolderMenu`) | the folder shown (only for a native folder, as before) |
| Item menu of one folder, modern and classic (`View::onOpenInTerminal`) | that folder |
| Item menu of several folders | one terminal per folder (as before) |
| Classic menu of a mixed selection (`explorerClassicTerminal`) | the folders only |
| Item menu of a file | no "Open in Terminal" entry (as before) |
| Navigation pane menu (`Cmd::Terminal` -> `SidePane::openFolderInTerminalRequested`) | the clicked folder (offered only for a local one) |
| A folder in the search results (`ExplorerSearchModel` rows carry the item's own path) | that folder, not the folder where the search started |

## Tests

- `explorer-terminal` (`tests/content/tst_terminal.cpp`): recorders in a private `PATH` (NUL-separated `argv[0]`, `pwd -P`, `$PWD`, every
  argument), including the Debian layout `bin/x-terminal-emulator -> alt/x-terminal-emulator -> real/win11terminal`. Slots: the owner's case
  (`xterm` missing -> `x-terminal-emulator` gets `-d <folder>`), one row per emulator of the table, six folder names a shell would mangle,
  configured commands with their own directory/arguments (no duplicate, option before `-e`), places without a local folder start nothing,
  a missing folder shows a box and starts nothing, every entry point of a real window (F4, background menu modern + classic, folder item,
  two folders, a file, mixed classic selection, navigation pane request), F4 disabled on `trash:///`.
- `explorer-search-ui` (`openInTerminalOnAFoundFolderUsesThatFolder`): a folder found two levels down opens the terminal there.
- `explorer-nav-ui` (`sidebarMenuActsOnTheClickedPlace`, existing): the navigation pane menu asks for the clicked folder.

The real win11terminal 0.9.1 was checked by hand once, offscreen with a private HOME/XDG and no session bus: started from folder X
without options, `-e sh -c pwd` printed the (private) home folder; with `-d X` it printed X (a folder name with spaces and accents). It is
not part of the automated tests.

# Running what needs a terminal

## Before (checked on 0.3.3 code and by the RED run of the tests below)

libfm-qt decides in `BasicFileLauncher::launchFiles`: a file is "executable" when it has the exec bit and is a program, a desktop entry,
or a TEXT file whose first two bytes are `#!` (`FileInfo::isExecutableType`). Then `launchExecutable`: with Quick Exec on (or a trusted
file) it runs DIRECTLY; otherwise libfm's box asks (Execute / Execute in Terminal / Open / Cancel).

- A script with `+x` and `#!` (`.sh`, `.py`, ...): Quick Exec on, or "Execute" in the box: it ran in the background, no terminal.
- "Execute in Terminal", a desktop entry with `Terminal=true`, an "Open with" program with `Terminal=true`: libfm builds the line with
  `expand_terminal` (legacy `fm-app-info.c` -> `core/terminal.cpp`). It looks the default terminal up in `terminals.list`; a name that is
  not a group there (`x-terminal-emulator`, `win11terminal`) or a missing one ends in its HARD-CODED `xterm -e`. The profile default
  `Terminal=xterm` is not installed on most desktops, so these launches failed.
- A `.sh` without `+x`, or `+x` without `#!`: not executable for libfm, opened with the file type's application (text editor). Unchanged.

## Now

`Launcher::askExecFile` (libfm asks it for every executable that is not trusted; the app now always lets libfm ask, and applies Quick
Exec itself) runs in the user's terminal (the same one as "Open in Terminal": configured when installed, else the fallback), with
working directory = the file's folder, the folder option of the emulator, and the program as an argument list after the emulator's run
separator (no shell):

| What is opened | Quick Exec on | Quick Exec off (libfm's box) |
|---|---|---|
| Text script with `+x` and `#!` | terminal | box; Execute and Execute in Terminal: terminal |
| Program (ELF, AppImage) | directly, as before | box; Execute: directly; Execute in Terminal: terminal |
| Desktop entry with `Terminal=true` | terminal (`Exec` field codes: `%f %F %u %U %i` and the deprecated ones removed, `%c` = Name, `%k` = the entry, `%%` = `%`; `Path=` is the folder, else the entry's folder) | box; Execute / Execute in Terminal: terminal |
| Other desktop entries | libfm, as before | libfm's box, as before |
| No `+x`, or no `#!` | opened with its application, never run | same |

Run separator per emulator (`explorerTerminalExecArguments`): `-e` for win11terminal (`src/main.cpp`: `-e`, `--command` or `--`, the
rest is the program), konsole, alacritty, xterm, `x-terminal-emulator` and unknown ones (Debian policy for x-terminal-emulator); `--` for
gnome-terminal (`--help-all`); `-x` for xfce4-terminal (man page), mate-terminal, terminator; nothing for kitty (positional program).
Not tested with the real programs except win11terminal's source; lxterminal, qterminal and tilix take `-e` as ONE string in their
documentation, so a program path with spaces may be split there (not tested).

What win11terminal does when the program ends (source, `src/view/terminalsession.cpp`): with the profile's default close-on-exit, exit
code 0 closes the tab/window; another code keeps it open with `[process exited with code N]` and "You can now close this terminal with
Ctrl+D, or press Enter to restart."

## Programs marked Terminal=true ("Open with", default application): libfm-qt patch 0012

"Open with" a program whose desktop entry has `Terminal=true` (htop, vim, nano...), from the menu or as the default application of a
file type, goes through libfm's `launchWithApp` -> `fm_app_info_launch_uris` -> `expand_terminal` (not reachable from the app:
non-virtual, `expand_terminal` not exported). Two changes:

- `Settings::setTerminal` gives libfm the terminal that is really there (`Fm::setDefaultTerminal`; the setting keeps what the user
  wrote): the configured one when installed, else the fallback of Open in Terminal; when that is a link and PATH reaches its real
  program by its own name (`x-terminal-emulator` -> `/usr/bin/win11terminal`), the real name.
- libfm-qt patch `patches/libfm-qt/0012-terminal-default-without-list-entry.patch`: a default terminal that is not a group of
  `terminals.list` runs itself with `-e` instead of the hard-coded `xterm -e`; `[x-terminal-emulator]` and `[win11terminal]`
  (`open_arg=-e`) are added to the list. Emulators in the list keep their own syntax (gnome-terminal `-x`, ...).

The folder option (`-d`) is not given here: libfm builds this line, and the program gets its file as an absolute path. No terminal
installed at all: libfm's error box ("Failed to execute child process “xterm”"), as before.

## Tests (parts 2 and 3)

`explorer-terminal`: `anExecutableScriptRunsInTheTerminalInItsFolder` (`.sh`, `.py`, a name with accents, `$`, `;` and a quote: the fake
`x-terminal-emulator` -> `win11terminal` gets `-d <folder> -e <script>`, working directory = folder, the script is not also run directly),
`theBoxStillAsksAndBothRunButtonsUseTheTerminal` (libfm's real box, Execute and Execute in Terminal), `aProgramRunsDirectlyUnlessAskedForTheTerminal`
(a copy of `/bin/true`), `aScriptWithoutTheExecBitOrShebangIsNotRun`, `aDesktopEntryWithTerminalTrueRunsInTheTerminal`,
`theRunSeparatorFollowsTheEmulator`. RED on the previous `Launcher` (7 slots: no terminal started), GREEN after.
`openWithAProgramMarkedTerminalUsesTheUsersTerminal` (the app's `Launcher::launchWithApp` on a private desktop entry
`Exec=/bin/echo p13-app %f`, `Terminal=true`: owner's case `xterm` missing -> `x-terminal-emulator -e /bin/echo p13-app <file>`,
`win11terminal -e ...`, `gnome-terminal -x ...` from the list, an unknown name `-e ...`), `theDefaultApplicationMarkedTerminalUsesTheUsersTerminal`
(double click on a `.txt` whose default application, in the private `mimeapps.list`, is that entry), `noTerminalAtAllShowsTheErrorBox`.
RED against the library without 0012 (3 rows and the default-application slot: "Failed to execute child process “xterm”"), GREEN with it.
