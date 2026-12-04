# Alinhamento vertical das barras e divisória da barra lateral (fase 8, onda 4)

Pedido do usuário (2026-11-24): «1- ao expandir a barra lateral esquerda, a divisória precisa expandir junto; 2 e 3- subir os ícones alguns pixels pra
ficarem verticalmente alinhados ao centro das respectivas barras e não colados nas bordas». A imagem marcada (`.state/p8/user/6-polish-markup.png`)
resolveu a ambiguidade: **(1)** a linha horizontal da barra lateral acima de «Este Computador»; **(2)** os dois ícones de modo de exibição da barra
de status; **(3)** o botão «Detalhes» da barra de comandos.

Material de referência (clean room, só capturas): `.state/p8/polish-ref/` (`MANIFEST.md` com SHA-256, `full/`, `crops/`, `data/`, `tools/`, `app/before|after`).
Implementação: `pcmanfm/explorerstyle_nav.{h,cpp}`, `pcmanfm/statusbar.{h,cpp}`, `pcmanfm/explorerchrome.cpp`, `pcmanfm/explorercontent.cpp`.
Testes: `tests/bars/tst_bars.cpp` (CTest `bars-{fluent,clean}-dpr{1,15,2}`).

## 1. A divisória que não acompanhava o painel

**Qual era:** o separador de grupo de 1 px que o `NavDelegate` pinta na linha de «Este Computador» (entre o bloco de pastas e Este Computador/Rede).
Estava fixo em **121 px** (`fillRect(left + 10, …, 121, 1)`), ou seja, só cobria o painel de 158 px; alargando o painel (arrastando o splitter) ele
ficava no mesmo lugar. O splitter vertical, a barra de endereço e a barra de comandos nunca dependeram da largura do painel (diferença entre capturas
de 3 larguras: 0 px acima da área de conteúdo, na VM).

**Medição na VM** (Windows 11 pt-BR, 1440×900, 100 % físico, claro e escuro; janela própria em `C:\Users\Public\ExplorerFidelityPhase5\task-owned\p8b-nav`,
divisor do painel arrastado por entrada QEMU de 158 → 258 → 358 px; `full/nav-{dark,light}-w{0-default,1,2,0b}.png`, `tools/measure_div.py`,
`data/nav-divider-measure.txt`):

| Largura do painel | Linha 1 px (y) | Primeira coluna | Última coluna | Cor claro / escuro |
|---|---|---|---|---|
| 158 (padrão) | 294 e 614 (janela em y 40) | 78 = borda do painel + **10** | 198 = splitter (226) − **28** | #d6d6d6 / #383838 |
| 258 | idem | 78 | 298 = splitter (326) − 28 | idem |
| 358 | idem | 78 | 398 = splitter (426) − 28 | idem |

Regra: primeira coluna = borda esquerda do painel + 10; última coluna = **largura − 28** (inclusive); espessura 1 px; o preenchimento de seleção/hover e os alfinetes
já acompanhavam a largura (usam `row.right()`), só o divisor não. A cor escura medida é **#383838** (o app usava #454545, «unchanged» da fase 5; claro #d6d6d6 já batia).

**Correção:** `kExplorerNavDividerLeft = 10`, `kExplorerNavDividerRight = 27`; largura = largura do widget da árvore − 37. Cor escura → #383838.
Antes/depois no app real (Xephyr privado, DPR 1, `app/before|after/*-10-larga*.png`, `tools/measure_div_app.py`):

| Largura do painel | antes: divisor | depois: divisor |
|---|---|---|
| 158 | x 10..130 (121 px), 27 px livres à direita | x 10..130 (121 px), 27 livres |
| 256 | x 10..130, **125 px livres** | x 10..228 (219 px), 27 livres |
| 356 | x 10..130, **225 px livres** | x 10..328 (319 px), 27 livres |
| 456 | x 10..130, **325 px livres** | x 10..428 (419 px), 27 livres |

Teste RED/GREEN: `BarsTest::groupDividerFollowsThePaneWidth` (offscreen; alarga o splitter para 158/258/358/458 e mede primeira/última coluna da linha
na grab da árvore, claro e escuro, DPR 1/1,5/2). RED na base (`pane 258: last 130 want 230`), GREEN depois.

### 1b. Onda 5 (item E) — a linha vai até a borda vertical da barra lateral (desvio deliberado do Windows medido) — **REVERTIDO na onda 7, ver §1d**

> Histórico. O valor atual é o da §1d (recuo direito 27, a medida do Windows); o texto abaixo descreve o que existiu nas ondas 5 e 6.

Pedido do usuário (2026-11-25): «queremos que o divisor horizontal da barra lateral esquerda (…) se estenda até a borda vertical da barra (atualmente,
parece haver um padding ou algo do tipo)». O «padding» era o recuo direito medido na VM (28 px, tabela acima): o Windows para a linha 28 px antes da borda
direita; o usuário quer a borda.

**Decisão:** o recuo direito é a constante única `kExplorerNavDividerRight` (`pcmanfm/explorerstyle_nav.h`), agora **0**; o recuo esquerdo continua
`kExplorerNavDividerLeft = 10` (o usuário só falou da borda vertical). Para voltar ao Windows medido, basta `kExplorerNavDividerRight = 27` (a coluna
final é `largura − 1 − recuo`; 27 reproduz «largura − 28»). **Este é um desvio deliberado do Windows medido, pedido pelo usuário**; as medidas da seção 1
(10 px à esquerda, 28 px à direita, cor, espessura) continuam sendo a referência do Windows.

**Última coluna útil:** a largura usada é a da *viewport* da árvore (não a do widget): sem barra de rolagem vertical ela é a largura do painel; com a
barra visível a linha termina na última coluna antes da barra e nunca é pintada sobre ela.

Testes (`tests/bars/tst_bars.cpp`, CTest `bars-{fluent,clean}-dpr{1,15,2}`): `groupDividerFollowsThePaneWidth` (painel de 158/258/358/458 px, claro e
escuro: primeira coluna = 10 px, **última coluna = última coluna do painel, exata**), `groupDividerReachesTheEdgeOfAnOddPane` (201/257/333 px) e
`groupDividerStopsAtAVisibleScrollBar` (barra de rolagem visível). RED na base (`last 366 want 387` a DPR 1,5: a linha parava 28 px antes), GREEN depois.

### 1d. Onda 7 (item G) — o desvio da §1b foi REVERTIDO a pedido do usuário

Pedido do usuário (2026-11-25), verbatim: «antes pedi para que o divisor horizontal da barra lateral esquerda se estendesse até a borda vertical da barra, mas
não gostei do resultado, então pode reverter».

**Decisão:** `kExplorerNavDividerRight` (`pcmanfm/explorerstyle_nav.h`, constante única das **duas** divisórias: a de Este Computador e a de Início/fixadas da §1c)
volta a **27**: a linha termina em **largura − 28** (última coluna, inclusive), a medida da VM da tabela da §1. O recuo esquerdo continua 10
(`kExplorerNavDividerLeft`). **Esta é de novo a medida atual e a única regra**; não há mais desvio do Windows aqui. A largura continua proporcional ao painel
(pedido da onda 4): `largura do viewport − 10 − 27`, então alargar o splitter alarga a linha, só o recuo direito é fixo. Com barra de rolagem vertical
visível o recuo vale a partir da borda do viewport (a linha nunca passa sob a barra).

Testes (`tests/bars/tst_bars.cpp`, CTest `bars-{fluent,clean}-dpr{1,15,2}`): `groupDividerFollowsThePaneWidth` (painel de 158/258/358/458 px, claro e escuro:
primeira coluna = 10, **última coluna = largura − 28** ±1 px de dispositivo, e bem antes da borda), `firstGroupDividerSitsBetweenInicioAndThePinnedFolders` (a
segunda divisória: mesma regra), `groupDividerKeepsTheMeasuredRightInsetOfAnOddPane` (201/257/333 px) e `groupDividerStopsBeforeAVisibleScrollBar`.
RED no HEAD anterior (`pane 158 light: last 157 want 130`; a DPR 1,5: `last 236 want 196`), GREEN depois. O `tst_nav` não fixa o recuo direito (só mede um
pixel a x = 40 da linha), então não precisou mudar.

### 1e. Onda 11 (item J) — recuo direito = recuo esquerdo (DESVIO DELIBERADO do usuário, a terceira palavra dele)

Pedido do usuário (2026-11-26), verbatim: «o espaço entre a divisória e a margem (2) é significativamente maior que entre a margem e a divisória (1). vamos
deixar 2 igual ao 1.» (print com as duas divisórias; 1 = borda esquerda da barra → início da linha, 2 = fim da linha → borda direita da barra).

Histórico do recuo direito, em ordem: **28 px** medido no Windows (§1) → **0** a pedido (§1b, onda 5) → **28** de novo a pedido (§1d, onda 7) → **10** agora, igual
ao recuo esquerdo. Vale a palavra mais recente: as medidas da VM (10 px à esquerda, 28 px à direita) continuam sendo a referência do *Windows*, mas o app
**não** a segue mais neste ponto; é um desvio deliberado, registrado aqui.

**Decisão:** `kExplorerNavDividerRight` (`pcmanfm/explorerstyle_nav.h`, constante única das **duas** divisórias: a de Início/fixadas e a de Este Computador) passou
a ser definida como `= kExplorerNavDividerLeft` (10): a primeira coluna da linha é a 11ª do painel (10 livres) e a última é `largura − 11` (10 colunas livres
à direita), em px lógicos, então a 150 % / 200 % são 15 / 20 px de dispositivo dos dois lados. A linha continua acompanhando o splitter (largura do viewport − 20),
a cor (#d6d6d6 / #383838) e a posição vertical não mudaram; com barra de rolagem visível o recuo vale a partir da borda do viewport.

| painel (lógico) | linha antes (onda 7) | linha agora | livres à esquerda / à direita antes | agora |
|---|---|---|---|---|
| 158 | x 10..130 | x 10..147 | 10 / 27 | 10 / 10 |
| 258 | x 10..230 | x 10..247 | 10 / 27 | 10 / 10 |

Testes (`tests/bars/tst_bars.cpp`, CTest `bars-{fluent,clean}-dpr{1,15,2}`): `groupDividerFollowsThePaneWidth`, `firstGroupDividerSitsBetweenInicioAndThePinnedFolders`,
`groupDividerKeepsTheSymmetricRightInsetOfAnOddPane` (antes `…KeepsTheMeasuredRightInset…`) e `groupDividerStopsBeforeAVisibleScrollBar` agora exigem
**colunas livres à direita == colunas livres à esquerda** (±1 px de dispositivo) e última coluna = `largura − 11`. RED na base 4e0bcd8 (`pane 158 light: last 130 want 147`;
a DPR 1,5 `last 196 want 221`), GREEN depois.

### 1c. Onda 6 (item 1) — a SEGUNDA divisória: entre Início e as pastas fixadas

Pedido do usuário (capturas do app real × Windows): a barra lateral do Windows tem **duas** divisórias horizontais; o app só pintava a de «Este Computador».

**Medição na VM** (as mesmas capturas da §1, `.state/p8/polish-ref/full/nav-{dark,light}-w0-default.png`, 100 %, 1440×900; nenhuma captura nova foi necessária;
medido por PIL com `tools/measure_div.py` e o agrupamento de linhas de ícones): no Windows o painel lista
`Início · Galeria · OneDrive | Área de Trabalho · Downloads · … · task-owned | Este Computador · …` e as linhas 1 px estão em **y = 294** (entre OneDrive e
Área de Trabalho) e **y = 614** (entre task-owned e Este Computador):

| | divisória 1 (antes das fixadas) | divisória 2 (antes de Este Computador) |
|---|---|---|
| y (janela em y = 40) | 294 | 614 |
| primeira / última coluna (painel de 158) | 78 / 198 (borda do painel + 10 / splitter − 28) | idem |
| cor claro / escuro | #d6d6d6 / #383838 (pixel a pixel nas duas linhas) | idem |
| passo entre o centro do último ícone do grupo e o do primeiro do grupo seguinte | OneDrive 261 → Área de Trabalho 325,5 = **64,5** | task-owned 581 → Este Computador 646 = **65** |
| linha em relação ao centro do ícone acima / abaixo | +33 / −31,5 | +33 / −32 |

As duas divisórias têm **a mesma geometria, cor e recuo**. **Decisão:** o app não tem Galeria nem OneDrive, então o ponto equivalente é o **limite entre Início e a
primeira pasta fixada** (Downloads): a linha existe se a linha anterior da árvore é «Início» e a atual é uma pasta fixada
(`NavDelegate::startsPinnedGroup`, `pcmanfm/explorerstyle_nav.cpp`). Sem pastas fixadas (home sem pastas XDG) não há linha, e «Este Computador» continua com a sua.
Mesma geometria da existente: a linha da pasta ganha o espaço `kExplorerNavDividerExtra = 33` px acima dos seus 32 px (passo 65 = 32 + 33, igual ao de Este
Computador), linha de 1 px a 16 px do topo da folga, primeira coluna `kExplorerNavDividerLeft = 10`, última coluna = última coluna útil do painel
(`kExplorerNavDividerRight`, uma só constante para as duas linhas: 0 na onda 6, **27 desde a onda 7**, §1d), cor `explorerNavTokens().divider`. A folga é fundo (não recebe
hover, clique, cursor de mão) como a de Este Computador, porque `extraTop()` já trata qualquer linha com `startsGroup`.

**No app real** (Xephyr privado, DPR 1, claro, `clean`): linhas 1 px em y = 210 e y = 467 (janela em y = 20), x = 31..178 em ambas (borda do painel em 21: recuo 10, última coluna 178 = painel de 158 px).

Teste: `BarsTest::firstGroupDividerSitsBetweenInicioAndThePinnedFolders` (claro/escuro × painel 158/258 × DPR 1/1,5/2 × Fluent/clean): passo 65 entre Início e
Downloads, 32 entre as demais fixadas, linha na linha `top + 16`, primeira coluna = 10, última = largura − 28 (§1d; na onda 6 era a última do painel), **nenhuma** linha acima de Documentos nem de Início, a de Este
Computador continua. RED na base (`Actual 32 Expected 65`), GREEN depois. Os testes de `tst_nav` que usavam o retângulo inteiro da linha Downloads
(altura 32, centro) passaram a medir os 32 px de conteúdo (`bottom() + 1 − 32`).

### 1f. Onda 47 — Início 7 px mais baixo (DESVIO DELIBERADO do usuário, a palavra dele vale sobre a medida)

Pedido: «só uma pequena alteração estética» com um par de recortes do painel lateral (escuro, 100 %, 219×83 px): `.state/p8/w47/inicio-hoje.png` (como está) e
`inicio-quero.png` (como quero). Superfície = a linha **Início do painel lateral** (recorte: linha 1 px do fim da barra de comandos em y = 12, divisória
vertical do painel em x = 205, a do botão «Novo» em x = 102 nas linhas 0–5; o painel começa em y = 13). Medido por PIL: as imagens são idênticas **exceto** a
linha Início, 7 px mais baixa (ícone y 28–39 → 35–46, texto 34–39 → 41–46, x iguais); a divisória sob ela (y = 67, #383838) **não** se moveu. Um render do app
da base 9e57d333 (Xephyr privado, escuro, DPR 1, pt_BR) é **pixel a pixel igual** ao «hoje» na região do texto (diferença máxima 0) e na linha do fim da barra de
comandos/divisória (y = 55 abaixo dela, como no recorte): o «hoje» é este mesmo app, não outra versão/escala.

| (coordenadas do painel, px lógicos) | antes | depois |
|---|---|---|
| espaço acima de Início (`kExplorerNavTopInset`) | 6 (REPORT §5, medido na VM) | **13** (= 6 + `kExplorerNavInicioShift` 7) |
| 32 px de Início | 6–37 | **13–44** |
| espaço acima de Downloads (`kExplorerNavPinnedGroupExtra`) | 33 | **26** (33 − 7) |
| divisória sob Início (`kExplorerNavDividerAbove` = 17 acima dos 32 px da linha) | 54 (topo + 16 de 33) | **54** (topo + 9 de 26) |
| 32 px de Downloads, Documentos…, Este Computador e o resto | 71–102, 103–… | **iguais** (71–102, 103–…) |

Mudou só a linha Início: a folga do primeiro grupo encolheu 7 px na mesma medida em que a de cima cresceu, então a divisória e tudo abaixo ficam onde estavam
(o recorte mostra só até y = 82; as linhas abaixo da divisória estão fora dele, e «tudo o mais igual» foi a leitura mais conservadora do par). A folga de
33 px acima de «Este Computador» e a linha dela (topo + 16) não mudam. Hover, preenchimento, mão e clique seguem `hitIndex` (só os 32 px de conteúdo): os 13 px
acima de Início e os 26 acima de Downloads são fundo. Vale no claro e no escuro, DPR 1/1,5/2, RTL (só muda a vertical), Fluent/Windows/clean (a geometria é da
linha, não do ícone).

**Contradiz medidas da VM** (§1c e REPORT §5): Início a 6 px do topo e a divisória a +33 px do centro do ícone de cima (aqui: 22 → 29 e 33 → 25 px do centro
de Início, pois o app não tem Galeria/OneDrive entre os dois). O usuário quer assim.

Testes: `tst_nav` `firstRowStartsThirteenPixelsBelowThePaneTop` (era `…SixPixels…`) e `inicioIsSevenPixelsLowerAndTheRestOfThePaneStaysPut` (centro da
tinta do ícone/do texto = 29, divisória em 54, Downloads 71, Documentos 103, Este Computador no mesmo lugar, mão/hover/clique só em 13–44; CTest
`nav-ui`, `nav-sidebar-dpr{15,2}`); `tst_bars` `firstGroupDividerSitsBetweenInicioAndThePinnedFolders` (passo 58 entre Início e Downloads, linha em topo + 9).

## 2. Ícones fora do centro vertical das barras

### Método
Referência = **centro vertical da caixa de tinta** de cada glifo na VM, em linhas contadas do topo da janela (borda externa = linha 0, formato
`(primeira+última)/2`), claro = escuro (`data/vm-reference-centres.json`; capturas `full/nav-*-w0-default.png` + as de 3840×2160 da fase 7 como
conferência independente: mesmos valores). A janela do app em Xephyr tem exatamente a mesma geometria de barras (título linhas 1–39, endereço 40–87,
comandos 88–135, conteúdo desde 136), então o desvio é `medido − referência`. O app foi capturado no Xephyr privado (clean e Fluent, claro e escuro,
DPR 1) e os mesmos números saem do teste de pixel offscreen (DPR 1/1,5/2). **O Windows não centra a maioria dos glifos**: na barra de comandos os
glifos ficam **+1,0** e os rótulos **+1,0…1,5** abaixo do centro geométrico (111,5), e a referência mantém isso.

### Causas encontradas
1. **Barra de status** — `QStatusBar` começa seus itens 3 px abaixo do topo (`vbox->addSpacing(3)`): o widget dos dois botões de 24 px ficava em y=3, com o fundo
   **cortado pela borda da janela** (3 px para fora) e o glifo 3 px baixo. No Windows a caixa de 24 px ocupa a barra inteira (linhas 708..731). Correção: a caixa
   dos botões é filha livre da barra em y=0; um espaçador permanente de mesma largura mantém o layout (`StatusBar::eventFilter` a acompanha).
2. **Barra de comandos** — `QToolBar#explorerCommands QToolButton { padding:4px 5px 0 5px }` (herança do item 12, «mantém glifo e rótulo onde a VM mediu»)
   punha glifo e rótulo **2 px abaixo** do que a VM mede agora, em **todos** os botões, incluindo «Detalhes» (item 3). Correção: `padding:0 5px 0 5px`.
   Os quatro ícones pintados por `CommandIcon` (Novo, Classificar, Visualizar, Detalhes no Fluent) já vinham compensados por `translate(…, -3)`; viraram `-1`
   (o glifo do clean usa SVG e já ficou certo só com o padding). Os 4 hashes de `fluentIconsOfTheWiredControlsAreUnchanged` foram regravados por esse deslocamento de 2 px.
3. **Botão «+» de nova aba** — 2,5 px acima do Windows (margens 4/2 → 6/0, centro da tinta 21,5 → 23,5; Windows 24,0).
4. **Cabeçalho de colunas** — o rótulo «Nome» ficava 2 px abaixo (centro 14,0; Windows 12,0 com cabeçalho de 24 px): retângulo do texto encurtado 4 px embaixo.

### Desvios > 1 px antes → depois (centro da tinta, linhas desde o topo da janela; DPR 1, escuro; claro idêntico)
«Barra de status»: relativo ao centro da barra (24 px). «Cabeçalho»: relativo ao topo do cabeçalho.

| Superfície | Item | Windows | Antes (clean) | Depois (clean) | Antes (Fluent) | Depois (Fluent) |
|---|---|---|---|---|---|---|
| título/abas | + nova aba | +24.0 | 21.5 (-2.5) | 23.5 (-0.5) | 21.5 (-2.5) | 23.5 (-0.5) |
| barra de comandos | Novo texto | +113.5 | 115.0 (+1.5) | 113.0 (-0.5) | 115.0 (+1.5) | 113.0 (-0.5) |
| barra de comandos | Recortar | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| barra de comandos | Copiar | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| barra de comandos | Colar | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| barra de comandos | Renomear | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| barra de comandos | Compartilhar | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| barra de comandos | Excluir | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| barra de comandos | Classificar texto | +113.0 | 115.0 (+2.0) | 113.0 (+0.0) | 115.0 (+2.0) | 113.0 (+0.0) |
| barra de comandos | Visualizar texto | +113.0 | 115.0 (+2.0) | 113.0 (+0.0) | 115.0 (+2.0) | 113.0 (+0.0) |
| barra de comandos | Mais ⋯ | +113.0 | 114.5 (+1.5) | 112.5 (-0.5) | 114.5 (+1.5) | 112.5 (-0.5) |
| barra de comandos | Detalhes ícone | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 112.5 (+0.0) | 112.5 (+0.0) |
| barra de comandos | Detalhes texto | +113.0 | 115.0 (+2.0) | 113.0 (+0.0) | 115.0 (+2.0) | 113.0 (+0.0) |
| barra de status | modo Ícones grandes | +0.0 | 3.0 (+3.0) | 0.0 (+0.0) | 3.0 (+3.0) | 0.0 (+0.0) |
| cabeçalho | "Nome" (texto) | +12.0 | 14.0 (+2.0) | 12.0 (+0.0) | 14.0 (+2.0) | 12.0 (+0.0) |

Na barra de comandos o «Detalhes» (item 3 do pedido) passou de ícone 114,5 / rótulo 115,0 para 112,5 / 113,0 (Windows 112,5 / 113,0), que é o centro do botão de 36 px;
a placa do botão (6 px acima / 4 abaixo, medida no item 12) não mudou. Contagem de desvios > 1 px: **15 → 0** (clean) e **14 → 0** (Fluent), claro e escuro.
Fora da tabela, `modo Detalhes` da barra de status também era −1,0 (agora 0,0).

### Tudo o que foi medido e ficou dentro de 1 px (sem mudança)
Título: ícone da aba, ✕ da aba, minimizar/maximizar/fechar. Endereço: voltar/avançar/subir/atualizar, ícone silhueta, chevron do crumb, lupa da busca.
Comandos: chevrons ⌄ (112,5), Novo ícone. Barra lateral: ícones (0,0/−0,5), chevron da árvore (0,0; Windows +0,5), setas de ordenação (1,5; Windows 2,0).
Status: divisor, modo Ícones grandes. Este Computador/painel Detalhes (captura máxima da p8): título do grupo, chevron do grupo e textos dos blocos dentro de 1 px.
No limite exato de 1,0 px (aceitos pelo teste, não corrigidos; o próprio Windows tem ±0,5 de arredondamento de fonte):

| Superfície | Item | Windows | Medido | Desvio |
|---|---|---|---|---|
| título/abas | ícone da aba | +23.0 | 24.0 | +1.0 |
| barra de status | texto "N itens" | -0.5 | -1.5 | -1.0 |
| barra lateral | texto Início | -0.5 | 0.5 | +1.0 |
| barra lateral | alfinete (linha fixada) | +0.5 | -0.5 | -1.0 |

### Testes (`tests/bars/tst_bars.cpp`)
Mede a caixa de tinta por ROI do widget real (grab da janela, fundo = cor mais frequente do ROI) e compara com a tabela da VM, tolerância 1 px lógico
(+0,5 px de dispositivo com DPR fracionário; rótulos de texto +0,5 px lógico fora de 100 %, porque a VM só existe a 100 % e a fonte é rasterizada por dispositivo):
`barGlyphsSitOnTheMeasuredCentre` (comandos, endereço, título/abas, busca, ícone silhueta), `statusModeButtonsAreCentredInTheStatusBar` (geometria: primeira e última
linha da barra + centros 12,5/11,5 + texto 11,0), `columnHeaderLabelAndArrowSitOnTheMeasuredRows`, `navigationRowsKeepTheirGlyphsOnTheRowCentre`, `groupDividerFollowsThePaneWidth`.
Claro e escuro × Fluent e clean × DPR 1/1,5/2. Prova RED: com `pcmanfm/` revertido para a base, 8 dos 12 casos do DPR 1 falham (log `.state/bars-red-clean-dpr1.log`:
divisor 130 ≠ 230; rótulo Novo 115,0 ≠ 113,5; botões de modo fora da barra; cabeçalho 14,0 ≠ 12,0).

## 2b. Onda 11 — três ajustes pedidos pelo usuário (a palavra mais recente vale sobre as medidas)

### K. Ícones dos dropdowns da barra de comandos 5 px mais à direita (DESVIO DELIBERADO do usuário)

Pedido (2026-11-26), verbatim: «os ícones do dropdown de visualizar estão muito à esquerda, colados à margem do botão, o que fica esteticamente feio; vamos delocá-los
alguns pixel para a direita (uns 5px acho que será suficiente)».

**Antes** (print de 1920 px: placa de hover começando em x≈521, tinta do ícone em x≈524–540): a caixa de 16 px do ícone começava **exatamente na borda esquerda da
placa** (QSS: `padding-left:12px` do item + 2 de margem; no retrato do menu: caixa do ícone a 7 px da borda externa do menu, placa a partir de 7 − 0), com a arte dos
ícones 1–3 px dentro da caixa. O rótulo começava 17 px depois da caixa do ícone.

**Depois:** a caixa do ícone começa **5 px lógicos** dentro da placa (escala com o DPR, porque é QSS em px lógicos) e o rótulo acompanha os mesmos 5 px, então o
espaço ícone→texto continua 17 px; o menu fica 5 px mais largo (a largura vem da própria QSS; sem texto cortado). Implementação: `ExplorerAnimation::commandMenuStyleSheet()`
(`pcmanfm/exploreranimation.cpp`) = `menuStyleSheet()` + `QMenu::icon { margin-left:10px; } QMenu::item { padding-left:17px; }` (o QSS centra o ícone numa coluna que cresce com
`margin-left`: a caixa se move por metade da margem, por isso 2 × 5), constante `kCommandMenuIconShift = 5`.

| menu | caixa do ícone (a partir do retângulo do item) antes → depois | rótulo antes → depois | largura do menu (DPR 1) |
|---|---|---|---|
| Visualizar | 2 → 7 | 39–40 → 44–45 | 188 → 193 |
| Novo (Pasta) | 2 → 7 | 39 → 44 | 204 → 209 |
| Classificar (Crescente/Decrescente) | 2 → 7 | 39 → 44 | 268 → 273 |

**Consistência:** Novo, Classificar e Visualizar (e o submenu «Mostrar» de Visualizar, por herança) usam a mesma folha e tinham o mesmo defeito: todos mudaram. O menu avançado (o
chevron; sem ícones) e o **menu de contexto do clique direito (medido) não mudaram**: continuam em `menuStyleSheet()` / na folha própria do `explorercontextmenu`.

Teste: `BarsTest::commandBarMenuIconsSitFiveLogicalPxFurtherRight` (`tests/bars/tst_bars.cpp`; abre os três menus, mede por pixels a caixa do ícone e o rótulo de cada linha com ícone,
claro e escuro, DPR 1/1,5/2, Fluent e clean). RED na base (`explorerNew / &Folder: icon box 2 px inside the plate, want 7`), GREEN depois.

### L. O chevron «Menu avançado» sobe para a linha do endereço, à direita da pesquisa, 70 % maior (DESVIO DELIBERADO do usuário)

> **SUPERADO na onda 19** (`w19-chrome.md`): o botão foi para o canto superior esquerdo, ao lado da primeira aba, e a pesquisa voltou a 253 px. O texto abaixo é a história.

Pedido (2026-11-26), verbatim: «vamos aumentar o ícone do V circulado em 70% e move-lo para o lado direito da barra de pesquisa, como apontado na imagem anexa. para não
ficar apertado ou esteticamente desagradável, vamos diminuir um pouco a barra de busca para abrir espaço para encaixar o menu V, mantendo tudo dentro dos limites que já está
bem definido no programa».

**O controle:** o «V» é o `QToolButton#explorerAdvanced` («Menu avançado», `InstantPopup`): o botão que ficava logo à direita de «···» (`explorerMore`) na barra de comandos
(x≈696, y≈113 no print de 1920) e abre o menu clássico do aplicativo (Arquivo, Editar, Exibir, Ir, Favoritos, Ferramentas, Ajuda). Não é o menu de overflow: a barra de comandos
não tem lógica de overflow dependente dele (só o passo dos seis botões de ícone, `kCompactBelow = 820`, que não usa a posição nem a largura do chevron); ela apenas ganhou 32 px livres no fim.

**Depois** (`pcmanfm/explorerchrome.cpp`, constantes `kAdvancedIconSize`, `kAdvancedButtonSize`, `kRowGap`, `kSearchWidth`):

| | antes | depois |
|---|---|---|
| onde | barra de comandos, depois de «···» (botão 32 × 36) | linha do endereço (48 px), **à direita da pesquisa**, borda direita alinhada com onde a pesquisa terminava (1 borda + 3 + 8 = 11 px da borda da janela) |
| glifo (`iconSize`) | 20 px | **34 px** (20 × 1,7); tinta medida 13,0 × 8,0 px lógicos no clean (a tinta é a do desenho, só maior) |
| placa | 32 × 36 | **40 × 40** (cabe nos 48 px da linha, centrada; a placa cresceu para conter o glifo de 34 px), mesmas cores de hover/pressed dos botões da linha (`navHover`/`navPressed`) |
| pesquisa (1104 px de janela) | x 839..1092, **253** px | x 839..1044, **205** px = 253 − (40 + 8): largura do botão + a folga de 8 px que já separa cada par de campos da linha |
| barra de endereço | x 202..831 | **idêntica** (a barra expande; o espaço que a pesquisa cedeu foi para o botão, que ficou onde terminava a pesquisa) |

Folgas da linha: endereço→pesquisa 8, pesquisa→chevron 8, chevron→borda direita 11 (igual à da pesquisa antes). Limites mantidos: margens da janela, linha de 48 px, endereço ≥ 160 px
(verificado a 760 px, o mínimo da janela; pedidos de 700 px são limitados pela janela a 760 px), campos de 32 px.

**Comportamento preservado:** tooltip e nome acessível «Menu avançado»; `focusPolicy` StrongFocus; objectName `explorerAdvanced`. **Ordem de Tab** = ordem visual da esquerda para a
direita: … barra de endereço, **pesquisa, chevron**, depois a barra de comandos (`setTabOrder(explorerSearch_, advanced)`). O menu abre ancorado no botão **pelo canto direito**
(`RightAnchoredMenu`: borda direita do menu = borda direita do botão, limitada à tela; antes o Qt o alinhava à esquerda e só o invertia ao estourar a tela).
Estilo: `QToolBar#explorerNavigation QToolButton#explorerAdvanced` (a regra antiga era de `#explorerCommands`).

Testes (`tests/bars/tst_bars.cpp`, claro e escuro, Fluent e clean, DPR 1/1,5/2): `advancedChevronSitsRightOfTheSearchOnTheAddressRow` (janela de 760/900/1280/1920 px: está na linha de cima, não na
de comandos; ordem endereço < pesquisa < chevron sem sobreposição; folgas 8/8/11; placa 40 × 40 centrada; `iconSize` 34; pesquisa = 253 − (40 + 8); endereço ≥ 160; More < Detalhes dentro da
barra; nome/tooltip/foco; glifo desenhado e centrado por pixels), `advancedMenuIsAnchoredByItsRightCorner`, `tabGoesFromTheSearchFieldToTheChevron`. RED na base (`the chevron must live in the address row`;
`menu right 798, button right 711`; Tab não ia da pesquisa ao chevron), GREEN depois. Atualizados por consequência: `tests/chrome/tst_explorerchrome.cpp` (pesquisa 205, fim em 1044, `iconSize` 34, 11 botões na barra de comandos, a tinta do chevron ×1,7 sobre o fundo da linha).

## 3. NÃO MEDIDO / em aberto
* **Windows a 150 %/200 %**: a VM só foi capturada a 100 %; nesses DPR a conferência é o mesmo valor em px lógicos (os testes passam a 1,5 e 2).
* **✕ de limpar da busca** (aparece só com texto) e o **chevron da árvore de pastas** em todas as linhas: sem captura de referência da VM dedicada (o chevron foi medido 0,0 contra +0,5 de um só ponto).
* **Ícone de unidade da página Este Computador**: a arte do Windows (disco com logotipo, 33 px de altura) é outra; só o rodapé coincide (71 × 70). Alinhamento de centro não comparável.
* **✕ da aba**: o glifo do app tem 12×12 px e o do Windows 9×9 (centros 23,5 × 23,0); é tamanho, não alinhamento, e não foi alterado.
* **Botão «Detalhes»**: o glifo agora está centrado no botão como no Windows; se o usuário ainda o achar baixo, o que restaria é a posição da placa (6 acima/4 abaixo, medida na onda 2), não o glifo.
* Texto «N itens» (−1,0), rótulo das linhas da barra lateral (+1,0), alfinete (−1,0) e ícone da aba (+1,0) ficaram no limite; mover 1 px quebraria testes fotométricos antigos sem ganho medido.
