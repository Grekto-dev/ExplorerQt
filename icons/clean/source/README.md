<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# icons/clean/source: art supplied by the project owner, byte for byte

Every file in this folder is **exactly** what the project owner supplied (it is not edited and does not go through the clean-room check of `svg/`).
The version the application uses lives in `../svg/` and is derived from here; the provenance of each one is in `../provenance.json` (`method: "user-supplied"`).

| File | sha256 | Supplied in | Becomes | What was changed in the `svg/` copy |
|---|---|---|---|---|
| `icone-engrenagem.svg` | `734fe1d382604415bc7f1ba93b6a47682d81735b38af1292b4849bf6127da70b` | wave 22b | `svg/settings.svg`, `svg/settings.dark.svg` | only the `viewBox` (cropped to the ink box); `docs/fidelity/icon-themes.md` |
| `tux-drive-owner.svg` | `ead53fb5d9cb622989470cb7c9fb4c10c07805b8d2d7bef2aaf367efe3994711` | wave 41 | `svg/drive-system.svg` (the system drive of the Windows theme, in place of the icon that carried the Windows logo) | the two `feGaussianBlur` filters became shapes (see below); `white` became `#ffffff` |

## `tux-drive-owner.svg` (wave 41)

* **Authorship and licence (a fact declared by the owner; the project asserts nothing legal):** the project owner declares that they generated this drawing (a Tux sitting on a
  grey hard disk with a green LED, `viewBox 0 0 1254 1254`). It enters the repository under the project's licence, **GPL-2.0-or-later**.
* **Courtesy credit:** The Tux mascot was created by Larry Ewing (courtesy credit). This SVG is a drawing by the owner, not the original Tux image.
  Whether the licence of the original image imposes anything on a redrawing is an open question for the owner (see the wave 41 report).
* **Reproducible derivation:** `python3 tools/icons/derive_tux_drive.py --write` generates `svg/drive-system.svg` from this file; `--check` (used by the test
  `windows-icons-contract`) fails if the two diverge or if this file's hash changes. There are only four changes:
  1. the two `<filter>`s (`shadow`, `glow`: `feGaussianBlur` 15 and 13) leave `<defs>`: the checker `tools/icons/cleanroom_check.py` does not accept filters and the
     project requires Qt >= 6.6 (QtSvg before 6.7 ignores the filter and would draw a black block and a flat green disc);
  2. the LED halo becomes the same circle (centre and opacity .5) with a radial gradient that is the profile of the r = 48 disc blurred at sigma 13 (21 stops, radius 87);
  3. the Tux's shadow becomes 14 concentric ellipses of the same colour (`#151515`), radii rx+d and ry+d (d = 36 ... -42) and a `fill-opacity` that reproduces the profile of the blurred
     edge (sigma 15, opacity .38);
  4. `stop-color="white"` becomes `#ffffff` (the checker only accepts hexadecimal colours).
  Nothing else changes: same paths, gradients, colours and order. Measured against the original's rsvg (mean difference per channel): 0.06 to 0.17 (derived file's rsvg) and 0.3 to 2.2
  (derived file's QtSvg; the original's QtSvg 6.8.3 is also at 0.3 to 2.2: the difference is the renderer's smoothing and gradient interpolation, not the drawing).
* **No @16 variant:** the same drawing stays legible at 16 px (the Tux with yellow beak and feet and the green LED are visible); captures in `docs/fidelity/icon-themes.md`.
