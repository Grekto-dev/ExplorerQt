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
