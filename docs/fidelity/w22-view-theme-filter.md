# Wave 22 — persistent view mode, theme, Home Filter

## 1. Persistent view mode (and sorting)
- `pcmanfm/explorerfolderviews.*`: `<profile>/folder-views.json` (QSaveFile = atomic, 0600, written IMMEDIATELY on every choice; at most 4000 folders, the oldest drop out first). Key = path (native or URI) as text: nothing touches disk/network besides the file itself. It stores the Explorer id (`xl l m s list details`; `tiles content` on This PC, key `computer:///`), the sort column and the sort order.
- The default of the folders with no choice of their own is chosen in Preferences > Folders since p19 (`folder-view-default.md`); until 0.4.1 it was the last choice made anywhere (`[FolderView] ExplorerMode`). `[FolderView] RememberViews` (default on) = "Lembrar as configurações de exibição de cada pasta" (Remember each folder's view settings) (Folder Options > View mode). Off: nothing per folder; every folder opens with the default.
- "Aplicar às Pastas" (Apply to Folders) / "Redefinir Pastas" (Reset Folders) (Folder Options) forget everything remembered per folder; Apply also makes the current view and sort the default.
- Home has no view modes (nothing to remember). libfm's "customized" folders (`dir-settings.conf`) stay as they were; the new store takes priority for mode and sorting.
- Tests: `tests/content/tst_viewpersist.cpp` (`W22_MUTATE_NOWRITE=1` turns writing off: fails).

## 2. Theme: `[Appearance] Theme = system|light|dark`
- Preferences > Display > Theme (`themeMode`): "Usar configuração do sistema" (Use system setting) / "Claro" (Light) / "Escuro" (Dark); takes effect immediately (no OK) and is saved immediately. `pcmanfm/explorertheme.*`: Light/Dark = `QStyleHints::setColorScheme` + the `ExplorerDialogSkin::paletteFor(dark)` palette on the application (what every window reads in `ExplorerAnimation::darkMode`); System = `setColorScheme(Unknown)` + `QApplication::setPalette(QPalette())`: Qt takes over again (follows the desktop in real time, as before the preference). `Application` applies the stored value before any window.
- Fix found by the test: the file list kept the old ink after a live switch (`setStyleSheet` restores the saved palette): `explorerApplyContentTheme` applies the stylesheet before the palette and `View` re-checks one turn later.
- Tests: `tests/content/tst_themepref.cpp`.

## 3. Home > Filter (measured in the VM: `.state/p8/w22-ref/filtro/RESUMO.md`)
- `pcmanfm/explorerhomefilter.*`: button (59 px plate + text, outline / filled funnel when highlighted, text "Filtro" (Filter) or the type name, chevron) and popup (224x230, 7 rows of 32 px, 6x6 dot, hover plate inset 4); it only appears on Home, after View. The funnel is drawn in code (neither Fluent nor the Windows set has a funnel; Fluent's `filter` role is three bars).
- Filters the three pills by TYPE (extension); with an active filter the "Quick access" group disappears and the pills move up to y=12 (viewport). The state belongs to the page: leaving and coming back, or a new tab, starts with no filter, on Recent.
- Tests: `tests/home/tst_homefilter.cpp` (pixels light/dark, DPR 1/1.5/2).
