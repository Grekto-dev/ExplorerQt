# Set as background and Rotate left / right (wave 37)

The buttons “Definir como fundo de tela” (Set as background), “Girar para a esquerda” (Rotate left) and “Girar para a direita” (Rotate right) of the contextual bar (image selected)
were dimmed (“not available in this version”). They are now real actions. The bar's position, order and matrix **did not change**
(`tests/commandbar/commandbar-by-folder.json`): the model still decides what appears; the app only decides **whether it is enabled**
(`MainWindow::syncExplorerImageActions`, `pcmanfm/explorerimageactions.cpp`) and wires the actions to the same implementation point.
The same commands are in the context menu of an image.

Since p21 “Rotate right” is a button of the bar, after “Rotate left”, as measured in a wide window (`commandbar-by-folder.md`); it goes to the “···” only when it does not fit.
A GIF or a WebP shows only “Set as background”; an SVG or an ICO shows neither (their Set as background, where supported, stays in the context menu).

## Icons (p21)

One drawing of our own per command, the same on the bar, in “···” and in the context menus, in both icon themes: `icons/clean/svg/` `set-as-wallpaper`, `rotate-left`, `rotate-right`, `extract-all`,
`mount-image`, `recycle-empty`, `recycle-restore-all`, `recycle-restore-selected`, `eject`. The bar used to show an image file, a refresh arrow, an archive and a delete glyph instead.

* Drawn by hand from captures at 100, 200 and 300 % in both schemes (files and hashes in `icons/clean/provenance.json`; no capture is in the repository). Rotate right is the typed mirror of Rotate left.
* On the bar the drawing is 16 px in the 20 px box (`kCommandContextGlyphScale` 0.8): one unit of the drawing is one logical pixel, so 1 px lines stay sharp at 100 %.
* The stroke is 1.01, not 1: at exactly 1 px QtSvg takes its thin-line painter, which bends diagonals and curves at 16 px (mean difference of Rotate right against the capture, dark, 100 %: 7.2 with 1, 1.9 with 1.01, on a scale of 255).

## Rotate (`pcmanfm/explorerimagerotate.*`)

| Type | How it rotates | Notes |
|---|---|---|
| **JPEG** | **no recompression**: the pixels (scan data) stay byte for byte; only the EXIF *Orientation* tag changes | see the decision below |
| PNG, BMP | pixels rotated by Qt (exact quarter-turn rotation, no resampling) and rewritten | format, depth (8/16 bits, gray, indexed), alpha channel, texts (tEXt/zTXt/iTXt), color profile and resolution (x<->y swapped) kept; left + right returns the **same file, byte for byte** |
| WebP, TIFF | pixels rotated (lossless WebP, quality 100) | **only when the Qt in use has the write plugin**; this build's Qt (6.8.3 from the SDK) has neither WebP nor TIFF: the button dims for them |
| GIF, SVG, ICO, HEIC/AVIF, RAW, PDF…, animated PNG, animated WebP, multi-page TIFF | **does not rotate** | tooltip “… (não suportado para este tipo de arquivo)” (not supported for this type of file); in a mixed selection the button stays enabled if at least one image rotates and the others are listed in the warning box, by name |

### JPEG/EXIF decision, with evidence

* The system **has no** `jpegtran`, `exiftran` or libjpeg with `transupp` (`which jpegtran exiftran` empty) and nothing can be installed.
* Rewriting the JPEG through Qt would recompress (quality loss on every turn). Windows changes the orientation tag in photos with EXIF and reads it back when displaying.
  Chosen: **edit the tag in the APP1 segment** (Qt's read with `autoTransform`, the libfm thumbnail and the details pane obey it).
* Three cases (`jpegRotateOrientation`):
  1. EXIF with *Orientation*: 2 bytes are swapped (new value = table of the 8 orientations, in both byte orders `II`/`MM`);
  2. EXIF **without** the tag (cameras that omit it): IFD0 is copied to the end of the TIFF block with the new entry in the sorted place; the offsets of all the
     other values (strings, sub-IFD, IFD1/thumbnail) remain valid; only the header pointer changes and the segment grows;
  3. **no EXIF**: a minimal 36-byte APP1 segment (orientation only) after the APP0/JFIF. The total cost of the rotation is that segment.
* Refused (without touching the file): malformed EXIF, orientation outside 1..8, block without room (segment > 64 KiB), JPEG that Qt does not decode.
* The orientation table is **computed** (2x2 matrices) and tested against Qt's decoder (`tst_imagerotate`: 8 orientations x 2 byte orders x 2 directions:
  the image read with `autoTransform` is, pixel by pixel, the previous one rotated; the rest of the file (from the scan onward) is identical; rotating back returns the same bytes).
* Not handled (documented): the embedded EXIF thumbnail (IFD1) and an XMP `tiff:Orientation` are not rewritten (libfm uses the thumbnail with the new tag; readers that
  only look at the XMP may diverge; Windows has the same limitation).

### Data safety

* **Atomic write**: hidden temporary `.rotate-XXXXXX` in the SAME folder (same filesystem, exclusive `mkstemp`), same permissions (`fchmod`), owner (`fchown`, best effort)
  and `user.*` extended attributes; `fsync`; read back from disk and compared; **the original file is checked again (dev, inode, size, mtime ns) immediately before
  `rename(2)`**: if another program changed/swapped it, nothing is replaced. Any failure removes the temporary and leaves the original intact + a warning.
* **Refused**: symbolic link (not followed; the target is not rotated), non-regular file, file or folder without write permission (read-only), > 512 MiB.
  Hard link: rotates only this name (the other names keep the old version: nothing is lost).
* **Date**: the mtime becomes “now” (Windows updates it) and never equal to the old second (libfm's thumbnail cache is keyed by that second).
* **Thread**: one file at a time in a worker thread (the UI does not wait); with several images and > 0.7 s, “Girando imagens… n de N” (Rotating pictures… n of N) appears in the status bar.
  While it runs the buttons are dimmed (“… (em andamento)” (in progress)); the selection is deduplicated (`uniqueSelection`: libfm's view may deliver one entry per
  selected column and a file counted 8x would be rotated 8x = nothing).
* **Thumbnails / list**: libfm already reacts to the file being swapped (`onFilesChanged` clears the thumbnails); `tst_imageactions` checks that the thumbnail (PNG and JPEG, left and right) becomes
  portrait **and on the right side** (red gradient).
* **Undo**: the app has no undo stack (not even for rename/move; Windows' “Desfazer” (Undo) in “···” was not implemented, see `commandbar-by-folder.md`): none was created.
  The inverse is “Rotate to the other side” (bit by bit for PNG/BMP, and for JPEG with a tag).
* **Shortcuts**: none (Windows only shows “Ctrl+,”/“Ctrl+.” in the Photo Viewer; not measured in Explorer; `.state/p8/w32-ref` carries no shortcut on these buttons).

## Set as background (`pcmanfm/explorerwallpaper.*`)

Only with **exactly one** local still image (JPEG, PNG, BMP, WebP, TIFF, GIF, SVG, AVIF). The Windows matrix also enables the button for several images (slide
show); the app sets ONE image and leaves the button dimmed with “(selecione uma só imagem)” (select a single picture).

| Environment (`XDG_CURRENT_DESKTOP`, else `DESKTOP_SESSION`) | Program and arguments (one argument per item, **no shell**) |
|---|---|
| Cinnamon (`X-Cinnamon`) | `gsettings get org.cinnamon.desktop.background picture-options`; if `'none'` → `set … picture-options 'zoom'` (Windows' “Fill”; any other user choice stays); `set … picture-uri 'file:///…'` |
| GNOME, Budgie, Unity (`GNOME`…) | the same with `org.gnome.desktop.background`; if the schema has `picture-uri-dark` and `org.gnome.desktop.interface color-scheme` is `prefer-dark`: also `set … picture-uri-dark` |
| MATE | `org.mate.background`: `picture-options` as above and `set … picture-filename '<path>'` |
| KDE Plasma | `plasma-apply-wallpaperimage <path>` |
| Xfce | `xfconf-query -c xfce4-desktop -l`; for each `/backdrop/screenN/monitor…/workspaceN/last-image` (validated by regex, at most 64): `-p <prop> -s <path>` |
| LXQt | `pcmanfm-qt --set-wallpaper <path>` |
| other / tool or schema missing | button dimmed: “Definir como fundo de tela não é possível neste ambiente de área de trabalho.” (Setting the desktop background is not possible in this desktop environment.) |

* The schema's existence is read through GIO (`g_settings_schema_source_lookup`, no process); the tools, on `PATH`. This computer's Cinnamon **has no** `picture-uri-dark`.
* URI = `QUrl::fromLocalFile(<canonical path>)` fully encoded (space, `#`, `%`, `?`, quotes, `\`, line break, accents) and the single quote replaced by `%27`; it goes inside
  a GVariant string literal (`'…'`). The MATE path goes as a GVariant literal with `\\`, `\'` and `\uXXXX` for control characters. KDE/Xfce/LXQt receive the absolute path as a single argument.
* Nothing is copied, moved or deleted; only an ordinary local file (`trash:///`, remote and folder refused); a link becomes the canonical target.
* Asynchronous `QProcess`, each step with an 8 s limit (killed at the limit), error → the app's error box with the first line of stderr (without control characters).
* The button stays dimmed while the job runs.

## Tests (`tests/imageactions`)

* `imageactions-rotate`: real files in a private directory — 8 orientations x `II`/`MM` x left/right, EXIF without the tag, no EXIF, PNG (alpha, text, dpi, 8/16 bits, gray, indexed), BMP,
  refusals (GIF, APNG, SVG, text, truncated/garbage JPEG, damaged EXIF, link, read-only, folder without write), simulated full disk (`setWriteLimitForTesting`: original and mtime intact, no temporary),
  file swapped during the operation, mode/owner/xattr/mtime.
* `imageactions-wallpaper`: **fake** programs (a script that records the argv) per environment, hostile names (quotes, space, `#`, `%`, line break, `--`, `-`, unicode, `;`, `$()`, backtick),
  refusals, failure, time limit, UI alive during the slow step, and the **real** `gsettings` with `GSETTINGS_BACKEND=keyfile` in a private HOME (never the user's dconf).
* `imageactions-window`: the real window — buttons enabled/dimmed and hints, the click, the error box, thumbnail, single execution, live UI; a real click on Rotate left, Rotate right and Set as background at 1440, 1100 and 760 px, on the bar or in the opened “···”.
* `command-icons`, `-dpr-1.5`, `-dpr-2`: the pixels on the bar, in “···” and in the context menu against the SVG file, both icon themes, light and dark.
* `commandbar-*`: still read the measured matrix; the image row now expects the buttons enabled.
