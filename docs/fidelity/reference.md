# Reference evidence — real Explorer, phase 2

Run: `20261031T0003-0300` (2026-10-31, local time UTC−03). The captures are full 1440×900 PNGs taken via `virsh screenshot windows11`; the `fixture-root.png` capture contains the transient MCP banner and must be excluded from visual comparisons. `fixture-clean-check.png` and the interaction/transfer frames were inspected without that banner; some Explorer windows are overlaid on the background. The records use real UTC/monotonic timestamps.

## Reconfirmed environment

- Build reported by the guest: product `Windows 10 Pro`, `OsBuildNumber=26300`; earlier documentation attributes 26H2, but that edition was not reconfirmed in this round.
- Language/culture `pt-BR`; light theme (`AppsUseLightTheme=1`, `SystemUsesLightTheme=1`).
- Screen 1440×900. The API reported 1 Hz, a value incompatible with inferring the real refresh rate and treated as suspect. The DPI and the exact DWM client rectangle were not recovered; the fixture window appears at roughly x=194..1318, y=163..754.
- Dedicated fixture: `C:\Users\Public\ExplorerFidelityPhase2`.

## Measured

- Appearance: synthetic Destination/Grid/Source folders in Details view; folders and files in large icons; hover on Nested and selected state. The reverse marquee started in empty space and selected Nested, Notes.txt and Readme.txt in Details and in the grid. Held/released frames and input events have timestamps.
- Copy: a 2 GiB file (`2147483648` bytes) created with `fsutil file createnew`, fully allocated and confirmed as non-sparse. Ctrl+C/Ctrl+V was run through the Explorer interface (QEMU); Copy-Item was not used. The dialog was captured at ~2.984 s, showing “Copiando 1 item de Source para Destination” (Copying 1 item from Source to Destination), title “99% concluído” (99% complete) and body “100% concluído” (100% complete); it did not appear until 6.259 s. The file was present in Destination until the capture at 13,526 ms. The SHA-256 values computed in the guest matched: `A7C744C13CC101ED66C29F672F92455547889CC586CE6D44FE76AE824958EA51`.
- The “Mais detalhes” (More details) panel stayed collapsed; speed, bytes, ETA, pause, resume and cancel were not measured. The completion time interval is bounded by the sampling and is not an exact time.
- Discrete capture via `virsh`, not a 30 FPS guest recorder. The achieved FPS is in the manifests (do not claim 60 FPS); short animations were not timed.

## Not observed / blockers in this round

Ctrl/Shift-click, double click, cancelling with Escape, selection edges, the normal (opposite-direction) rectangle, real DND between folders/invalid target, menus with a timeline, disabled/pressed commands, animated open/close, pause/resume/cancel of the copy, and pixel-by-pixel color/opacity measurements. They were not inferred or filled in from memory.

## Artifacts

- `STATIC_READY.json`, `INTERACTIONS_READY.json`, `TRANSFER_READY.json`, `manifest.json` in the run directory.
- `interactions/input-log.json`, `gesture-log.json`, `gesture-grid-log.json`; `transfer-ui-timeline.json`.
- The source `scripts/fidelity/reference/capture.py` provides QEMU input and timestamped capture; `test_capture.py` covers coordinate scaling and event order.
- The exact files and paths are enumerated in `.state/fidelity/reference/phase2/20261031T0003-0300/manifest.json`.

The guest fixture was left intact to allow inspection/reproduction; no proprietary asset was extracted.
