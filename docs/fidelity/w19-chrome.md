# Onda 19 — chrome da janela: menu avançado no canto, botão «···», ícones −15 %

Pedido do usuário (2026-11-28, verbatim, trechos): «temos que recriar o botão de configurações, porque o atual não parece nada com o do windows (…) vamos mover o menu avançado
para o canto superior esquerdo, ao lado da primeira aba. vamos deixar como no chrome — deixei duas imagens de referência (…) (com hover e sem hover). também diminui em 15 % os
ícones em anexo.» Anexos: `.state/p8/w19-in/ref-menu-{sem-hover,hover-azul}.png`, `ref-icones-barra-comandos.png` (recortar, copiar, colar, renomear, compartilhar, excluir).

## A. «Menu avançado» ao lado da primeira aba (Chrome «pesquisar abas»)

**Medido nas referências** (PIL, 347×84 px, 100 %): placa **28 × 28 px**, raio **8**, a 6 px da borda e a **6 px da primeira aba**; sem hover `#3c3c3c`, com hover **`#004b74`**
(azul escuro); chevron para baixo `#d2e3fb` (pico), braços a 45°, 7 px de largura, ~1,7 px de traço, tinta de 8 × 5 px centrada na placa. As referências só existem no escuro.

| | antes (onda 11) | agora |
|---|---|---|
| onde | linha do endereço, à direita da pesquisa, botão 40 × 40, glifo 34 px | faixa de título, **antes da 1ª aba**, placa 28 × 28 em (8, 8) da faixa (centrada no corpo de 31 px da aba), 6 px até a aba |
| pesquisa | 205 px | **253 px** de volta (a linha do endereço terminou como antes da onda 11: 8 + 3 de margem à borda = 11 px) |
| menu | os mesmos 7 itens, ancorado pelo canto direito | **os mesmos itens**, abre **abaixo** do botão, borda esquerda = borda esquerda do botão |
| ordem de Tab | pesquisa → chevron | o chevron é a **primeira** parada (depois da barra de comandos o ciclo volta a ele) |

Implementação: `TabMenuButton` (`pcmanfm/explorerchrome.cpp`, desenhado à mão: placa + chevron vetorial em px lógicos, então escala com o DPR), `TitleBar::setLeadingButton`;
cores/medidas em `ExplorerTokens::tabMenu()` / `kTabMenu*` (`explorertokens.h`). A barra de abas reserva 28 + 6 px à esquerda (o resto da faixa — arrastar, duplo clique, «+»,
rolagem, fechar — não mudou; as abas começam em x = 42 em vez de 8).

**Tema claro (derivado, sem referência):** placa `#b9cddc` (um passo mais escura que a faixa `#ccdeeb`), hover `#a8c7fa` (azul claro, equivalente do azul escuro), pressionado/menu
aberto `#8fb4f0`, chevron `#1b1b1b` (placa normal) e `#041e49` (hover). Contraste do glifo (WCAG, no teste): normal ≥ 3:1 (≈ 8:1), hover ≥ 3:1 (≈ 9:1), pressionado ≥ 3:1.
**Escuro:** normal `#3c3c3c`, hover `#004b74`, pressionado `#003a5c` (derivado), chevron `#d2e3fb`.
**Foco por teclado:** anel de 2 px (`#60cdff` escuro / `#0067c0` claro, ≥ 3:1 contra a placa e a faixa), só para foco de Tab/atalho (não para clique). Tooltip e nome acessível
«Menu avançado» (iguais). Não havia acelerador Alt+… para o menu (o texto não tinha `&`), nada foi acrescentado. O item «Preferências» e o menu em si não foram tocados.

Janela estreita (760 px, 7 abas): o botão não some nem sobrepõe abas, «+» nem botões de legenda (teste). **Testes de propósito trocados** (fixavam a posição antiga):
`advancedChevronSitsRightOfTheSearchOnTheAddressRow`, `advancedMenuIsAnchoredByItsRightCorner`, `tabGoesFromTheSearchFieldToTheChevron` (tests/bars) e, em tests/chrome, a
pesquisa 205 → 253 px / fim em 1044 → 1092, a sonda de cor da aba ativa (x 30 → 64, agora há o botão antes) e `advancedChevronPointsDownAsTheMirrorOfTheOldUpChevron` (o botão não tem mais
ícone: o vértice do chevron continua abaixo dos braços, medido por pixels). §L de `bars-alignment.md` fica como história.

## B. «···» (Ver mais) — o que foi assumido como «botão de configurações»

O app não tem um botão com engrenagem. O único controle de «configurações» da barra é o **«···»** do fim da barra de comandos, cujo menu termina em **Opções** (engrenagem). Foi o que
se recriou. Medido na VM do Windows 11 (build 26300, 96 dpi, escuro, página Início; `.state/p8/w19-ref/settings-btn/`, `RESUMO.md`/`MANIFEST.md`):

| | Windows | app antes | app agora |
|---|---|---|---|
| placa | 40 × 36, raio 4 | 42 × 36 | **40 × 36** |
| hover / pressionado (escuro) | `#272727` / `#222222` (barra `#191919`) | `#323232` / `#3a3a3a` | `#272727` / `#222222` |
| hover / pressionado (claro) | `#f6f6f6` / `#f9f9f9` (frames anteriores) | idem | idem |
| pontos | 3, diâmetro **3,1 px**, passo **6,23 px**, centro 0,74 px abaixo do centro da placa, `#ffffff` (escuro) / `#1b1b1b` (claro) | 2 px, passo 5,8 | medidas do Windows (`MoreDotsIcon`) |
| tooltip | «Ver mais» | «Mais» | «Ver mais» (`tr()`, en «See more») |

Os pontos têm o tamanho final (não passam pelos −15 %, ver C). O menu continua o mesmo (Selecionar tudo / Limpar seleção / Inverter seleção, Propriedades, Opções; com seleção também
Compactar, Fixar…, Copiar caminho): comparado lado a lado com o do Windows (escuro), linhas de 32 px, separador de 9 px, raio e fundo coincidem; os glifos de menu do app são mais finos
(arte do tema, não alterada). **Não medido na VM:** foco por teclado do «···» (o anel genérico do app, 1 px acento), pressionado claro, menu claro. Obs. para a coordenação: os
`cmdHover`/`cmdPressed` **escuros** dos demais botões da barra (`#323232`/`#3a3a3a`) divergem do Windows (`#272727`/`#222222` também em «Detalhes», frame `det-dark-hover`); só o «···» foi
corrigido (escopo do pedido).

## C. Ícones da barra de comandos −15 %

`ExplorerTokens::kCommandGlyphScale = 0.85` (UMA constante: 16 → 13,6 no desenho de 16 unidades; caixa de 20 px → glifo de 17 px a 100 %, 26 a 150 %, 34 a 200 %). `ScaledGlyphIcon`
envolve o ícone dos **botões** da barra (Novo, Recortar, Copiar, Colar, Renomear, Compartilhar, Excluir, Classificar, Visualizar, Detalhes), **acima** da decisão de camada
(Hayden/redesenho/Fluent): o glifo é desenhado numa imagem da caixa em px de DISPOSITIVO, com tamanho inteiro em px de dispositivo e o mesmo centro (diferenças ímpares: piso, ≤ 0,5 px
a 100 %), e copiado 1:1. Botão, espaçamento e rótulo não mudam (iconSize continua 20). As QActions mantêm o ícone cheio: **menus dropdown e de contexto não mudam** (teste). Setas de
dropdown (indicador de menu) não são ícones e não mudaram. O «···» é exceção (B). Teste/override: propriedade `explorerCommandGlyphScale` (1,0 = tamanho antigo).
`annotatedCommandInk` (tests/chrome, pixels da arte contra a medida do Windows a 100 %) passou a medir com a escala em 1,0 de propósito; a escala é afirmada em `tests/bars`.

## Testes (RED → GREEN)
`tests/bars`: `advancedButtonSitsBeforeTheFirstTabAtTheTopLeft` (claro/escuro × 760/900/1280/1920), `advancedButtonColoursGlyphAndFocusRing`, `advancedMenuOpensBelowTheButton`,
`tabStartsAtTheAdvancedButton`, `titleStripKeepsDragNewTabAndMaximise`, `commandBarGlyphsAre85PercentOfTheOldSize`, `moreButtonMatchesTheWindowsMeasure`; DPR 1 / 1,5 / 2.
Capturas de revisão: slot `captureWave19Evidence` (`W19_SHOTS_DIR`).

## Atualização da integração (w19-int)
Os fills **escuros** de hover/pressionado dos demais botões da barra de comandos foram conferidos nos recortes da VM (`.state/p8/ref/crops/cmdbar-hover-{classificar,visualizar,mais}-dark.png`, `det-btn-dark-{hover,pressed}.png`):
cor dominante do hover **(39,39,39) = `#272727`** e do pressionado **(34,34,34) = `#222222`** em TODOS (Classificar, Visualizar, Mais, Detalhes), iguais ao «···». `ExplorerTokens::kDark.cmdHover/cmdPressed`
passaram de `#323232`/`#3a3a3a` para `#272727`/`#222222` (teste `darkCommandHoverAndPressedAreTheWindowsOnes`). O claro (`#f6f6f6`/`#f9f9f9`) já era o medido.
