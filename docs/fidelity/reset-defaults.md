# Reset everything

**Preferences > Reset everything…** (at the left end of the footer, on every page) puts every option back to what a new profile has, after a question. The partial buttons stay as they were: Restore default of Folders and of User Interface, Restore defaults of Libraries, Restore Defaults of each Folder Options tab, and the one of the context menu editor.

## Rules

1. The question opens with the focus on **Cancel**. Enter, Esc and the X cancel, and a canceled question writes nothing.
2. Two boxes, both unticked: **Also forget the view of each folder**, and **Also delete the customizations of the context menu**, which is there only when the menu was customized.
3. Before anything changes, the files it is about to change are copied to `backup-YYYYMMDD-HHMMSS` in the folder of the profile (folder 0700, files 0600). The last three copies are kept. The notice at the end says where the copy is. When the copy or `settings.conf` cannot be written, nothing is reset and the notice says so.
4. Everything takes effect at once in every open window and in the Preferences window itself; changes that were waiting there for OK or Apply are dropped. Three things of an open window change fully only when the program starts again, and the notice says so when one of them changed: the rounded corners, the full file names and the dimming of hidden items.
5. The values come from a `Settings` object that was just built and loaded like the one of a new profile (`Settings::resetToDefaults`), so an option added later goes back without being listed. Only what does *not* go back is named (`Settings::staysOnReset`).
6. Other processes of the same profile take the reset over when `settings.conf` is replaced: it carries a mark, `[Reset] Last`. A process that has not noticed yet cannot undo it either, because a save writes only the keys that process changed (`Settings::saveFile`).

## Every place where the application keeps something

| Where | What | Reset | Why |
| --- | --- | --- | --- |
| `settings.conf` | every option, by group (list below) | back to default | they are the options |
| `settings.conf` `[UI] Language` | interface language | stays | a language the user cannot read would be a trap |
| `settings.conf` `[Window]` last size, tabs | where the user was | stays | state, not an option |
| `settings.conf` `[Search]` patterns | recent searches | stays | history |
| `settings.conf` `[Places] HiddenPlaces` | what was unpinned from the navigation pane | stays, except the six libraries | unpinning is a choice about places, like pinning |
| `libraries.json`, `library-icons/` | name, location, visibility, order and icons of the libraries | back to default | options of a Preferences page. No file is moved and `user-dirs.dirs` is never written |
| `home.conf` `[Privacy]` | show recent files, show frequent folders | back to default | options of Folder Options |
| `home.conf`, the rest | favorites, unpinned Quick access tiles, frequent folders, opened files | stays | favorites and history |
| `recent-files.conf` | files opened with the program | stays | history. (The option that says how many to list goes back) |
| `transfer-dialog.conf` | "More details" of the copy window | back to default | remembered choice of how it looks |
| `folder-views.json` `folders`, `file-dialog-views.json` `folders` | view, sort and columns of each folder, in the main window and in the Open / Save dialog | optional (first box) | adjusted folder by folder |
| the same files, `defaults` | columns of the folders without a choice of their own | back to default | default of the folders |
| `dir-settings.conf` | Preserve Settings for This Folder | optional (first box) | adjusted folder by folder |
| `context-menu.json`, `.bak`, `.corrupt` | the user's own context menu | optional (second box) | can hold commands that took work to write |
| `context-menu-editor.conf`, `file-dialog-windows.json` | size, position and column widths of those windows | stays | state |
| GTK bookmarks | folders pinned in the navigation pane | stays | the user's list, shared with other programs |
| `~/.local/share/libfm-qt/terminals.list` | terminals added by hand | stays | shared with other programs |
| downloaded Windows icons | the files of that icon theme | stays | the theme goes back to Fluent; choosing Windows again downloads nothing |
| caches (thumbnails, text of the search, glyphs) | copies of what can be made again | stays | not a choice; the thumbnails are shared with other programs |
| `mimeapps.list`, `default-fm-backup.json` | default file manager | stays | a setting of the system |
| `portals.conf` and its copy | Open / Save dialog of other programs | stays | a setting of the system |
| `.directory` files inside folders | folder settings written by other file managers | stays | they are the user's files |

## Keys of `settings.conf`

`tests/resetdefaults` fails when a key that the program writes is in neither list: whoever adds one decides here what a reset does to it. (A key that stays also goes into `Settings::staysOnReset`.)

Back to default:

```reset-back
[System] FallbackIconThemeName SuCommand Terminal Archiver SIUnit OnlyUserTemplates TemplateTypeOnce TemplateRunApp
[Appearance] IconTheme PreferDownloadedIcons Theme
[Behavior] ClassicContextMenu CenteredStatusInfo NewTabOpensHome SingleWindowMode BookmarkOpenMethod UseTrash OpenActivatedFoldersInNewWindow SingleClick AutoSelectionDelay CtrlRightClick ConfirmDelete NoUsbTrash ConfirmTrash ConfirmDeleteYesDefault QuickExec SelectNewFiles RecentFilesNumber
[Desktop] ScreenNames WallpaperMode Wallpaper WallpaperDialogSize WallpaperDialogSplitterPos LastSlide WallpaperDirectory SlideShowInterval WallpaperRandomize TransformWallpaper PerScreenWallpaper BgColor FgColor ShadowColor Font DesktopIconSize DesktopShortcuts ShowHidden HideItems HideItems-%1 SortOrder SortColumn SortFolderFirst SortHiddenLast NoItemTooltip DesktopCellMargins WorkAreaMargins OpenWithDefaultFileManager AllSticky
[Volume] MountOnStartup MountRemovable AutoRun CloseOnUnmount
[Thumbnail] ShowThumbnails MaxThumbnailFileSize MaxExternalThumbnailFileSize ThumbnailLocalFilesOnly CacheEnabled
[FolderView] DefaultView DefaultIconSize DefaultSortColumn DefaultSortOrder RememberViews ShowHidden SortFolderFirst SortHiddenLast SortCaseSensitive ShowFilter BackupAsHidden ShowFullNames ShadowHidden NoItemTooltip ScrollPerPixel WheelScroll WheelLines WheelPage WheelSmooth WheelSpeed SmoothScrolling DarkFilterMark BigIconSize SmallIconSize SidePaneIconSize ThumbnailIconSize FolderViewCellMargins CustomColumnWidths ExplorerDefaultsVersion HiddenColumns
[Window] FixedWidth FixedHeight RememberWindowSize AlwaysShowTabs ShowTabClose SwitchToNewTab ReopenLastTabs SplitterPos NavPaneWidth DetailsPaneVisible DetailsPaneWidth RoundedWindowCorners SidePaneVisible SidePaneMode ShowMenuBar SplitView PathBarButtons
[Search] searchNameCaseInsensitive searchContentCaseInsensitive searchNameRegexp searchContentRegexp searchRecursive TextCache TextCacheMaxMB IdleRefresh searchhHidden MaxSearchHistory
```

Stays:

```reset-stays
[UI] Language
[Window] LastWindowWidth LastWindowHeight LastWindowMaximized TabPaths SplitViewTabsNum
[Search] NamePatterns ContentPatterns
[Places] HiddenPlaces
[Reset] Last
```

## Going back to a copy

Close the program, copy the files of the `backup-…` folder over those of the profile (`~/.config/explorerqt/default`), and start it again. `transfer-dialog.conf` goes one folder up, to `~/.config/explorerqt`. The folder has only the files that existed.

The mouse wheel (`WheelScroll`, `WheelLines`, `WheelPage`, `WheelSmooth`, `WheelSpeed`, `SmoothScrolling`, in the file only while they are not the factory values, and the older `ScrollPerPixel`) goes back to the Windows rule, in every open window (the *Smooth scrolling* box is unticked).

Tests: `tests/resetdefaults`.
