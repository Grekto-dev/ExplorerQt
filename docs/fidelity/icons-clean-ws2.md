# Ícones Clean ligados à UI: barra de status, cabeçalho, árvore e menu Visualizar (WS2)

Complementa a seção "D5/D6: o que está ligado à UI e o que não está" de [icons-clean.md](icons-clean.md). Regra de todas as
superfícies abaixo: o SVG só é usado se `ExplorerIcons::cleanSetActive()` **e** `ExplorerIcons::resourcePath(nome, false)` contém
`win11-clean`; caso contrário o pintor/ícone anterior continua (o conjunto Fluent e os nomes sem arte não mudam). A troca
Clean↔Fluent ao vivo (`Application::setCleanIconSet`) repinta sem recriar widgets.

| Superfície | Nome(s) | Onde | Detalhe |
|---|---|---|---|
| Barra de status | `view-details`, `view-large-icons` | `ModeButton::paintEvent` (`statusbar.cpp`) | `icon.paint` numa caixa 16×16 dentro do botão 24×24; a placa ativa (borda `#0078d4` + fundo `#e5f3fb`) e o hover continuam do botão. Deslocamentos 5 (Detalhes) e 4 (Ícones grandes) põem a tinta onde o A14 mediu: linhas y 8/11/14/17, x 7..18; moldura x 6..17, y 6..15 e base y 17. |
| Cabeçalho | `header-sort-asc` (8×5 `^`), `header-sort-desc` (7×4 `v`) | `PE_IndicatorHeaderArrow` (`explorercontent.cpp`) | No Qt `SortDown` = crescente. Não são espelhos. Posição pela **caixa de tinta** (alfa ≥ 48 do raster, em pixels de dispositivo, em cache por conjunto e DPR) da arte crescente, com um único deslocamento para as duas (a posição relativa é a do desenhista): topo da tinta na primeira linha da seção, centro em `QRect(seção).center().x() - 0,5`. O deslocamento é um número inteiro de **pixels de dispositivo** (em 2× o deslocamento em pixels lógicos cortava a primeira linha da seta: tinta 16×8 em vez de 16×9). A cor é a tinta do próprio SVG (`#303030`/`#000000` claro, `#D0D0D0`/`#FFFFFF` escuro, já com o fix de contraste), não o token `headerArrow` (esse só vale para o pintor Fluent). |
| Árvore | `tree-expand`, `pin-nav` | `NavDelegate::paint` (`explorerstyle_nav.cpp`) | Recolhido: `tree-expand` como está (5×9). Expandido: a mesma arte girada 90° no centro da caixa de 16 px (10×6) em **tinta de texto** (`#1B1B1B` claro / `#f0f0f0` escuro; medido `#1B1B1B` / `#FFFFFF`). `pin-nav` no ponto `row.right()-10`, no lugar de `drawPin`. Não usa `collapse`, `expand` nem o `pin` da D4 (outro controle). |
| Menu Visualizar | `view-extra-large-icons`, `menu-view-large-icons`, `view-medium-icons`, `view-small-icons`, `view-list`, `menu-view-details`, `view-tiles`, `view-content`; `show-hidden-items` | `MainWindow::setupExplorerViewMenu` | Substitui `maximize` (moldura) e `view`. Blocos e Conteúdo ganham ícone e **continuam desabilitados**. `show-hidden-items` vai na ação real Ctrl+H de Mostrar; como a ação é *checkable* e o ícone substitui a marca de seleção sob QSS, o submenu Mostrar (`menuViewShow`) recebe o mesmo realce `::item:checked` das linhas de modo (antes o marcado e o desmarcado eram idênticos). Os ícones são reaplicados a cada abertura do menu (a troca ao vivo não recria `QAction`). `fillContextViewMenu` não mudou: o menu de contexto clássico não leva ícones (referência). Fora: `show-item-checkboxes`, `show-file-extensions`, `view-compact`, `panel-nav`, `panel-preview` (sem operação no app). |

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
- DPR ≠ 1: ver "Revisão independente" (matriz 1 / 1,5 / 2 para cabeçalho, status e árvore).
- `explorer-content` roda agora em Fluent (como `nav-ui`); o Clean tem `explorer-content-clean` e `nav-ui-clean`.

## Testes

`tst_nav`: `statusModeGlyphsKeepTheMeasuredInkInBothSchemes`, `statusAndTreeGlyphsRepaintWhenTheIconSetIsSwitchedLive`,
`treeChevronAndPinAreTheCleanArtAndLegibleOnEveryRowFill` (os dois primeiros também rodam em Fluent, comparando com o pintor).
`tst_content`: `sortArrowsPointTheRightWayAndStayLegibleInBothSchemes` (direção, tamanho 8×5/7×4 ±1, contraste, claro e escuro),
`sortArrowsAscendingAndDescendingAreNotMirrorsInTheCleanSet`, `sortArrowsRepaintWhenTheIconSetIsSwitchedLive`,
`viewMenuIconsFollowTheIconSetWithoutChangingWhatCanBeUsed` e os três testes do menu Visualizar/Mostrar com ícone igual ao do nome
esperado e `isEnabled` inalterado. CTests novos: `nav-ui-clean` e `explorer-content-clean` (`EXPLORER_ICON_SET=clean`, só no build duplo).
Em `measuredDarkWindowPixels` o tema escuro esperado passou a ser o do conjunto em vigor e a máscara do ícone `txt` do arquivo (que
é arte Fluent) só vale em Fluent; o legível do `text-document` Clean é do `clean-app`.

## Revisão independente (4b0a6c6): correções e achados

- **Bloqueio, Visualizar > Mostrar > Itens ocultos**: reproduzido (0 pixels diferentes entre marcado e desmarcado, claro e escuro, em Clean).
  Corrigido com o realce `:checked` no submenu (`QMenu#menuViewShow::item:checked:!selected`, mesma cor das linhas de modo). Teste
  `visualViewShowSubmenuShowsWhichRowsAreChecked` (por pixel, 2 esquemas × 2 linhas) e `visualViewModeRowsShowWhichOneIsChecked` (6 linhas
  de modo × 2 esquemas), no CTest Clean e no Fluent. Outras ações *checkable* de Visualizar/Mostrar: Miniaturas (sem ícone, marca nativa,
  coberta pelo mesmo teste) e as linhas de modo (cobertas); as entradas do menu de contexto clássico não têm ícone.
- **Oracle da seta de ordenação**: `sortArrowsMatchTheCleanArtPixelForPixelInBothSchemes` compara o grab ao SVG rasterizado pelo motor
  de ícones no DPR da janela, composto no fundo do cabeçalho, nos 4 casos (claro/escuro × cresc./decresc.) e em 1×, 1,5× e 2×
  (CTests `explorer-content-clean-dpr-1.5` e `-2`): **0 de diferença por canal**. RED demonstrado contra o pintor anterior (962d191: 18 a 19
  pixels diferentes por caso, delta até 135) e contra o código de 4b0a6c6 em 2× (45 a 53 pixels, delta até 255, primeira linha cortada).
  O teste de "não são espelhos" mede agora a distância de alfa entre a crescente e a decrescente espelhada na arte e no cabeçalho
  pintado (com o controle: a crescente contra ela mesma = 0); o teste anterior era trivialmente verdadeiro.
- **Tamanhos reais da arte** (raster 16 px, 1×; cobertura qualquer / visível ≥ 48/255): crescente 8×5 / 8×4, decrescente 8×4 / 8×3. Os
  tamanhos documentados da referência (d5) são 8×5 e 7×4: a crescente confere; **a decrescente fica 1 px mais larga** (dentro da tolerância
  de ±1 px de antialiasing do d5; SVG não editado aqui).
- **Contraste da decrescente (3,41 no claro)**: o critério agora conta pixels **conectados** a ≥ 3:1 (8-vizinhança). A crescente
  passa (6 e 8 pixels conectados cobrindo 6 e 8 de 8 px). A **decrescente em 1× tem só 2 (claro, pico 3,41) e 3 (escuro, pico 4,58)
  pixels conectados a ≥ 3:1**: o traço de 0,58 não sustenta o glifo. Registrado como `QEXPECT_FAIL` (só 1×; vira falha se a arte for
  corrigida) e **fica para o dono da arte**: não editei SVG, paleta nem o limiar. Em 1,5× e 2× a decrescente passa (pico 7,2 a 21:1).
- **Seta encostando na linha superior**: é o medido (A08: ápice em y=136, a primeira linha do cabeçalho; o pintor anterior fazia o mesmo e
  `sortArrowIsCenteredAtTop` exige tinta na linha 0 ou 1). Não corrigi. A posição horizontal (centro em `QRect(seção).center().x() - 0,5`) é a
  que o cabeçalho sempre teve, **não revalidada** contra a VM. Só o deslocamento de 2× foi erro, e foi corrigido.
- **Árvore**: o nó expandido é medido agora também em hover e seleção (foco e sem foco): tamanho 10×6, tinta de texto, 3:1 e posição
  vertical (centro da tinta a ±1 px do centro da linha), claro e escuro; o recolhido, a posição vertical e a coluna.
- **DPR ≠ 1**: `statusAndTreeGlyphsFollowTheDevicePixelRatio` (CTests `nav-ui-clean-dpr-1.5` e `-2`) confere a tinta de status
  (Detalhes e Ícones grandes), do chevron recolhido e expandido e do alfinete com a caixa de tinta do SVG rasterizado no mesmo DPR,
  tolerância de 1 px físico mais a borda de antialiasing. Sem divergência além da de 2× do cabeçalho acima (corrigida). Nenhuma alegação
  de pixels exatos para status/árvore em DPR ≠ 1.
- **Menu Classificar** (relato da captura integrada): "Crescente" e "Decrescente" com o mesmo desenho de linhas no Clean **não vêm de
  código desta branch**: não há ligação de `sort-asc`/`sort-desc`/`header-sort-*` a esse menu em `mainwindow.cpp`/`explorerchrome.cpp` (WS1
  ou o `sort` genérico da barra de comandos). Registrado para decisão do coordenador; não alterado.
- Outros: o CTest `explorer-content` passou a fixar `EXPLORER_ICON_SET=fluent` (como `nav-ui`); os testes de troca ao vivo restauram a
  preferência anterior (`settings().cleanIconSet()`), não um "clean" forçado; as asserções Fluent do menu Visualizar comparam pixels com
  o ícone legado (`maximize`, `view`, o de `actionIconView`) e exigem ícone nulo em Blocos/Conteúdo.
