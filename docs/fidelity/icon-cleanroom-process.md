# Clean-room SVG icons inspired by the Windows 11 Explorer (phase 7)

Goal: our own set of hand-drawn SVG icons, visually very close to those the Windows 11
Explorer shows, to replace the app's icons (with Fluent MIT as a fallback).

## Process rules (mandatory)

1. **Reference source = only what appears on the VM screen.** Screenshots (`virsh screenshot`), at 100% scale and
   at enlarged scale (high DPI). No Windows file is read, copied, or converted: not `imageres.dll`,
   `shell32.dll`, `SegoeIcons`/Segoe Fluent Icons, icon packs, system `.ico`/`.png` files, nor icon
   extraction tools.
2. **Automatic tracing of the reference bitmap is forbidden** (potrace, autotrace, vtracer, Inkscape "Trace Bitmap",
   img2svg, vectorization networks). Each SVG is drawn manually with primitives and paths written by us.
3. **The screenshots do not go into the repository.** They stay in `.state/p7/ref/` (ignored by Git). Only the SVGs,
   the provenance manifest (`icons/clean/provenance.json`: id, family, sha256 of the capture used, method,
   author/agent, date), and the numeric measurements go into the repository.
4. **Comparison** by rendering the SVG at several sizes against the reference crop (metrics and side-by-side sheets);
   similarity is measured, not declared.
5. **No copying from other sets**: Fluent UI System Icons (MIT) remains only a fallback for names that have not yet
   been redrawn and is not a source of paths for the new icons.
6. **Colors** measured by sampling pixels from the capture (numeric values), in the light and dark themes when
   Windows changes the color.
7. Clean SVG: no `<image>`, no text/fonts, no external `href`, no external scripts/styles, no editor
   metadata; only shapes, `path`, linear/radial gradients, and internal `clipPath`.

## Recorded legal risk

An independent drawing protects against file copying, but does **not** prevent an icon very similar to Microsoft's artwork
from being considered derivative or confusable. This set is a visual-fidelity experiment. Do not publish
a release/.deb containing these icons without an explicit decision from the project owner, and keep Fluent (MIT) as the
default alternative theme.

## Drawings made without any reference

Where a drawing made from a reference came too close to a vendor mark, it is replaced by one of our own made from a written description only:
no capture, no vendor file and not the previous drawing. The provenance entry keeps `method: "hand-drawn"`, has empty `refs`/`references`,
records the SHA-256 of the drawing itself as `ref_sha256` (there is no capture to point at; `--ref-dir` does not apply to these entries) and says
in `notes` what was drawn and what was left out.

| Name (with its `@16` and `@32`) | Drawing | Left out |
|---|---|---|
| `audio` | sheet with two beamed notes | ring, disc, play badge, product gradient |
| `video` | sheet with a frame of film and a play triangle | ring, disc, product gradient |
| `image` | sheet with a framed picture, one sun and one hill of a single colour | coloured tile, banded or graded hill |
| `file-ps1` | sheet with a neutral dark terminal window and `>_` | slanted blue parallelogram, product colours and logo |

These four no longer follow the similarity comparison of rule 4. In the Windows theme a downloaded icon wins over `audio`, `video` and
`image` only with "Prefer the downloaded icons" (see `icon-themes.md`).

### Six roles redrawn from written descriptions (2026-12-26)

| Name (with its pixel variants) | Drawing | Left out |
|---|---|---|
| `recycle-bin-empty`, `trash` | translucent bin with straight sides and three separate folded arrows of our own construction | the fold of the arrows seen on screen |
| `recycle-bin-full` | the same bin filled with crumpled paper | nothing |
| `user-home` | our folder with a head-and-bust figure; the sizes without the figure are the plain folder of this set | nothing |
| `drive-network` | our disk on a horizontal pipe with a green sleeve | nothing |
| `network` | the monitor of our own `computer` drawing with a globe of our own simplified continents on its top left corner; the globe stays inside the width of the monitor (the description has it 10 px past the left edge of 256, which the frame of the app would pay for with a narrower monitor) | nothing |
| `file-lnk-overlay` | white rounded square with a straight blue arrow in the lower left corner of the badge box | nothing |

Whoever drew them had only the written descriptions: no capture, no vendor file and not the previous drawings of these roles. To be exact about what
that covers: the descriptions were written by looking at screen captures and carried **sizes, layout and colour values measured on them**, so the
drawings are independent of the captured pixels but not of those measurements. They were not scored against a capture. The provenance entries have
empty `refs`/`references`, the SHA-256 of the drawing itself as `ref_sha256` and say the same in `notes`.
