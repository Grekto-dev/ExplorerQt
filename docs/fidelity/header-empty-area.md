<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Barra de colunas: o espaço vazio à direita da última coluna (onda 46)

Pedido do usuário: «em anexo, estão como está a barra superior de colunas e como eu quero que fique». Duas capturas 1716x36 px, tema escuro, modo Detalhes
(`header-empty-area/header-hoje.png` = como estava, `header-empty-area/header-quero.png` = como quer; originais em `.state/p8/w46/`).

## 1. A diferença (medida por PIL, não olhada)

As duas imagens são idênticas EXCETO no retângulo x=651..1700, y=0..29: o espaço do cabeçalho à direita do divisor da última coluna («Tamanho», divisor em x=650)
até a barra de rolagem. Hoje `#272727` (39,39,39); o usuário quer `#191919` (25,25,25) = a cor das seções do cabeçalho e do fundo da lista (abaixo de y=30 já é
`#191919` nas duas). Texto, divisores (`#636363`), ordenação, largura e a barra de rolagem não mudam.

## 2. A causa (provada)

O `QHeaderView` pinta o espaço depois da última seção com `CE_HeaderEmptyArea` (no RTL, o espaço à ESQUERDA). Quem pinta é o QSS da janela, não o estilo:

* a folha da janela (`explorerStyleSheet`, `explorerchrome.cpp`) tem `QAbstractItemView { background:white; ... }`, e o cabeçalho **é** um `QAbstractItemView`;
  no escuro o `ExplorerAnimation::themed()` troca `white` por `#272727` — a faixa clara da captura;
* com uma regra de fundo na folha, `QStyleSheetStyle::drawControl(CE_HeaderEmptyArea)` volta SEM desenhar (`rule.hasDrawable()`, qstylesheetstyle.cpp do Qt 6.8) e deixa o fundo
  da regra aparecer: o estilo local `ExplorerContentStyle` nunca recebe o `CE_HeaderEmptyArea` (provado com um `qInfo` no tratamento: zero chamadas; uma chamada direta
  de `style()->drawControl(CE_HeaderEmptyArea, ...)` no cabeçalho real não pintava nada). Por isso um `case CE_HeaderEmptyArea` em `ExplorerContentStyle::drawControl`
  (a cópia de `FdStyle`, do diálogo, que roda sem essa folha) NÃO resolve a janela principal: o conserto é na folha da lista.

Claro: o mesmo caminho dá `white` = `#ffffff`, igual às seções (`explorerContentTokens(false).background`) e à lista, então o claro nunca mostrou a faixa (medido antes e depois: 0 px de diferença).

## 3. O conserto

`explorerContentStyleSheet()` (`pcmanfm/explorerstyle_content.cpp`) ganhou uma regra mais específica, só para o cabeçalho de uma lista de conteúdo:

```
QAbstractItemView[explorerContent="true"] QHeaderView { background:<tokens.background>; border:0; }
```

`<tokens.background>` = `explorerContentTokens(dark).background` (`#ffffff` / `#191919`), a mesma cor que `CE_HeaderSection` usa para as seções e que a lista usa: a barra fica
contínua em qualquer tema, LTR e RTL, com e sem barra de rolagem vertical, em qualquer DPR. Seções, divisores, indicador de ordenação, hover e larguras não mudam.

Mesma folha em todo lugar onde o cabeçalho aparece com esse estilo (todos passam por `View::applyRubberBandStyle` → `explorerApplyContentTheme`): janela principal em Detalhes,
Lixeira (6 colunas), pesquisa, abas e janelas novas. Este Computador, o painel de detalhes e as Preferências não têm esse cabeçalho. O diálogo de arquivos também chama `explorerApplyContentTheme` para a sua lista, então recebe a mesma
regra; o `CE_HeaderEmptyArea` do seu `FdStyle` (`explorerfdparts.cpp`) fica como está (segunda guarda; `tst_fdparts` mede o resultado) e as duas pintam `tokens.background`.

## 4. Antes → depois (app real, `tst_content headerEmptyAreaIsTheSectionColour`)

Grab de `QHeaderView::viewport()`, janela 1104 px, colunas Nome/Data/Tipo/Tamanho (a última com 80 e com 40 px, o mínimo):

| tema | antes (espaço vazio) | depois | seções / lista |
|---|---|---|---|
| escuro | `#272727` | `#191919` | `#191919` |
| claro | `#ffffff` | `#ffffff` | `#ffffff` |

Diferença pixel a pixel antes×depois (escuro): exatamente o retângulo vazio (LTR x=602..fim, RTL x=0..fim da faixa; 326×29 px sem barra de rolagem, 310×29 com), 0 px fora dele;
no claro 0 px.

## 5. Windows (referência da VM, já medida)

* Escuro (`.state/p5/visual-20261118/vm-dark-details.png`, 1104x642): cabeçalho y=136..160 com divisores `#636363` em x=432/576/696/776; à direita do último divisor (x=777..1104)
  o cabeçalho é `#191919`, igual ao fundo da lista.
* Claro (`.state/fidelity/reference/phase5/light-20261114T193431Z/crops/A03.png`): à direita do último divisor (`#e5e5e5` em x=776) o cabeçalho é `#ffffff`, igual à lista.

O Windows pinta o espaço vazio com a cor das seções; a captura «quero» do usuário é o mesmo resultado.

## 6. Teste

`tests/content/tst_content.cpp` `headerEmptyAreaIsTheSectionColour` (CTest `explorer-content`, DPR 1; `explorer-header-empty-area-dpr-1.5` / `-2` rodam só esse slot): 8 linhas
(claro/escuro × LTR/RTL × com/sem barra de rolagem), cada uma com a última coluna em 80 e 40 px; todo pixel de toda coluna não coberta por seção, do topo à base do cabeçalho, tem que ser
exatamente `explorerContentTokens().background`; o espaço é UMA faixa contínua no lado oposto à primeira seção; o divisor da última coluna (LTR) e o preenchimento da seção ficam como estavam.
RED (regra removida): as 4 linhas escuras falham com `#272727`; as claras passam antes e depois (a cor já era a mesma).
`EXPLORER_W46_SHOTS=<pasta>` grava os grabs.
