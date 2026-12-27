# icons/clean: our redraw (layer 2 of the Windows theme)

A set of SVGs of our own, drawn by hand in the style of Windows 11 File Explorer, **clean room** (screenshots only as a reference, no automatic
tracing, no Windows file; rules in `docs/fidelity/icon-cleanroom-process.md`). `audio`, `video`, `image` and `file-ps1` are the exception: neutral drawings of our own, made with no
reference at all. `recycle-bin-empty`, `recycle-bin-full`, `trash`, `user-home`, `drive-network` and `file-lnk-overlay` were drawn from written
descriptions that carried sizes and colours measured on screen captures, without seeing any picture (same document, last sections). Work of the project, GPL-2.0-or-later like the rest.
**Legal risk and the owner's decision: `docs/fidelity/icons-clean.md` (end) and `docs/fidelity/icon-themes.md`.**

- `svg/` artwork (`name[@16|@32|@48][.dark].svg`), `mapping.json` (names, aliases, `file`, `colored`, `sizes`), `palette.json`, `provenance.json`.
- `tools/icons/build_clean_theme.py` generates, at CMake configure time (`CleanTheme.cmake`), the `win11-redrawn` and `win11-redrawn-dark` themes
  (`Inherits=win11-fluent[-dark]`) plus `redrawn-names.json` and `redrawn-aliases.json`; the Qt resource `redrawn_icons` **always** embeds them
  (`pcmanfm/CMakeLists.txt`). It is only consulted when the **Windows** icon theme is active; the Fluent theme does not use it.
- Order in the Windows theme: this redraw > Hayden's icon (downloaded by the user) > Fluent; "Prefer downloaded icons" swaps the first two. Role → source: `docs/fidelity/icon-themes.md`.
- `source/`: artwork delivered by the project owner, **byte for byte** (the gear of `settings` and, since wave 41, the Tux on a hard disk that is the system drive,
  `drive-system`: in place of the downloaded icon whose drawing was the Windows logo); what changed in the copy under `svg/`, the sha256 and the courtesy
  credit for the Tux are in `source/README.md`; `tools/icons/derive_tux_drive.py --check` verifies the derivation.
- Verification: `python3 tools/icons/cleanroom_check.py` and `python3 tools/icons/build_clean_theme.py --check` (the CTest `windows-icons-contract` runs both).
