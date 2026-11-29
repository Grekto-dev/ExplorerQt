# Comportamento do mouse na barra de endereço — Windows × nosso app

Origem: pedido 6 do usuário (`.state/agents/p8-user-requests.md`). Duas gravações de tela, 1920×1032, 30 fps:

| Arquivo | Conteúdo | Duração | Quadros |
|---|---|---|---|
| `Gravação de tela 2026-11-23 185052.mp4` | **Windows** (VM em janela; Downloads vazio) | 11,67 s | 350 |
| `Gravação de tela 2026-11-23 185115.mp4` | **nosso app** (`/home/pedro/Downloads`) | 8,90 s | 267 |

Quadros extraídos com `ffmpeg -vsync 0` para `.state/p8/video/{win,app}/fNNNN.png` (N = 1…350 / 1…267; **t = (N−1)/30 s**). Folhas de contato e recortes ampliados em `.state/p8/video/sheets/`. Todos os recortes foram **vistos** (visão), e os valores abaixo foram confirmados por amostragem de pixel (RGB do quadro, sem compressão adicional além da do MP4).

> Convenção: `fN` = quadro N; `tX,XX s` = (N−1)/30. "Hover total" = o preenchimento aparece num único quadro (sem quadro intermediário a 30 fps ⇒ transição < 33 ms).

## 0. Limites do que o vídeo permite

* O vídeo do Windows **só contém movimento do mouse e cliques nos chevrons** (3 flyouts). **Não há** clique em rótulo de segmento, clique na área vazia, botão direito, hover no ícone da esquerda, hover na área vazia nem no chevron entre o ícone e o primeiro nome. Tudo isso está marcado **NÃO MEDIDO** (§6) e vai para a lista de medição na VM (§7).
* O estado do botão do mouse **não é visível** (o gravador não desenha cliques). "Pressionado" é **inferido** pelo preenchimento do chevron (§2.3).
* Escala vídeo → pixel do convidado: a tela do convidado ocupa x = 170…1749 (1579 px) no vídeo; barra de tarefas ≈ 50 px no vídeo (≈ 48 px nominais) ⇒ **≈ 1,0–1,08** (a barra de endereço mede 34–35 px no vídeo contra 32 px nos tokens medidos antes na VM). Todas as medidas abaixo estão em **px de vídeo**; para o convidado divida por 1,04 ± 0,04. Escala exata: **NÃO MEDIDO**.
* Só o tema **escuro** foi gravado. Valores do tema claro: **NÃO MEDIDO** (mantidos os tokens já medidos).
* O fundo da janela do Windows é Mica translúcido (muda de matiz com o papel de parede): por isso o fundo da barra varia de (51,40,37) a (55,38,41) conforme o x. Preenchimentos abaixo são dados como **delta de luminância sobre o fundo local** (≈ sobreposição de branco: delta/204).

## 1. Geometria medida no Windows (px de vídeo)

| Item | Valor | Evidência |
|---|---|---|
| Barra | x 400…1335, y 100…134 (altura ≈ 34–35) | f10, coluna x=1100 e linha y=117 |
| Grupo de segmento (rótulo + chevron) | y 104…129 (26 px; 4 px de folga em cima e em baixo) | f60, diff vs f40 |
| Caixa do rótulo | "Windows (C:)": x 633…741 (109 px); texto 643…732 ⇒ **≈ 10 px de folga de cada lado** | f60 |
| Caixa do chevron | x 742…766 (≈ 25 px) ao lado do rótulo, sem espaço entre elas; glifo centrado em x≈754 (≈ 5×8 px) | f60/f76 |
| Segmentos seguintes | começam exatamente onde o chevron anterior termina: "Usuários" 767…845, chevron 845…870; "pedro" 871…930, chevron 930…956; "Downloads" 957…1051 | varredura de intervalos f42–f291 |
| Raio dos cantos | ≈ 4 px (visível no ampliado 3×) | f263–f270 |
| **Último segmento (Downloads)** | **sem chevron** depois dele (a pasta está vazia: "Esta pasta está vazia") | f1, f263–f270 |

## 2. Linha do tempo do Windows (cada linha: quadro/tempo → ação do mouse → resultado)

### 2.1 Entrada e hover do rótulo
| Quadros / t | Mouse | Resultado visual |
|---|---|---|
| f1–f43 (0–1,40 s) | fora da barra (f1: mão sobre "OneDrive" na barra lateral; f40: seta sobre o cabeçalho "Data de modificação") | barra imóvel (diferença média < 0,3 em todos os quadros) |
| f44–f48 (1,43–1,57 s) | sobe e aparece o cursor **I-beam (cursor de texto)** em ≈ (740,130), isto é, na **faixa inferior da barra (y 130–134), abaixo da caixa do segmento** | nenhum realce em nenhum segmento |
| f49 (1,60 s) | cursor vira **seta** com a ponta em ≈ (737,129) (borda inferior da caixa) | ainda sem realce |
| **f50 (1,63 s)** | seta com a ponta em ≈ (736,128), dentro do rótulo "Windows (C:)" | realce aparece **de uma vez** (f49 = 0, f50 = total): rótulo 633…741 preenchido **+13** (≈ 6,4 % de branco; (51,40,37)→(63,53,52)); a metade do chevron (742…766) **não é preenchida**, mas ganha **contorno de 1 px** (+11 ≈ 5,4 %) que contorna **todo o grupo** (y 104 e 129; x 634…766). |
| f50–f72 (1,63–2,37 s) | cursor percorre o rótulo (seta o tempo todo) | estado estável: rótulo cheio + grupo contornado; fundo da barra inalterado (§2.5) |

### 2.2 Passagem do rótulo para o chevron
| Quadros | Mouse | Resultado |
|---|---|---|
| f72 | cursor na borda direita do rótulo | rótulo cheio (633…740) |
| **f73 (2,40 s)** | cruza para o chevron | quadro intermediário: rótulo só parcial (633…666 e 704…740), chevron ainda sem enchimento |
| **f74 (2,43 s)** | cursor sobre o chevron | **o rótulo perde o preenchimento (fica só contorno) e o chevron ganha preenchimento +13** (64,53,50). O grupo mantém o contorno. Troca em ≤ 2 quadros (≈ 33–67 ms), sem fade. |
| f74–f81 (2,43–2,67 s) | cursor parado sobre o chevron | chevron cheio (+13), rótulo só contornado |

O mesmo padrão se repete em "Usuários" (rótulo f118–f141, chevron a partir de f142 (4,70 s)), "pedro" (rótulo f179–f232, chevron a partir de f233 (7,73 s)) e em "Downloads" (f266 (8,83 s), sem metade de chevron).

### 2.3 Pressionar o chevron e abrir o flyout (3 vezes)
O preenchimento do chevron revela o estado do botão: hover = +13; **a partir de um quadro o valor cai para +7,7 (≈ 3,8 % de branco)** e fica assim até o flyout aparecer: é o estado "pressionado" (o botão do mouse **desce** e fica descido — "pressed" no WinUI é mais *fraco* que "hover").

| Chevron | hover | pressionado | flyout aparece | fecha | hover volta |
|---|---|---|---|---|---|
| após "Windows (C:)" | f74 (2,43 s) | **f82 (2,70 s)** (+7,7; 10 quadros pressionado) | **f92 (3,03 s)** | f106 último quadro aberto; **f107 (3,53 s)** fechado | f115 (3,80 s) |
| após "Usuários" | f142 (4,70 s) | f154 (5,10 s) | f156 (5,17 s) (2 quadros depois) | f167 último; **f168 (5,57 s)** | f174 (5,77 s) |
| após "pedro" | f233 (7,73 s) | f239 (7,93 s) | f245 (8,13 s) (6 quadros depois) | f253 último; **f254 (8,43 s)** | f263 (8,73 s) |

Conclusões (medidas): o intervalo pressionado → flyout varia de 2 a 10 quadros (67–333 ms): o flyout abre **ao soltar o botão (clique completo)**, não ao apertar. O flyout abre **em ≤ 1 quadro** depois da soltura.

* **Enquanto o flyout está aberto** o chevron fica preenchido com +7,0 (f92–f106) — a mesma aparência de "pressionado" — e o **glifo gira de ">" para "v"** (sentido horário, 90°): f245 ainda ">" → f246 intermediário → f247 "v" (≈ 2 quadros, ≈ 67 ms), terceiro flyout; no primeiro (f92 aberto) o glifo está em "v" em f94. Ao fechar o glifo volta para ">" em 3 quadros (f255 "v", f256–f257 intermediários, f258 ">") no terceiro flyout.
* **Fechamento**: no primeiro e no segundo flyout o cursor está **exatamente na mesma posição** no último quadro aberto e no primeiro fechado (f105→f106, f167→f168); sem fade nem animação de saída (a área do flyout vai de 52,2 de brilho médio para 28,7 em **um** quadro). Provavelmente um **segundo clique no próprio chevron** (alterna), mas **o gatilho (clique no chevron × clique fora × Esc) NÃO foi observado**.
* **Depois de fechar, o hover não é reaplicado enquanto o mouse está parado**: f107–f114 (8 quadros = 267 ms) com o cursor ainda sobre o chevron e **sem nenhum preenchimento**; só quando o cursor se move o hover volta (f115). Terceiro flyout: f254–f262 (9 quadros) sem preenchimento; volta em f263.

### 2.4 O flyout de subpastas (medido em f92–f110, f156–f168, f245–f254)
* **Posição**: borda esquerda do flyout = borda esquerda da caixa do chevron (x≈742,7 para o primeiro; coincide com o início do chevron); topo logo abaixo da barra (y≈136, a barra termina em 134 ⇒ folga ≈ 1–2 px). Largura **= conteúdo** (primeiro: 742…969 = 227 px pelo item mais largo "Arquivos de Programas (x86)"; segundo: ≈ 100 px para "pedro" / "Público"; terceiro: ≈ 150 px).
* **Estilo**: fundo cinza escuro opaco ≈ (43,43,43) (primeiro quadro estável f98), **cantos arredondados** (≈ 8 px no ampliado), borda de 1 px muito discreta, sem ícones — **somente texto** (fonte do sistema ≈ 14 px), recuo do texto ≈ 15–16 px a partir da borda esquerda, passo entre itens **≈ 35 px**.
* **Conteúdo**: as **subpastas da pasta do segmento**, em ordem alfabética sem distinguir maiúsculas, **incluindo pastas com ponto** (`.local`, `.windows-mcp`; no Windows o ponto NÃO é o marcador de oculto, o atributo é; ver §9.2): após "Windows (C:)" → `Arquivos de Programas, Arquivos de Programas (x86), inetpub, OEM, PerfLogs, tmpdrag, Usuários, Windows`; após "Usuários" → `pedro, Público`; após "pedro" → `.local, .windows-mcp, Área de Trabalho, Contatos, Documentos, Downloads, Favorites, Imagens, Jogos Salvos, Links, …` (continua; a lista visível tem **no máximo 10 itens** (f250: 10 linhas, a décima cortada) — rolagem/forma de rolagem **NÃO MEDIDO**). O item da pasta seguinte do caminho (ex.: "Usuários" no primeiro flyout) **não é destacado** nos quadros (cursor fora do flyout).
* **Animação de entrada** (f92–f97): o flyout aparece já no seu retângulo de saída e o **conteúdo desliza de cima para baixo**, recortado pela borda superior: 6 quadros (≈ 170–200 ms) até a posição final (a área média de brilho sobe de 48,7 em f92 a 52,2 em f97 e estabiliza). Segundo flyout: f156→f160 (5 quadros). A curva exata: **NÃO MEDIDO**.
* Hover do item, clique no item, teclado no flyout, rolagem: **NÃO MEDIDO** (o cursor nunca entrou no flyout).

### 2.5 Fundo da barra, cursor, tooltip
* **Fundo da barra constante**: amostra em (1100,105) = (55,38,41) e em (500,130) = (50,41,37) idênticos em todos os quadros f1–f340, inclusive com o cursor sobre segmentos/chevrons de f50 a f290. **A barra NÃO clareia quando o ponteiro está sobre um segmento.** Hover sobre a área vazia da barra: **NÃO MEDIDO** (o cursor nunca esteve lá).
* **Cursor**: **seta** sobre rótulos e chevrons (f50–f290); **I-beam** na faixa da barra que não pertence a nenhum segmento (f44–f48, y≈130, 4 px abaixo da caixa do segmento). Sem mãozinha em nenhum ponto da barra. I-beam na área vazia à direita: **NÃO MEDIDO** (mas é o mesmo tipo de superfície).
* **Tooltip**: **nenhum** apareceu na região (varredura da diferença abaixo da barra nos 350 quadros: só o ponteiro muda). Há cursor praticamente parado sobre "pedro" por ≈ 0,7 s (f212–f234, contagem de pixels alterados constante) e sobre os outros rótulos 0,6–0,8 s sem tooltip. Tooltip do ícone à esquerda: **NÃO MEDIDO**.
* Saída: hover do último grupo some em **f291 (9,67 s)** de uma vez (cursor sai da barra). Nenhum "fade".

## 3. Linha do tempo do nosso app (vídeo 185115)

| Quadros / t | Mouse | Resultado |
|---|---|---|
| f1–f22 (0–0,70 s) | fora da barra | barra em repouso (39,44,52) |
| **f23 (0,73 s)** | cursor entra na barra (seta, sobre "home") | **a barra inteira passa a (55,55,55) num quadro** (x 202…1646) e o segmento "home" ganha caixa **(58,58,58) = +3** (x 249…316 = 68 px: **rótulo + chevron na mesma caixa**, sem contorno, sem metade separada) |
| f23–f173 | cursor percorre home / pedro / Downloads, inclusive sobre o chevron | **a barra continua clara** durante todo o trecho; o realce é sempre a caixa única do segmento: home 249…316, pedro 317…385, Downloads 386…482 (inclusive o chevron final). Não existe estado separado para o chevron |
| **f54–f55 (1,77–1,80 s)** | clique sobre o **chevron** de "home" | caixa do segmento sobe para **(64,64,64) = +9 (mais forte que o hover)**; **f57 (1,87 s)**: a lista muda para `/home` (40 030 px alterados na área da lista) — **o clique no chevron navega para a pasta** |
| f74 (2,43 s) | cursor muda para "pedro" | realce passa para "pedro" (317…385) |
| f80–f82 (2,63–2,70 s) | clique em "pedro" | pressionado +9; **f84 (2,77 s)** navega para `/home/pedro`; a barra **continua mostrando "pedro > Downloads >"** (segmento à frente retido, "pedro" fica o ativo) |
| f107–f109, f119–f120, f124–f125 | 3 cliques no chevron de "pedro" (já ativo) | pressionado +9 por 2–3 quadros; nada acontece |
| f132–f170 | cursor sobre "Downloads" e o chevron final | caixa 386…482 (+3); chevron final **existe** (a pasta tem subpastas) |
| **f174 (5,77 s)** | cursor sai pela borda | barra volta a (39,44,52) num quadro |
| f202–f204 (6,70–6,77 s), f227–f238 (7,53–7,90 s), f250–f254 (8,30–8,43 s) | cursor cruza a borda inferior da barra em x≈900 (área vazia) | barra inteira (55,55,55) enquanto o ponteiro está dentro; **o cursor continua seta** (f204) |
| transições | — | todas de um quadro (hover, pressionado e tint da barra) |
| tooltip | — | nenhum no vídeo |

## 4. Diferenças comportamentais (Windows × nosso app)

| # | Windows | Nosso app (antes) | Evidência |
|---|---|---|---|
| D1 | Cada segmento é um **grupo dividido**: caixa do rótulo + caixa do chevron (25 px). O hover enche **só a metade sob o cursor** (+13) e **contorna o grupo todo** com 1 px (+11) | Caixa única (rótulo + chevron) com +3 (≈ 1,5 %) e sem contorno | W f50, f60, f76, f78; A f30, f88 |
| D2 | **Pressionado é mais fraco que hover** (+7,7 contra +13) | Pressionado **mais forte** (+9 contra +3) | W f82; A f54, f80 |
| D3 | **Clicar no chevron abre um flyout** com as subpastas daquela pasta (o clique navega só no rótulo) | Clicar no chevron **navega** para o segmento (é só tinta no preenchimento do botão) | W f82→f92; A f54→f57 |
| D4 | O flyout existe: texto sem ícones, cantos 8 px, alinhado ao chevron, largura = conteúdo, ≤ 10 linhas visíveis, passo ≈ 35 px, desliza de cima para baixo em 5–6 quadros, fecha em 1 quadro sem animação | Não existe | W f92–f106 |
| D5 | O glifo do chevron **gira 90°** (">" → "v") em ≈ 2 quadros enquanto o flyout está aberto; volta em ≈ 3 | Glifo estático | W f245–f258 |
| D6 | **A barra não muda de cor** quando o ponteiro passa por segmentos/chevrons | A barra inteira passa de (39,44,52) a (55,55,55) assim que o ponteiro entra, **inclusive sobre segmentos** | W f1–f340 (constante); A f23, f174 |
| D7 | Cursor **I-beam** fora dos segmentos; seta sobre rótulos e chevrons | Seta em toda a barra | W f44–f48 × f50+; A f204 |
| D8 | Depois do flyout fechar, **o hover só volta quando o mouse se move** (8–9 quadros sem preenchimento com o cursor parado) | (sem flyout) | W f107–f115, f254–f263 |
| D9 | O **último** segmento não tem chevron quando a pasta está vazia (Downloads vazio, f1) — hipótese: o chevron só aparece se houver subpastas | Chevron sempre após o último segmento | W f1; A f1 |
| D10 | Geometria: grupo 26 px de altura (folga 4 px em cima/baixo), rótulo com ≈ 10 px de folga, chevron 25 px | Caixa 28 px com margem 2 px, 8 px à esquerda e 20 px à direita (chevron 16 px dentro do padding) | W f60; A f88 |
| D11 | — | A barra **retém os segmentos à frente** ao subir ("pedro > Downloads >" após clicar "home"/"pedro", f57–f84). **Windows NÃO MEDIDO** (nenhum clique em rótulo) | A f57–f84 |
| = | Hover liga e desliga em ≤ 1 quadro, sem fade | idem — **sem diferença** | W f50, f291; A f23, f174 |
| = | Nenhum tooltip nos segmentos | nenhum tooltip no vídeo — **sem diferença medida** | W f1–f350 |

## 5. O que o código fazia (antes)
`Fm::PathBar` (libfm-qt, pinado `4294f29`, via overlay) = `QScrollArea` com um `PathButton` (`QToolButton` checável) por segmento. `PathBar::mousePressEvent` abre o editor (`PathEdit`) no **press** em qualquer ponto que não seja um botão; o editor fecha em `editingFinished` (Enter ou perda de foco); **Esc não faz nada**. `pcmanfm/explorerchrome.cpp` (`explorerPolishAddress`, `BreadcrumbSeparators`) pinta o chevron sobre o preenchimento direito do botão (16 px de 20 px de padding) e o QSS `QWidget#explorerAddress:hover` clareia a barra inteira.

## 6. NÃO MEDIDO (o vídeo não permite concluir)
1. Clique no **rótulo** de um segmento (navega? quando — press ou release? o que acontece com os segmentos à frente? atualiza a lista?).
2. Clique na **área vazia** (vira campo de texto? o caminho completo vem selecionado? press ou release?), aparência do campo, comportamento de Esc/Enter/perda de foco, autocompletar.
3. **Botão direito** em segmento, chevron e área vazia (menu e itens).
4. Hover no **ícone** à esquerda, no **chevron** entre o ícone e o primeiro nome, e na **área vazia** (realce, cursor, tooltip).
5. Hover/clique no **item** do flyout, teclado (↑ ↓ Enter Esc), rolagem quando há mais de 10 itens, o que fecha o flyout (segundo clique no chevron × clique fora × Esc), item da pasta atual destacado?
6. Tema **claro**: cores de hover/pressionado/contorno e do flyout.
7. Escala exata vídeo→convidado (para converter px); tamanhos em px lógicos de fonte, raios e passo do flyout.
8. Chevron do **último** segmento em pasta **com** subpastas (hipótese D9).
9. Curvas e durações exatas das animações (flyout, rotação do chevron) — só 30 fps disponíveis.
10. Modo RTL, foco por teclado nos segmentos, tooltip do ícone.

## 7. Medições necessárias na VM (operador único da VM = outro agente; **esta análise não usou a VM**)
Gravar a 60 fps (ou capturar quadro a quadro) a barra com o ponteiro **parado** em cada alvo e com cliques lentos:
1. Hover sobre ícone, chevron-ícone, área vazia (alvo e tint da barra), cada metade de segmento — cores RGB exatas em tema escuro **e** claro.
2. Clique no rótulo (press × release), clique duplo, clique no segmento atual, clique no segmento pai (os segmentos à frente permanecem?).
3. Clique na área vazia: aparência do campo, seleção, Esc, Enter, clique fora, Tab; onde fica o cursor; se o clique é no press ou no release.
4. Botão direito em segmento / chevron / vazio.
5. Flyout: hover/seleção do item, rolagem (roda, setas), teclado (↓ abre?), segundo clique no chevron, clique fora, Esc; item da pasta atual; ordenação com acentos e números; pastas ocultas e de sistema; pasta sem subpastas (chevron presente? flyout vazio?).
6. Tamanhos em px do convidado (DPI 100 %): altura da barra, grupo, folgas, largura do chevron, tamanho do glifo, raio, passo e padding do flyout, sombra.
7. Duração exata da animação do flyout e da rotação do chevron (60 fps).

## 8. Especificação de comportamento adotada (derivada do vídeo)
Tema escuro: valores medidos; tema claro: **NÃO MEDIDO** ⇒ mesmos papéis com os tokens já medidos (`segHover`, `navPressed`) e contorno derivado de `segHover`.

1. Cada segmento = **rótulo** (folga 9 px de cada lado) + **caixa do chevron** (24 px; glifo 5×8 centrado). Ponteiro sobre o rótulo: preenche o rótulo (hover) e contorna o grupo; sobre o chevron: preenche o chevron e contorna o grupo.
2. Hover = branco 6,4 % (dark); contorno 1 px = branco 5,4 %; pressionado = branco 3,8 %; raio 4 px; altura = barra − 8 px; sem fade.
3. **Clique no chevron (soltar dentro do chevron)** abre o flyout de subpastas do segmento; **não navega**, não abre o editor. Segundo clique no chevron (flyout aberto) fecha. Item do flyout navega para a subpasta. Esc/clique fora fecham.
4. Flyout: sem ícones, alinhado à esquerda do chevron, imediatamente abaixo da barra, largura = conteúdo, ≤ 10 linhas visíveis (rola), ordem alfabética sem caixa e com números naturais, **inclui pastas ocultas**, desliza de cima para baixo (≈ 170 ms), fecha sem animação. O glifo gira 90° (≈ 70 ms) enquanto aberto.
5. Depois de fechar o flyout o hover **só reaparece quando o mouse se move**.
6. A barra **não clareia** com o ponteiro sobre segmentos/chevrons; sobre a área vazia **mantém** o realce atual (NÃO MEDIDO).
7. Cursor: seta sobre rótulos e chevrons; I-beam nas demais áreas da barra (inclusive vazia).
8. Último segmento: chevron só se a pasta tiver subpastas (hipótese D9; locais).
9. Área vazia (clique): abre o campo de texto com o caminho completo selecionado; **Esc cancela e restaura o breadcrumb**, Enter navega, perda de foco restaura (comportamento já esperado do Explorer; **não medido** no vídeo, coberto por testes).
10. Sem tooltip nos segmentos de texto.

## 9. Implementação (`pcmanfm/explorerbreadcrumb.{h,cpp}`, ligada por `explorerPolishAddress` em `explorerchrome.cpp`)
`Fm::PathBar` (libfm-qt) não foi alterado: a camada `BreadcrumbBehavior` observa os `PathButton`s do `QScrollArea` por *event filter* e pinta os estados no overlay `explorerAddressWatcher` (que já pintava os chevrons).

| Item | Estado | Onde / teste (`tests/chrome/tst_addressbar.cpp`, CTest `explorer-addressbar`) |
|---|---|---|
| D1 hover dividido rótulo/chevron + contorno do grupo | **fechado** (escuro: valores medidos; claro: derivado, NÃO MEDIDO) | `paintSegment`; `hoverFillsTheLabelHalf…Dark`, `hoverOverTheChevronFills…Dark`, `…Light` |
| D2 pressionado mais fraco que hover | **fechado** | `pressedIsWeakerThanHoverDark` |
| D3 chevron abre o flyout ao *soltar*, sem navegar nem abrir o editor | **fechado** | `chevronOpensTheFlyoutOnRelease…`, `labelClickStillNavigates…` |
| D4 flyout, **medido**: só texto, ≈ 8 px de raio, ≤ 10 linhas visíveis, alinhado ao chevron, ordem alfabética sem caixa e com `Área` junto de `A`, desliza em ≈ 170 ms, fecha sem animação, o glifo gira | **fechado** (largura ≈ conteúdo; passo 34 px lógicos) | `CrumbFlyout`; `flyoutListsTheSubfolders…`, `flyoutIsAnchoredToTheChevronBoxAndCapsAtTenRows`, `flyoutIsWideEnough…` |
| D4b flyout, **HIPÓTESE (o cursor nunca entrou no flyout; nada disto foi medido)**: gatilho de fechar (Esc, clique fora, 2º clique no chevron), hover/destaque e clique no item que navega, rolagem (1 linha = 1 notch, pixels do touchpad), ordem **numérica** natural (`2` antes de `10`), teclado (↑↓ Home End PgUp PgDn Enter Espaço), Alt+↓ no segmento abre | **fechado como hipótese** (implementado e testado, sem evidência do Windows) | `escapeClosesTheFlyout`, `clickingAFlyoutItem…`, `keysMoveByRowsAndPagesAndEnterOpens`, `altDownOnAFocusedCrumbOpensTheFlyout`, `wheelUsesPixelDeltas…` (`tst_addressbar_flyout`) |
| D4c pastas com ponto no flyout | **DESVIO / NÃO DECIDIDO** — §9.2 | `explorerbreadcrumb.cpp` (`fillFlyout`), `flyoutListsTheSubfolders…` |
| D5 glifo gira 90° (70 ms) enquanto aberto e volta (100 ms) | **fechado** | `chevronGlyphTurnsWhileTheFlyoutIsOpen` |
| D6 a barra não clareia sobre segmentos; clareia só sobre sua própria área | **fechado** (a área vazia mantém o realce antigo: NÃO MEDIDO) | propriedade `explorerBarHot`; `theBarDoesNotTint…` |
| D7 cursor: I-beam fora dos segmentos, seta sobre eles | **fechado** | `cursorIsAnIBeamOutside…` |
| D8 hover só volta depois que o mouse se mexe | **fechado** | `secondChevronClickClosesAndHoverReturnsOnlyAfterMouseMoves` |
| D9 último segmento sem chevron se a pasta não tem subpastas | **fechado como hipótese** (só locais; remotos mantêm o separador sem flyout) | `lastCrumbHasAChevronOnlyWhenTheFolderHasSubfolders` |
| D10 geometria: grupo 24 de 32 px, rótulo 9 px de folga, chevron 24 px | **fechado** (escala vídeo→convidado NÃO MEDIDA) | QSS `#explorerAddress QToolButton` |
| D11 segmentos à frente retidos ao subir | **aberto**: é comportamento do libfm; Windows NÃO MEDIDO | — |
| Clique na área vazia → campo de texto com o caminho completo selecionado; Esc cancela (sem limpar o filtro de busca); Enter navega; perda de foco restaura | **fechado como esperado do Explorer** (NÃO MEDIDO no vídeo) — `PathBar::openEditor` já fazia; Esc era o que faltava | `emptyAreaOpensTheEditor…`, `escapeCancelsEditing…`, `escapeInTheEditorLeavesTheSearchFilterAlone`, `enterNavigates…`, `losingFocusRestores…` |
| Botão direito, hover no ícone/chevron do ícone, hover/teclado no flyout, tema claro, curvas | **aberto** — §6/§7 | — |

Capturas (Xephyr privado :93, ver `docs/fidelity/address-bar-behavior/compare-*.png`: coluna esquerda = quadro do Windows, direita = nosso app no mesmo estado).

Verificação RED→GREEN (`tests/chrome/tst_addressbar.cpp`, 24 testes, `EXPLORER_ICON_SET=fluent`, offscreen): antes da implementação — 15 de 23 testes falhavam (hover, pressionado, tint, cursor, flyout, glifo, chevron do último segmento, Esc vs filtro de busca); depois — 24/24. Os 6 testes de edição que já passavam (clique na área vazia, Esc cancela, Enter navega, perda de foco) ficam como guarda de regressão; o Esc só passava porque o atalho global de janela limpava a busca e movia o foco (teste `escapeInTheEditorLeavesTheSearchFilterAlone` estava vermelho). CTest serial -j2 sem pesado nos dois builds: `clean` 57/57, `fluent` 39/39 (o `fluent` base tinha 38).

### 9.1 Revisão independente (fase 8, p8-fix-addr): E/S fora da thread da GUI, acessibilidade, teclado
Achados da revisão, verificados no HEAD `b11f64d` e corrigidos em `explorerbreadcrumb.{h,cpp}` (testes: `tests/chrome/tst_addressbar_flyout.cpp`, CTest `explorer-addressbar-flyout`; `tst_addressbar` continua passando).

| Achado | Estado | Como / teste |
|---|---|---|
| `entryList` + `std::sort` + `horizontalAdvance` de todos os nomes na thread da GUI (travava com dezenas de milhares de subpastas) | **fechado** | `CrumbIO::scan` roda numa thread própria por pedido (até 8 ao mesmo tempo, o resto espera em fila; threads soltas, para um `opendir` preso em montagem pendurada não segurar a saída); a GUI só instala o resultado. A chave de ordenação é calculada **uma vez por nome** (`foldKey`: NFD, sem marcas, caixa dobrada); `compareKeys` compara as chaves (ordem natural escrita à mão, sem ICU). Largura do flyout medida só nos 48 nomes mais longos por nº de caracteres. Pintura só das linhas visíveis. `twentyThousandFoldersNeverFreezeTheGui`, `scanSortsTwentyThousandFoldersQuickly` |
| `hasSubfolder` com `QDirIterator` lendo o diretório inteiro, síncrono, e `stat()` a cada layout | **fechado** | sonda assíncrona (`requestProbe`, `scan(probeOnly)` para no 1º subdiretório visível), resposta guardada por (caminho, mtime) e revalidada no máximo a cada 3 s; até a resposta chegar o último segmento fica **sem chevron** |
| `isNative()` verdadeiro para FUSE/gvfs/sshfs/nfs (trava em montagem pendurada) | **fechado** | `isRemoteMount` lê `/proc/self/mountinfo` (ponto de montagem mais longo decide; `fuse*` exceto `fuseblk`, nfs, cifs, 9p, autofs…; caminho com `/gvfs/` basta). Lido numa thread ao criar o comportamento e a cada 10 s num worker; **a GUI nunca lê `/proc` nem toca a pasta**. Remoto: separador sem flyout e sem sonda. `remoteMountsAreRecognisedFromTheMountTable`, `gvfsLikePathsAreRemote…` |
| Montagem travada atrás de um link (o texto do caminho não acusa) | **fechado** | a worker que não responde em 6 s **contados desde que o scan começa** (fila não conta) é abandonada: o pedido recebe "A pasta não respondeu (tempo esgotado)" e o **lugar** fica marcado: o ponto de montagem em que ela estava (nunca "/") e os caminhos que tocava; o que estiver abaixo falha na hora, então descer 5 níveis numa montagem travada gasta **1** worker, e as demais pastas continuam sendo atendidas; **o ponto de montagem só é marcado quando a worker travou antes de a pasta abrir** (resolução do link, `stat`, `opendir`): uma pasta que abriu e demora a listar as entradas marca só o caminho dela, não a montagem inteira (um `/home` em partição própria não perde as outras pastas). Teto de **32** workers perdidas: acima dele só se atende o que a tabela de montagens prova local (e que não está num lugar marcado); o resto responde "não respondeu" na hora, sem thread nova (`theCeilingOnLostWorkersAppliesWithAMountTableToo`; sem tabela também). O link é resolvido componente a componente (antes de tocar uma montagem remota da tabela, nenhum IO). Quando a worker volta o lugar é liberado (`aSlowListingOnAMountMarksTheFolderNotTheMountAndIsClearedWhenItReturns`) e o resultado válido (pasta lenta, não travada; **nunca o parcial de um pedido cancelado**: `aCancelledScanThatComesBackLateIsNeitherShownNorCached`) aparece no flyout que ainda estiver aberto naquela pasta, entra no cache e devolve o chevron da última migalha. `aHealthyFolderIsServedWhileSeveralPlacesAreStuck`, `goingFiveLevelsDeepInAStuckMountSpendsOneWorker`, `aQueuedRequestIsNotAStuckWorker`, `aSlowButHealthyFolderShowsItsLateResult`. **Onda 17 (robustez):** a mesma pasta é lida por **uma** worker de cada vez e um ponto de montagem (que não seja "/") por no máximo **2** (`kMaxScansPerMount`): pedir de novo e de novo uma pasta morta (abrir o flyout, Esc, abrir…) ou muitas pastas de uma montagem morta não ocupa todas as vagas; os pedidos que esperam são dispensados se cancelados e respondem "não respondeu" na hora em que o lugar é marcado (`askingAgainForAHungFolderSpendsOneWorkerNotEverySlot`, `aDeadMountTakesAtMostItsShareOfTheSlots`). A worker que volta depois de a aplicação morrer entrega ao objeto-contexto da GUI (criado na GUI, nunca destruído), não a `qApp` (`aWorkerThatReturnsAfterTheApplicationIsGoneIsHarmless`; no Qt 6.8.3 contexto nulo era ignorado sem erro, a mudança é endurecimento) |
| Sem placeholder, sem cache | **fechado** | flyout abre na hora com "Carregando…" (não selecionável, `busy` para tecnologia assistiva); cache LRU por caminho com mtime (24 entradas / 200 000 nomes): a reabertura mostra a lista na hora e o worker só revalida (`unchanged`). `flyoutShowsLoadingThenTheListAndTheSecondOpenIsCached` |
| Sem teto de itens | **fechado, truncamento declarado** | o worker para em 100 000 pastas e o flyout termina com a linha "Mais pastas não listadas (limite de N)"; a rolagem é virtual (só as linhas visíveis são pintadas). `aListCutAtTheLimitSaysSo` |
| Cancelamento ao fechar/navegar | **fechado** | geração + `QFuture::cancel` (o worker confere entre entradas); navegar a barra, esconder a barra (troca de aba) ou destruí-la fecha o flyout; resposta tardia é ignorada. `closingWhileLoading…`, `navigatingWhileLoading…`, `switchingTabs…`, `closingTheWindowWhileLoadingIsSafe` |
| Diretório ilegível, symlink, nome não-UTF-8 | **fechado** | ilegível → "Não foi possível abrir a pasta"; link para pasta conta como pasta (link para arquivo/quebrado, não); a navegação usa os **bytes** do nome (`Fm::FilePath::child(raw)`), o texto mostrado usa U+FFFD. `anUnreadableFolderSaysSoInsteadOfHanging`, `scanListsFoldersLinksAndRawNames`, `aFolderWhoseNameIsNotUtf8IsOpenedByItsBytes` |
| Roda: `angleDelta().y()==0` contava como "rolar para baixo" | **fechado** | delta vertical 0 não faz nada; `pixelDelta` do touchpad move em pixels; um entalhe (120) = 1 linha. `wheelUsesPixelDeltasAndIgnoresAZeroVerticalDelta` |
| Acessibilidade | **fechado** | `QAccessible::List` (nome "Subpastas de X", `busy` enquanto carrega) com filhos virtuais `ListItem` (nome, retângulo global, `focused`/`selected`, ação `press`), evento `Focus` ao mover a linha atual, `PopupMenuStart/End`. `theFlyoutIsAListOfListItemsForAssistiveTechnology` (**sem leitor de tela real**: só a árvore de acessibilidade do Qt) |
| Teclado | **fechado como hipótese** | ↑↓ Home End PgUp PgDn movem a linha, Enter/Espaço abrem, Esc fecha; **Alt+↓** num segmento com chevron abre o flyout com a 1ª linha corrente. `keysMoveByRowsAndPagesAndEnterOpens`, `altDownOnAFocusedCrumbOpensTheFlyout` |

Medição neste ambiente (offscreen, `tst_addressbar_flyout`, 20 000 pastas): o clique no chevron retorna sem esperar a leitura e o laço de eventos não para; o limite do teste é 300 ms para o clique, 400 ms de intervalo máximo do laço e 400 ms para pintar o flyout.
Capturas no app real (Xephyr privado + Muffin): `address-bar-behavior/flyout-real-app-natural-order.png` e `flyout-real-app-20k-folders.png` (abertura, lista de 20 000, rolagem pela roda, End).

### 9.2 Pastas com ponto no flyout — **NÃO DECIDIDO** (desvio mantido)
* **Evidência (quadros `.state/p8/video/win`, f250, flyout depois de "pedro")**: a lista é `.local, .windows-mcp, Área de Trabalho, Contatos, Documentos, Downloads, Favorites, Imagens, Jogos Salvos, Links, …`. Ou seja, as pastas **com ponto aparecem**, e **`AppData` (que todo perfil tem e que no Windows é oculta pelo ATRIBUTO) não aparece** entre `.windows-mcp` e `Área de Trabalho`, onde a ordem a colocaria. Inferência (não medida diretamente: a opção "Mostrar itens ocultos" da VM não foi registrada): o flyout do Windows respeita o atributo *oculto*, e no Windows o ponto no nome **não** é oculto.
* **O que isso não decide**: no Linux o equivalente de "oculto" é o ponto (e `.hidden`), então a regra do Windows ("lista o que não tem o atributo") mapeada para o Linux dá "não lista pastas com ponto", e a regra literal da medição ("lista pastas com ponto") dá o oposto. Sem quadro com "Mostrar ocultos" ligado/desligado, nenhum dos dois mapeamentos é suportado pela evidência.
* **Implementação mantida**: pastas com ponto só entram quando **"mostrar ocultos"** está ligado (`showHidden()`); a especificação §8.4 ("inclui ocultas") e a medição literal divergem disso. É um **desvio declarado**, não fidelidade. Para decidir: gravar o flyout com a VM em "Mostrar ocultos" desligado/ligado e uma pasta com atributo oculto e outra com ponto sem atributo.

## Início da barra (onda 23)
O primeiro crumb das páginas Início e Este Computador (ícone, chevron próprio, nome), o flyout de locais, o campo de edição e as medidas da VM estão em `address-bar-start.md`.
