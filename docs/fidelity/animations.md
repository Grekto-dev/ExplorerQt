# Menus and interaction states — Phase 2 evidence

Reference: `.state/fidelity/reference/phase2/20261031T0022-0300/`. All 152 frames and the three cycles were checked. The ROI is 640×400 at `(480,240)` on screen (client window 1123×592, origin `(194,162)`, DPI 96). Capture reached a median of 65.228 ms/frame (15.331 fps), with intervals of 43.082–187.571 ms.

## What the sequence shows

The informative events are the input targets, not the labels inferred by the operator: a click at `(650,274)` lands on the **Classificar** (Sort) button, and that action's popup includes Nome (Name), Data de modificação (Date modified), Tipo (Type), Tamanho (Size) and sort/group options. Movement/click at `(856,274)` lands on **Mais** (More); the observed popup includes Inverter seleção (Invert selection), Propriedades (Properties) and Opções (Options). Both are repeated over three cycles, with Escape closing the popup. The `menu-1` label in the analysis file does not by itself identify which menu opened.

In the reference image, the popups are nearly white light surfaces, with dark text, a thin gray outline, rounded corners, compact items and subtle separators. The item under hover is a very light gray. The CSS colors here are calibratable approximations of the visual observation; the data set does not allow claiming exact RGB values or an easing curve.

## Implementation

`pcmanfm/exploreranimation.{h,cpp}` holds the reusable helper for QMenu and QToolButton. The menu uses background `#f9f9f9`, text `#202020`, border `#d7d7d7`, radius 8 px, padding 4 px; items with compact padding, hover `#f0f0f0`, disabled `#a0a0a0` and separator `#e2e2e2`. Controls have hover `#f3f3f3`, pressed `#e5e5e5`, checked and a visible blue focus. These are native Qt state selectors; QAction, QMenu, focus, keyboard navigation and Escape remain responsible for the interaction.

No timed animation was introduced: the frames do not support a duration/curve for hover, press, open or close below the capture resolution, and part of the deltas happen in a single frame. The states change immediately and cancel hover/pressed through the normal Qt event mechanism on leave/release.

## Integration and verification

`pcmanfm/exploreranimation.cpp` is already integrated into `pcmanfm-core`; the application was rebuilt and run on an isolated XCB. The standalone suite below was repeated on 2026-10-31: four QtTest cases passed, counting init/cleanup. It does not prove timing parity. Standalone test:

```sh
source /home/pedro/win11-explorer-qt/.deps/env.sh
cmake -S tests/animation -B .state/animation-test -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA_BIN"
cmake --build .state/animation-test --parallel 1
QT_QPA_PLATFORM=offscreen .state/animation-test/tst_exploreranimation
```

This suite validates the style and the preservation of QToolButton actions/toggle, but it does not replace a visual timeline of the full app. A Linux xcb capture of the popup in the same ROI/state/size is needed after the integrator's wiring so that per-frame deltas can be compared; do not claim timing parity from global averages.
