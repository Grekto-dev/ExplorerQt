# A09 view modes: public function and (not yet done) wiring

`PCManFM::explorerApplyViewMode(TabPage*, id)` (pcmanfm/explorercontent.h) applies one row of the measured table
(`xl l m s list details`; `tiles`/`content` return false and leave the page untouched). It goes through
`TabPage::setViewMode`, i.e. `View::setViewMode`: the QListView/QTreeView libfm-qt recreates gets
`applyRubberBandStyle()` (local `ExplorerContentStyle`, `explorerContent` theme/QSS, hover/keyboard filters), the
`TabPage` re-installs its own filters and `folderSettings_` follows. (A `Fm::FolderView*` overload was removed:
`FolderView::setViewMode` is not virtual and skipped all of that.) Guarded by `tests/content`:
`applyingAViewModeSetsTheLibfmModeAndIconSize`, `switchingToAnIconModeKeepsTheLocalStyleThemeAndPageState`,
`currentItemInIconModeHasNoHighlightWithoutSelection`, `iconModeWrapsLongNamesAndElidesTheLastLine`.

## NOT wired (deliberate): why and exact touch points
Wiring the 8 Windows modes (Ctrl+Shift+1..8) is not "minimal" in `explorerchrome.*`/`mainwindow.*`:
* the "Visualizar" menu (`ui.menu_View_2`, main-win.ui:129-138) only has the 4 upstream actions
  `actionIconView/ThumbnailView/CompactView/DetailedList` whose shortcuts are Ctrl+Shift+1/2/3/4 (main-win.ui:414-456);
  8 modes need 6 new checkable QActions in an exclusive group and the 4 old shortcuts cleared (otherwise ambiguous);
* the current mode cannot be recovered from `TabPage::viewMode()` (xl and l are both ThumbnailMode, s and list both
  CompactMode), so `MainWindow::updateUIForCurrentPage()` (mainwindow.cpp ~1574-1595, the `switch(tabPage->viewMode())`) needs
  a per-page "A09 id" (or a reverse lookup on mode + `iconSize`);
* the status-bar buttons are bound to `ui.actionDetailedList` / `ui.actionIconView` in `MainWindow` (mainwindow.cpp:220,
  `StatusBar::setModeActions`); they would move to the `details` and `l` actions;
* `explorerchrome.cpp:421-424` builds the "Visualizar" tool button from `ui.menu_View_2` (owned by the `top` front).
The integrator can wire it by calling `explorerApplyViewMode(currentPage(), id)` from each new action's `triggered`.
`explorerApplyViewMode` ends in `MainWindow::viewModeChanged(page)` (the same tail as `on_action*_triggered`: `setTabIcon` = tab icon +
zebra off + Data column second in a recreated tree, then `updateViewMenuForCurrentPage` = checked View action), so no extra step is needed;
note the checked-action update only knows the 4 existing actions until the 6 new ones exist.
Icon modes: libfm-qt asks the style for the selection/hover background of the LABEL rectangle only
(`PE_PanelItemViewItem`); the pill is therefore drawn behind the label, not around icon+label as in Windows (difference).
