# Windows 11 measurements (VM) - consolidation of the 5 `w11-ref` folders

Origin: the `w11v-measure` agent measured on the pt-BR Windows 11 VM (screen 1440x900, DPI 96 = 100 %) on 2026-11-26 20:38-20:54 and died from a request limit (429) before consolidating. This page summarizes what the captures support (pixels with PIL + visual reading of the images), without reconnecting the VM. Details, hashes and per-file actions: `.state/p8/w11-ref/<folder>/{MANIFEST,RESUMO}.md` and `.state/p8/w11-ref/vm/RESIDUO-NA-VM.md` (`.state` files stay out of git). Convention: **NOT MEASURED** = there is no capture; **INCONCLUSIVE** = there is a capture, but it does not decide.

Windows pt-BR strings are quoted as measured; where needed, the English meaning follows in parentheses.

## 1. Error opening a folder without access (EXACT text)

Scenario: administrator user, ACL with read DENY, dark Explorer; double click on the folder or path + Enter in the address bar (same dialog in both cases).

| Part | Measured |
|---|---|
| Window title | `semacesso` (only the folder name) |
| Main instruction (blue #003399, ~12 pt) | `No momento, você não tem permissão para acessar esta pasta.` (You currently don't have permission to access this folder.) |
| Text (black, ~9 pt) | `Clique em Continuar para obter acesso permanente a esta pasta.` (Click Continue to get permanent access to this folder.) |
| Buttons | `Continuar` (Continue; default, UAC shield icon, 1 px #0078D4 border) and `Cancelar` (Cancel) |
| Frame | 352x185 px at (536,299), 8 px radius; title bar 30 px; body #FFFFFF y 31..142; separator #DFDFDF; footer #F0F0F0 40 px; buttons 87x21 (Continuar x 158..244, Cancelar x 253..339, y 153..173, gap 8 px, background #FDFDFD, Cancelar border #D0D0D0); warning icon 28x28 at (13,43); text at x=60 |
| Esc | closes the dialog; the window stays on the source folder (breadcrumb `f1`), item stays selected, no edit mode |
| Address bar | typed path + Enter => same dialog; during opening: Refresh becomes “X” and the tab shows a spinner |

**The text inferred in the app does NOT match**: `tabpage.cpp` (case `G_IO_ERROR_PERMISSION_DENIED`) uses the title “Local não disponível” (Location not available) and the body “%1 não está acessível.\nAcesso negado.” (%1 is not accessible. Access denied.). The real text is the one in the table. Caveats: it is the **administrator** user variant (“Continuar” asks for elevation); other variants (standard user, network, nonexistent path) NOT MEASURED; the action of “Continuar” NOT MEASURED (no immediate Linux equivalent - product decision pending); Enter, X, dialog delay and light theme NOT MEASURED.

## 2. Item tooltips (Details)

| Item | Lines (order) |
|---|---|
| Folder with content | `Data da criação: 26/11/2026 20:42` (Date created) / `Tamanho: 18,4 KB` (Size) / `Pastas: alfa, beta, gama` (Folders) / `Arquivos: arquivo1.txt, arquivo2.txt, arquivo3.txt, ...` (Files) |
| Empty folder | `Data da criação: 26/11/2026 20:42` / `Pasta vazia` (Empty folder) |
| File (.bin) | `Tipo: Arquivo BIN` (Type: BIN File) / `Tamanho: 5,00 MB` / `Data de modificação: 26/11/2026 20:42` (Date modified) |
| Text (.txt) | `Tipo: Documento de Texto` (Type: Text Document) / `Tamanho: 11 bytes` / `Data de modificação: 26/11/2026 20:42` |
| Image (.png) | `Tipo de item: Arquivo PNG` (Item type: PNG File) / `Dimensões: 640 x 480` (Dimensions) / `Tamanho: 4,34 KB` (no date line) |

| Property | Light | Dark |
|---|---|---|
| Background / 1 px border / text | #F9F9F9 / #E5E5E5 / #575757 | #2B2B2B / #767676 / #FFFFFF |
| Corners | radius ≈ 3 px | square |
| Shadow (right and bottom only) | 5 px (#8E8E8E -> #FCFCFC) | 4 px (#0E0E0E -> #181818) |
| Position | (pointer x, pointer y + 18) | same |
| Size | height = 15·N + 5 (N lines); folder 279x65, empty 188x35, image 155x50, large/text 216x50 | same |
| Font | Segoe UI 9 pt (inferred; line step 15 px) | same |
| Delay | between 0.80 s and 1.05 s (±0.25 s, measured in dark); fade-in < 250 ms | light: NOT MEASURED |

Size with 3 significant digits (`18,4 KB`, `4,34 KB`, `5,00 MB`, `11 bytes`); date `dd/MM/yyyy HH:mm`. A series of 10 frames (2.34 s) did NOT show a tooltip: INCONCLUSIVE (“cold” hover).

## 3. Checkboxes (option on)

| | Details | Medium icons |
|---|---|---|
| Box | 13x13, 1 px #626262 border, radius ≈ 3 px; fill #F3F3F3 (hover), #EAEAEA (pointer over it), #005FB8 + white check (checked; #196EBF with pointer over) - same values in the 2 themes | same |
| Position | row: (+4,+6) of the 598x24 highlight; header: 13x13 at (192,142) ALWAYS visible | (+4,+2) of the plate corner |
| When it appears | row hover or checked | plate hover or checked |
| Highlight | hover #E5F3FF / #4D4D4D; selected #CCE8FF + 1 px #000000 outline / #505050 + #C3C3C3 outline; rows every 28 px (height 24), radius ≈ 3 px | plate 74x68 (1 line) / 74x83 (2 lines); grid 78x84 |

NOT MEASURED: pressed state, keyboard focus, indeterminate, checked header, DPI != 96.

## 4. Hover plate (Medium icons, light, no checkbox)

Plate #E5F3FF, **74x68 (1-line label) / 74x83 (2 lines; +15 px per line)**, radius ≈ 3 px, no outline/shadow. **No fade**: 149 frames (mean dt 27 ms) show a single color step on entering and leaving (< ~30 ms). Absolute delay after the pointer arrives: NOT MEASURED.

## 5. Deletion (“Excluir Pasta” (Delete Folder) and “Excluindo” (Deleting))

| Part | Measured |
|---|---|
| Confirmation | title `Excluir Pasta`; `Tem certeza de que deseja excluir a pasta permanentemente?` (Are you sure you want to permanently delete the folder?); name `bigdel` + `Data da criação: 26/11/2026 20:51`; buttons `Sim` (Yes; default, underlined S) and `Não` (No); 482x182 |
| Progress (collapsed) | title `N% concluído` (N% complete); line 1 `Excluindo 30.021 itens de ` (Deleting 30,021 items from) + link `f4`; status `N% concluído`; Pause (⏸), Cancel (✕), bar 395x15 (border #575757, track #383838, fill #60CDFF), `Mais detalhes` (More details); frame 449x165 at (496,152), body #2C2C2C, 8 px radius |
| Expanded | frame 449x287; graph 395x80 (grid #30383C, curve #60CDFF, traveled area #3C5C6B, white speed line, label `Velocidade: 1.047 itens/s` (Speed: 1,047 items/s)); lines `Nome:  f1127.dat` (Name) / `Tempo restante:  Calculando...` (Time remaining: Calculating...) (then `Cerca de 5 segundos` (About 5 seconds)) / `Itens restantes:  27.017 (26,3 KB)` (Items remaining); button `Menos detalhes` (Fewer details) |
| Paused | title and status `Pausado - 91% concluído` (Paused - 91% complete); button becomes ▶ (tooltip `Retomar a operação` (Resume the operation)); yellow graph (#FCE100, area #4B4725, grid #595322); no speed label. Resume: tooltip `Pausar a operação` (Pause the operation) |
| Dialog delay | between 1.11 s and 1.40 s after confirming (30,000 files) |

NOT MEASURED: Cancel/Esc/Enter on progress, light theme, singular/other time texts, collapsed paused state, Cancel tooltip.

## 6. General gaps
Items 6 (menus), 7 (file in use/duplicate) and 8 (DPI) of the original list were NOT measured by `w11v-measure`. Residue on the VM and check/cleanup commands: `.state/p8/w11-ref/vm/RESIDUO-NA-VM.md`. The 30,000 files had already been deleted by the agent itself; the fixtures folder and the scheduled task were removed by a later session (2026-11-27 10:11).
