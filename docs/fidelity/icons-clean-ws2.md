# Ícones Clean ligados à UI: barra de status, cabeçalho, árvore e menu Visualizar (WS2)

Complementa a tabela "D5/D6: recurso no tema não é ligação com a UI" de [icons-clean.md](icons-clean.md). Regra de todas as
superfícies abaixo: o SVG só é usado se `ExplorerIcons::cleanSetActive()` **e** `ExplorerIcons::resourcePath(nome, false)` contém
`win11-clean`; caso contrário o pintor/ícone anterior continua (o conjunto Fluent e os nomes sem arte não mudam). A troca
Clean↔Fluent ao vivo (`Application::setCleanIconSet`) repinta sem recriar widgets.

| Superfície | Nome(s) | Onde | Detalhe |
|---|---|---|---|
| Barra de status | `view-details`, `view-large-icons` | `ModeButton::paintEvent` (`statusbar.cpp`) | `icon.paint` numa caixa 16×16 dentro do botão 24×24; a placa ativa (borda `#0078d4` + fundo `#e5f3fb`) e o hover continuam do botão. Deslocamentos 5 (Detalhes) e 4 (Ícones grandes) põem a tinta onde o A14 mediu: linhas y 8/11/14/17, x 7..18; moldura x 6..17, y 6..15 e base y 17. |
| Cabeçalho | `header-sort-asc` (8×5 `^`), `header-sort-desc` (7×4 `v`) | `PE_IndicatorHeaderArrow` (`explorercontent.cpp`) | No Qt `SortDown` = crescente. Não são espelhos. Posição pela **caixa de tinta** (alfa ≥ 48 do raster, em cache por conjunto e DPR) da arte crescente, com um único deslocamento de tela para as duas (a posição relativa é a do desenhista): topo da tinta na primeira linha da seção, centrada. A cor é a tinta do próprio SVG (`#303030`/`#000000` claro, `#D0D0D0`/`#FFFFFF` escuro, já com o fix de contraste), não o token `headerArrow` (esse só vale para o pintor Fluent). |
| Árvore | `tree-expand`, `pin-nav` | `NavDelegate::paint` (`explorerstyle_nav.cpp`) | Recolhido: `tree-expand` como está (5×9). Expandido: a mesma arte girada 90° no centro da caixa de 16 px (10×6) em **tinta de texto** (`#1B1B1B` claro / `#f0f0f0` escuro; medido `#1B1B1B` / `#FFFFFF`). `pin-nav` no ponto `row.right()-10`, no lugar de `drawPin`. Não usa `collapse`, `expand` nem o `pin` da D4 (outro controle). |
| Menu Visualizar | `view-extra-large-icons`, `menu-view-large-icons`, `view-medium-icons`, `view-small-icons`, `view-list`, `menu-view-details`, `view-tiles`, `view-content`; `show-hidden-items` | `MainWindow::setupExplorerViewMenu` | Substitui `maximize` (moldura) e `view`. Blocos e Conteúdo ganham ícone e **continuam desabilitados**. `show-hidden-items` vai na ação real Ctrl+H de Mostrar. Os ícones são reaplicados a cada abertura do menu (a troca ao vivo não recria `QAction`). `fillContextViewMenu` não mudou: o menu de contexto clássico não leva ícones (referência). Fora: `show-item-checkboxes`, `show-file-extensions`, `view-compact`, `panel-nav`, `panel-preview` (sem operação no app). |

## Decisão: tinta do chevron da árvore

A cor medida do nó recolhido é `#8B8B8B`/`#D9D9D9` e a do expandido `#1B1B1B`/`#FFFFFF`. O SVG `tree-expand` gerado já usa `#555555`
(claro, subida pelo gate de contraste) e `#D9D9D9` (escuro). **Tinta por estado**: o recolhido usa a do SVG; o expandido recebe a
tinta do texto (a medida do expandido é a do rótulo, e é também o estado mais legível). O custo é um pixmap tingido (SourceIn) por
pintura de um nó expandido sob o ponteiro.

## Contraste medido (raster do widget real, `grab()`, mínimo de produto 3:1, limiar intocado)

Pico de contraste do glifo contra o preenchimento real da linha (`tst_nav`, `treeChevronAndPinAreTheCleanArtAndLegibleOnEveryRowFill`):

| Fundo (claro) | chevron | pin | Fundo (escuro) | chevron | pin |
|---|---:|---:|---|---:|---:|
| normal `#ffffff` / `#191919` | 7,46 | 7,57 | | 12,46 | 10,29 |
| hover `#e5f3ff` / `#333333` | 6,60 | 6,71 | | 8,95 | 7,40 |
| selecionado, foco `#cce8ff` / `#1d4e7a` | 5,88 | 5,97 | | 6,14 | 5,07 |
| selecionado, sem foco `#d9d9d9` / `#3a3a3a` | 5,28 | 5,37 | | 8,06 | 6,66 |

Os 2,36:1 (`pin-nav` em `#e5f3fb`) e 2,73:1 (`tree-expand` em `#e6e6e6`) do auditor são da tinta anterior ao fix de contraste; nenhum
fundo real da árvore fica abaixo de 5:1 agora. Seta de ordenação (`tst_content`, `sortArrowsPointTheRightWayAndStayLegibleInBothSchemes`):
pico 3,95 (cresc.) / 3,41 (decresc.) sobre `#ffffff` e 5,03 / 4,58 sobre `#191919`; pelo menos metade do maior eixo atinge 3:1. A
margem do decrescente claro é pequena (traço 0,58).

## UNMEASURED / limites

- `fill_dark` `#E0DFDF` de `view-details`/`view-large-icons` (e das demais `view-*`, `menu-view-*`, `show-hidden-items`) é adoção da
  D4, **não medida** (nos recortes escuros o glifo é preto sobre uma placa clara; causa não determinada). O teste do botão no escuro
  compara com a tinta do SVG, não com um valor da VM.
- O escuro do chevron expandido da árvore usa a tinta de texto do app (`#f0f0f0`), não o `#FFFFFF` medido.
- Não exercitado em DPR ≠ 1 nestas superfícies (os pintores usam `icon.paint`/`devicePixelRatioF`; a matriz de DPR dos ícones é do `clean-dpr`).
- `explorer-content` (CTest existente) não fixa `EXPLORER_ICON_SET`: roda no padrão do build (Clean). A execução Fluent de `tst_content`
  foi feita à mão (`EXPLORER_ICON_SET=fluent`), sem CTest próprio.

## Testes

`tst_nav`: `statusModeGlyphsKeepTheMeasuredInkInBothSchemes`, `statusAndTreeGlyphsRepaintWhenTheIconSetIsSwitchedLive`,
`treeChevronAndPinAreTheCleanArtAndLegibleOnEveryRowFill` (os dois primeiros também rodam em Fluent, comparando com o pintor).
`tst_content`: `sortArrowsPointTheRightWayAndStayLegibleInBothSchemes` (direção, tamanho 8×5/7×4 ±1, contraste, claro e escuro),
`sortArrowsAscendingAndDescendingAreNotMirrorsInTheCleanSet`, `sortArrowsRepaintWhenTheIconSetIsSwitchedLive`,
`viewMenuIconsFollowTheIconSetWithoutChangingWhatCanBeUsed` e os três testes do menu Visualizar/Mostrar com ícone igual ao do nome
esperado e `isEnabled` inalterado. CTests novos: `nav-ui-clean` e `explorer-content-clean` (`EXPLORER_ICON_SET=clean`, só no build duplo).
Em `measuredDarkWindowPixels` o tema escuro esperado passou a ser o do conjunto em vigor e a máscara do ícone `txt` do arquivo (que
é arte Fluent) só vale em Fluent; o legível do `text-document` Clean é do `clean-app`.
