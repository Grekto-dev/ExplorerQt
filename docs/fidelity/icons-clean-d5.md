# Ícones clean room — família F5, segunda leva (agente p7-d5)

Controles da janela, busca, caixas de seleção, cabeçalho, barra de status, abas e navegação, desenhados à mão (SVG
escrito por nós) e medidos contra os recortes da **segunda passada** de referências (`.state/p7/ref/inventory.pass2.json`,
fora do Git; tudo a 100 %: 1 px lógico = 1 px físico). Nenhum traçado automático: as capturas só servem para **medir**
(caixa de tinta, cores, espessuras) e **comparar**. Uma busca por padrões (`tune`, coordenada a coordenada, minimiza o MAE
entre o desenho renderizado e o recorte) ajustou **parâmetros** (raio, espessura, extremos, cinza) de formas escritas
por nós — não gera caminhos a partir de pixels.

## Entregas

- `icons/clean/svg/` — 15 SVG próprios (todos `viewBox 0 0 16 16`, exceto as caixas, `0 0 13 13` = tamanho nativo do controle):
  `minimize maximize restore close search search-clear check view-details view-large-icons` (nomes já existentes
  no mapeamento; `minimize/maximize/restore/close` têm os aliases `window-*`) e **novos nomes**:
  `checkbox-unchecked checkbox-checked header-sort-asc header-sort-desc tree-expand pin-nav`.
- `icons/clean/fragments/d5.mapping.json`, `d5.provenance.json` (gerados por `tools/icons/drivers/d5_fragments.py`; o
  coordenador mescla; este ramo **não** editou `mapping.json`/`provenance.json`). `notes` é string JSON.
- `tools/icons/drivers/d5_compare.py` (medição; saída em `.state/p7/out/d5/`: `d5_results.json`, `d5_navpane16.json`,
  `sheets/`), `d5_fragments.py`, `tests/icons/test_clean_d5.py` (não depende das capturas).
- Monocromáticos usam `currentColor` (sem `.dark.svg`: o construtor só usa `.dark` em `colored:true`); as caixas são
  `colored:true`: o desenho adota as mesmas cores de núcleo nos dois temas.

## Método e como ler as métricas

Para cada caso × tema a 100 %, o driver distingue três resultados:

- **`exact`**: comparação pixel a pixel, sem busca, com superamostragem 8× e média por área. Nos glifos D5, `ox,oy`
  são a **origem assumida no recorte**; nos glifos D4, o driver **centra a célula SVG na caixa de tinta da referência**.
  O JSON registra a escolha em `origin_method`. MAE mede diferença média por canal (0–255), SSIM usa janela 7×7 sobre
  luma e IoU usa máscaras com |Δ| > 32. A margem de fundo do recorte tende a elevar o SSIM.
- **`best`**: escolhe o menor MAE entre deslocamentos de ±1,5 px em passos de 0,25 px a partir dessa origem. O vetor
  `shift_px` é o ajuste encontrado no próprio recorte, não uma medição da posição do glifo no controle.
- **`aligned`**: `tools/icons/compare.py` alinha e redimensiona as caixas de tinta (Lanczos). Compara forma e cor, não
  posicionamento; a razão de largura × altura da tinta é calculada antes de redimensionar. O limiar e a reamostragem
  afetam fortemente bordas finas (ex.: SSIM alinhado da lupa clara ≈ 0,52).

Nenhum desses resultados verifica a posição absoluta no controle. Os parâmetros D5 foram ajustados nos mesmos
recortes usados para pontuar, e os SVGs D4 são comparados sem alterar o desenho para esta rodada. Isso mede o ajuste
aos recortes, não generalização para outros estados, tamanhos ou capturas.

## Resultados (100 %)

**Tabela histórica — arte de `e9c396d0650c137ce2e2f4d8057aa8939625858b`.** Ícone, tema (`l` claro / `d` escuro),
recorte, MAE / SSIM / IoU de `exact` (origem assumida), deslocamento de `best` (px) e métricas de `aligned`
(SSIM / IoU / ΔE / razão de tinta, SVG÷ref).

| ícone | t | recorte | MAE | SSIM | IoU | shift | SSIM al. | IoU al. | ΔE | razão |
|---|---|---|---|---|---|---|---|---|---|---|
| minimize | l | minimizar/glyph | 0.00 | 1.000 | 1.00 | 0,0 | 1.000 | 1.00 | 0.0 | 1.00x1.00 |
| minimize | d | minimizar/glyph | 0.00 | 1.000 | 1.00 | 0,0 | 1.000 | 1.00 | 0.0 | 1.00x1.00 |
| maximize | l | maximizar/glyph | 0.59 | 0.996 | 0.97 | 0,0 | 0.971 | 0.89 | 2.1 | 1.00x1.00 |
| maximize | d | maximizar/glyph | 0.63 | 0.995 | 0.97 | 0,0 | 0.964 | 0.75 | 2.9 | 1.00x1.00 |
| restore | l | restaurar/glyph | 1.98 | 0.985 | 0.90 | 0,0 | 0.972 | 0.70 | 3.8 | 1.00x1.00 |
| restore | d | restaurar/glyph | 2.18 | 0.985 | 0.90 | 0,0 | 0.971 | 0.66 | 4.9 | 1.00x1.00 |
| close | l | fechar/glyph | 0.41 | 1.000 | 1.00 | 0,0 | 0.995 | 1.00 | 4.8 | 1.05x1.05 |
| close | d | fechar/glyph | 0.45 | 1.000 | 1.00 | 0,0 | 0.995 | 1.00 | 4.2 | 1.05x1.05 |
| search | l | lupa | 0.85 | 0.997 | 0.95 | 0,0 | 0.517 | 0.58 | 3.3 | 0.98x0.98 |
| search | d | lupa | 3.34 | 0.969 | 1.00 | 0,0 | 0.752 | 0.63 | 2.4 | 0.90x0.90 |
| search-clear | l | limpar | 0.27 | 1.000 | 1.00 | 0,0 | 0.966 | 0.60 | 2.1 | 0.94x0.94 |
| search-clear | d | limpar | 4.65 | 0.936 | 0.69 | 0,0 | 0.941 | 0.87 | 3.0 | 0.94x0.94 |
| checkbox-unchecked | l | checkbox/cabecalho | 0.31 | 0.999 | 1.00 | 0,0 | 0.964 | 1.00 | 3.4 | 1.00x1.00 |
| checkbox-unchecked | d | checkbox/cabecalho | 0.25 | 1.000 | 1.00 | 0,0 | 0.968 | 1.00 | 0.8 | 1.00x1.00 |
| checkbox-checked | l | cabecalho | 0.26 | 0.999 | 0.99 | 0,0 | 0.994 | 0.99 | 0.6 | 1.00x1.00 |
| checkbox-checked | l | detalhes (linha) | 0.30 | 0.999 | 1.00 | 0,0 | 0.994 | 1.00 | 0.6 | 1.00x1.00 |
| checkbox-checked | d | cabecalho | 0.20 | 0.999 | 1.00 | 0,0 | 0.992 | 1.00 | 0.2 | 1.00x1.00 |
| checkbox-checked | d | detalhes (linha) | 0.22 | 0.997 | 1.00 | 0,0 | 0.985 | 1.00 | 0.2 | 1.00x1.00 |
| header-sort-asc | l | header/sort-up | 1.45 | 0.988 | 0.93 | 0,0 | 0.766 | 0.65 | 3.4 | 1.00x0.85 |
| header-sort-asc | d | header/sort-up | 1.22 | 0.987 | 0.93 | 0,0 | 0.761 | 0.65 | 2.6 | 1.00x0.85 |
| header-sort-desc | l | header/sort-down | 1.53 | 0.964 | 1.00 | 0,0 | 0.928 | 0.67 | 9.8 | 0.86x0.88 |
| header-sort-desc | d | header/sort-down | 1.38 | 0.964 | 1.00 | 0,0 | 0.915 | 0.79 | 8.9 | 0.86x0.88 |
| view-details | l | statusbar/detalhes | 0.01 | 1.000 | 1.00 | 0,0 | 0.986 | 1.00 | 5.7 | 1.00x1.00 |
| view-large-icons | l | statusbar/icones-grandes | 0.11 | 1.000 | 1.00 | 0,0 | 0.957 | 1.00 | 5.4 | 1.00x1.00 |
| tree-expand | l | navpane/onedrive/chevron | 0.23 | 0.999 | 0.96 | 0,0 | 0.953 | 0.92 | 5.4 | 1.10x1.00 |
| tree-expand | d | navpane/onedrive/chevron | 1.04 | 0.988 | 1.00 | 0,0 | 0.939 | 0.93 | 8.0 | 0.92x1.00 |
| pin-nav | l | navpane/documentos/alfinete | 1.26 | 0.975 | 0.91 | 0,0 | 0.958 | 0.86 | 1.7 | 1.07x1.07 |
| pin-nav | d | navpane/documentos/alfinete | 2.03 | 0.971 | 0.92 | 0,0 | 0.962 | 0.86 | 2.2 | 1.00x1.00 |

`restore`: a diferença mais visível é um pixel do canto superior direito do quadrado de trás (não reproduzido).
`search`/`search-clear`: o ajuste sugere traço aparente mais espesso no escuro (1,03 e 1,16 px contra 0,77 e 0,8 px
no claro). O SVG único usa a espessura do claro; os MAEs dos recortes escuros são 3,34 e 4,65, respectivamente.

### Glifos da d4 contra a nova referência 100 % (sem sobrescrever)

**Tabela histórica — arte de `e9c396d0650c137ce2e2f4d8057aa8939625858b`.** MAE / SSIM / IoU de `exact` após centrar a
célula na caixa de tinta; `shift` de `best`. `collapse` não aparece nesta tabela: o SVG, o mapeamento e a proveniência
integrados são da D4, não da versão D5 descartada.

| glifo d4 | t | MAE | SSIM | IoU | shift | decisão |
|---|---|---|---|---|---|---|
| tab-new | l / d | 0.34 / 1.54 | 0.997 / 0.987 | 1.00 / 1.00 | 0 | Traço do SVG: 0,75 px; ajuste ao recorte: 0,74 claro / 0,85 escuro |
| tab-close | l / d | 2.93 / 6.38 | 0.971 / 0.897 | 0.54 / 0.85 | 0 / (0, 0.25) | **ajuste sugerido** (não aplicado, arquivo da d4): traço 0,86 e meia-extensão 3,96 (d4: 0,75 e 4,1) leva o claro a MAE 0,16; no escuro o Windows usa ~1,19 |
| expand | l / d | 2.58 / 4.90 | 0.905 / 0.881 | 0.58 / 0.84 | (+0.25, 0) / (−0.25, 0) | Arte anterior à revisão D4; `tree-expand` é uma variante distinta, na tabela D5 acima |
| pin | l / d | 3.99 / 5.37 | 0.794 / 0.809 | 0.76 / 0.76 | (−0.5, 0.25) | **variante nova `pin-nav`** (tachinha a 45° com flange e agulha): MAE 1,26 / 2,03 |
| sort-asc | l | 7.24 | 0.811 | 0.53 | (−0.5, 0) | **variante nova `header-sort-asc`** (8×5; d4 usa 7×4,7) |
| sort-desc | l | 6.59 | 0.796 | 0.39 | (0, −0.5) | **variante nova `header-sort-desc`**: no Explorer asc e desc **não** são espelhos (asc 8×5, desc 7×4); d4 espelhou |

`chevron-right/down`, `back/forward/up/refresh`, `panel-details`: **não** reconferidos (sem nova referência no meu escopo).

**Arte integrada de `c9e095ea7c91823be2e18a35c04261b1e0fbff0a`.** Repetição com os mesmos recortes, fundos, tintas e
limiares. `expand`: no claro, o MAE sem busca sobe de 2,58 para 4,565, mas cai de 2,22 para 0,954 após busca. No escuro,
cai de 4,90 para 1,368 sem busca. Isso não estabelece posição no controle. `collapse` continua da D4.

| ícone | t | `exact` MAE / SSIM / IoU | `best` MAE / SSIM / IoU | `shift_px` | `aligned` SSIM / IoU / MAE / ΔE / razão |
|---|---|---|---|---|---|
| expand | l | 4.565 / 0.8663 / 0.6154 | 0.954 / 0.9895 / 0.9600 | (+0.50, 0) | 0.93693 / 0.83333 / 4.4188 / 6.397 / 1.20×1.00 |
| expand | d | 1.368 / 0.9930 / 1.0000 | 1.368 / 0.9930 / 1.0000 | (0, 0) | 0.95642 / 1.00000 / 6.2308 / 10.867 / 1.00×1.06 |
| collapse | l | 0.613 / 0.9989 / 1.0000 | 0.613 / 0.9989 / 1.0000 | (0, 0) | 0.94747 / 0.96154 / 7.3538 / 7.646 / 1.00×0.92 |
| collapse | d | 1.516 / 0.9882 / 1.0000 | 1.516 / 0.9882 / 1.0000 | (0, 0) | 0.94411 / 0.96154 / 7.8385 / 4.025 / 1.00×0.92 |

## Medições (do que foi capturado, 100 %, claro/escuro)

- **Botões da janela** (glifo 10×10 px): para o estado normal, o driver adota tinta **#000000** (claro) / **#FFFFFF** (escuro).
  Minimizar = traço 10×1; maximizar = quadrado 10×10 (traço 1,06 com borda externa no pixel, raio 0,9 no eixo do
  traço); restaurar = quadrado da frente 8×8 + o de trás 8×8 deslocado (+2,−2), recortado por um vão de ~0,94 px;
  fechar = diagonais de canto a canto, traço 1,0 (cobertura de pico 0,9: pixels (22,22,24)). Botão inteiro: 45 px de
  largura no recorte (altura 28–34 conforme o recorte; a ponta do cursor aparece em `extra.cursor_in_crop`).
  Fundo dos botões (do tema do app, **não** do glifo): normal sobre mica (224,212,237) claro / (0,13,22) escuro;
  **hover** claro (215,204,228) ≈ preto 4 %, escuro (15,27,36) ≈ branco 6 %; **pressionado** claro (219,207,231) ≈ preto 2 %,
  escuro (11,23,32) ≈ branco 4,3 %. **Fechar em hover**: fundo **#C42B1C** nos dois temas; o pico RGB composto do glifo
  é (250,238,237), não a tinta isolada. Para pressionado, ver tabela abaixo. Nos nomes do claro `-max-`/`-norm-` estão
  trocados; vale `extra.mode`. Hover de "maximizar" abre o flyout de Snap Layouts (fora do recorte).
- **Busca**: lupa 12×12 (círculo r 3,76 + cabo 45°); para o estado normal o ajuste adota #2A2A2A claro (traço 0,77)
  e #FBFBFB escuro (1,03). `×` de limpar 9×9: no estado `foco-texto`, o ajuste adota #585858 claro (0,8) / #C9C9C9
  escuro (1,16). Esses valores são entradas de renderização ajustadas, não amostras puras da tinta. Os recortes abaixo
  mostram que a composição do glifo também muda. O sublinhado de foco não foi medido.
- **Caixa de seleção** (13×13): desmarcada com borda **#626262**, 1 px, raio 2,53 no eixo e miolo **#F3F3F3**;
  marcada com preenchimento **#005FB8**, raio 3,03 e marca branca (3,3;6,68)→(5,51;8,83)→(9,88;4,5), traço 0,71.
  Nos recortes de cabeçalho, para cada estado normal (marcada/desmarcada), comparar claro × escuro ou normal × hover
  no mesmo tema deu diferença máxima 0 por canal **só no núcleo central 9×9** (`x,y=6…14` no recorte 21×21).
  Os cantos/bordas do controle de 13×13 variam com o fundo. Na linha em Detalhes, hover sobre a caixa muda inclusive
  o miolo (desmarcada: #F3F3F3→#EAEAEA, comparado a hover na linha; marcada: #005FB8→#196EBF).
- **Cabeçalho**: chevron de ordenação **crescente 8×5** (ajuste: meio-vão 3,69, altura 3,68, traço 0,71, ponta reta) e
  **decrescente 7×4** (meio-vão 2,58, altura 2,64, traço 0,58, pontas redondas). Tinta ajustada #252525–#323232 claro,
  #C7C7C7–#D3D3D3 escuro; o par de cinzas é **inferido** (cobertura de pico) — UNMEASURED o valor exato.
- **Barra de status** (claro): Detalhes = 4 linhas 11,76×1 em passo 3 (ink 12×10); Ícones grandes = moldura 12×10 (borda 1)
  + base 12×1 a 2 px abaixo (ink 12×12); pixels de tinta **#555555**. Nos recortes escuros, o glifo é preto sobre uma
  **placa clara** (#C2C0C0 em Detalhes selecionado, #B9B7B7 em Ícones grandes normal). A causa da placa não foi
  determinada; `fill_dark` (#E0DFDF) é uma cor adotada pela D4, **não medida nesses recortes**.
- **Abas**: `+` 9,5 de traço 0,74 (claro, #1B1B1B) / 0,85 (escuro, branco); `×` meia-extensão 3,96, traço 0,86 claro / 1,19 escuro.
- **Navegação** (árvore): para o chevron recolhido (→), o driver adota **#8B8B8B** claro / **#D9D9D9** escuro;
  `tree-expand` tem traço de 1,55 px e caixa de tinta de aprox. 6×9. Para o expandido (↓, `collapse` da D4), o driver
  adota **#1B1B1B** claro / **#FFFFFF** escuro; a caixa de tinta dos recortes mede 9×6. Alfinete: **#95A0A6** nos
  dois temas, caixa de tinta de 11×11, inclinação de 45° e flange de 7 px.

### Estados: RGB observado não é tinta isolada

Picos são os pixels do glifo de maior contraste RGB com o fundo local, já compostos com ele. Cada par de valores
corresponde a claro / escuro; os UIDs podem ser localizados no inventário da segunda passada pelo ID e estado.

| ID / estado | Fundo RGB observado (l / d) | Pico RGB composto (l / d) | Tinta inferida ou adotada |
|---|---|---|---|
| `caption/fechar/glyph` / `pressed` (`extra.mode=norm`) | (198,61,48) / (175,40,26) | (250,240,239) / (248,238,237) | Tinta específica do estado não determinada; o driver usa preto/branco para `normal` |
| `search/lupa` / `foco` (e `foco-texto`) | (255,255,255) / (29,31,33) | (119,119,119) / (190,191,191) | Tinta específica do foco não determinada; #2A2A2A/#FBFBFB são ajustes para `normal` |
| `search/limpar` / `pressionado` | (249,249,249) / (38,40,41) | (138,138,138) / (153,154,155) | Tinta específica do pressionado não determinada; #585858/#C9C9C9 são ajustes para `foco-texto` |

Os picos não isolam tinta, cobertura nem opacidade; não atribuímos as diferenças observadas só ao fundo.

## Conferência dos ícones de 16 px da árvore (d1/d3, **não** redesenhados)

`d5_compare.py --navpane` compara `*@16.svg` com os recortes `navpane/*/icone` (SSIM/IoU/MAE/ΔE com as caixas de tinta
alinhadas; `d5_navpane16.json` e folhas `nav16__*`):

**Tabela histórica — arte de `e9c396d0650c137ce2e2f4d8057aa8939625858b`.**

| ícone | t | SSIM | IoU | ΔE | razão | observação |
|---|---|---|---|---|---|---|
| folder@16 (Capturas, Source, Público, Perflogs) | l / d | 0.98 / 0.99 | 0.99 | 0.3 / 0.6 | 0.94×1.00 | resumo histórico; Perflogs só no escuro |
| optical-drive@16 | d | 0.98 | 0.90 | 1.1 | 0.98×1.00 | bate; claro 0.71 (IoU 0.77) |
| computer@16 | d | 0.96 | 1.00 | 5.6 | 1.00×1.00 | bate no escuro; recorte claro mostra a unidade C: (ignorado) |
| pictures@16 / videos@16 | l,d | 0.92 / 0.91–0.92 | 0.92–1.0 | 2.5–4.8 | 1.00 | bate |
| network@16 | d | 0.88 | 0.98 | 4.8 | 1.00 | bate; claro NÃO comparável (recorte mostra a rede **desconectada**, cruz vermelha) |
| desktop@16 | l,d | 0.88 / 0.87 | 0.98 / 1.0 | 0.0–0.7 | 0.94×1.00 | ink 1 px mais estreito |
| music@16 | l,d | 0.82 / 0.86 | 0.93 / 0.98 | 6.4 / 3.7 | 0.94×1.00 | ink 1 px mais estreito, ΔE 6,4 no claro |
| documents@16 | l,d | 0.79 / 0.84 | 0.91 / 1.0 | 3.2 / 4.1 | 1.00 | forma/sombreado diferentes (MAE ~10) |
| home@16 | l,d | 0.75 / 0.83 | 0.84 / 0.83 | 1.0 / **10.5** | 1.06×0.98 | ink 1 px mais largo; ΔE alto no escuro |
| **downloads@16** | l,d | 0.72 / 0.73 | **0.69** | 1.7 / 2.7 | 1.00×0.97 | **divergência** de forma (IoU 0,69) |
| **drive-system@16** | d | **−0.11** | 0.54 | **36** | 0.93×**0.58** | **divergência grande**: o ref (15×12, com o logotipo do SO, `trademark_omitted`) é uma unidade bem mais alta; o nosso ink é 14×7 |

`drive@16` (d3) não pôde ser conferido: o recorte `filho-data-z` mostra uma **pasta** (não uma unidade); não há recorte 16 px de
unidade de dados. No claro, a passada 2 também não tem recorte válido para Este Computador, C: expandida e Perflogs;
o driver anuncia esses três casos como `UNMEASURED`. Rede desconectada (claro) e C: com logotipo (escuro) são comparações
diagnósticas anotadas, não equivalência da arte.

**`downloads@16` na arte integrada de `c9e095ea7c91823be2e18a35c04261b1e0fbff0a`.** Mesmos recortes e método
`aligned`: o IoU sobe de 0,68889 para 0,97222 nos dois temas; a razão de tinta passa de 1,00×0,9688 para 1,00×1,00.

| ícone | t | SSIM | IoU | MAE | ΔE | razão |
|---|---|---|---|---|---|---|
| downloads@16 | l | 0.95322 | 0.97222 | 4.2854 | 1.150 | 1.00×1.00 |
| downloads@16 | d | 0.93633 | 0.97222 | 4.4521 | 1.351 | 1.00×1.00 |

## Limitações / o que ficou UNMEASURED

- Só 100 % (200/300 % não capturados, ver `PROVENANCE.pass2.md`): espessuras de 0,58–1,55 px vêm de recortes de 1 px de
  largura; a posição absoluta do glifo dentro da célula de 16 é **escolha de desenho** (centrado; teste exige ±0,7 px).
- Alguns glifos aparecem mais espessos no escuro (`search-clear`, `tab-close`, chevron); não medimos a causa.
  O SVG com `currentColor` mantém a espessura do claro. Os cinzas ajustados não são amostras puras de tinta.
- Estados hover/pressionado/foco: a amostragem acima descreve os recortes, não mede tinta independente por estado.
- `view-details`/`view-large-icons` escuro: placa clara com glifo preto; causa e tinta `#E0DFDF` não medidas.
- Caixa de seleção de "Ícones grandes": recortes cortados pelo ladrilho (`margin_clipped`), usei só a geometria 13×13 do Detalhes.
- `check` isolado (marca de menu) não tem recorte próprio: derivado da marca da caixa; a marca de menu (F6) é da d6.
- Não desenhados (só aparecem em recortes de **menu**, F6): `panel-nav`, `panel-preview`, `properties`. `file-lnk-overlay`
  (d2) **não** foi refeito: a passada 2 só mostra o overlay dentro do ícone do atalho (azul sobre quadro claro ≈ 8×8 em 16 px,
  canto inferior esquerdo), sem arte isolada; estrutura confere visualmente, escala/posição UNMEASURED.
- `tab/icone` (ícone da aba 16 px) é a pasta (d1), não redesenhado.

## Verificação da revisão D5

- O driver falha para filtro desconhecido, inventário vazio ou caso esperado sem medição válida, mesmo que outro caso
  tenha funcionado; não grava JSON nem folhas da rodada incompleta. Use `--out` novo para não misturar rodadas. O `--only`
  aceita os nomes com `@16` no modo `--navpane`. Os JSONs incluem `ref_uid` e `ref_sha256`; nas folhas, o nome do ícone
  mais o UID codificado distinguem recortes da linha, do cabeçalho e as diferentes pastas que usam `folder@16`.
- RED: as 14 regressões de CLI falharam na base. GREEN: **23/23** testes D5 e **188/188** na suíte Python de ícones.
- Capturas reais, em saídas vazias: **40 medições / 80 folhas** de glifos (8 do checkbox marcado) e **27 medições /
  27 folhas** no painel de navegação (7 de `folder@16`). Com `--no-sheets`, ambas as contagens de JSON se mantêm e
  não é criado `sheets/`. `cleanroom_check.py --require-refs --ref-dir <referências>` na cópia em scratch:
  **284 SVGs, 0 problemas**.
- Sugestões de aliases (sem colisão com a d4): `expand`→usar `tree-expand` na árvore; `pin`→`pin-nav` nos itens fixos do painel
  de navegação; `sort-asc/sort-desc`→`header-sort-asc/desc` no cabeçalho do detalhe.

## Contraste da seta de ordenação (medição do coordenador sobre a saída de `d5_sort_contrast.py`)

Medido a 1× (recortes P2 `header/sort-up|sort-down`, claro e escuro, contra o fundo do cabeçalho) com o rasterizador do
Qt 6.8.3 (`QIcon → pixmap`, mesmo caminho do app) para o SVG. Gate do app: ≥ 3 px conectados com razão ≥ 3:1 e extensão ≥
metade da tinta. Os números vêm de `.state/p7/out/d5/d5_sort_contrast.json` (fora do Git); reproduzir com
`/usr/bin/python3 tools/icons/drivers/d5_sort_contrast.py`.

| Seta | Tema | Pico na REFERÊNCIA | Grupo conectado ≥ 3:1 (ref) | Pico no nosso SVG (Qt) | Grupo conectado (nosso) | Passa o gate? |
|---|---|---|---|---|---|---|
| crescente | claro | 7,01 | 7 px | 3,95 | 6 px | ref sim / nosso sim |
| crescente | escuro | 7,66 | 8 px | 5,03 | 8 px | ref sim / nosso sim |
| decrescente | claro | 3,69 | 3 px | 3,41 | 2 px | **ref não** / nosso não |
| decrescente | escuro | 4,70 | 3 px | 4,58 | 3 px | **ref não** / nosso não |

Leitura: a seta decrescente do próprio Explorer, medida na captura da VM, já não passa o gate do projeto (pico 3,69:1 no claro,
3 px conectados). O nosso desenho, com traço 0,58, fica 0,28 abaixo no claro e praticamente igual no escuro. A baixa
legibilidade a 1× é portanto **fiel à referência**, e não um erro de desenho. As variantes de traço (0,65 a 1,0) aumentam o MAE
contra a referência no claro (rsvg 8×: 0,58 → 2,3; 0,75 → 4,8; 1,0 → 8,5; rasterizador do Qt: 4,3 → 7,4 → 12,0), enquanto o
SSIM do Qt fica praticamente igual até 0,75 (0,895 a 0,897) e só cai a partir de 0,9 (0,865; 1,0: 0,839); engrossar não
melhora a similaridade medida. A recomendação é **manter 0,58** e tratar o `QEXPECT_FAIL` do teste do app como limite herdado da referência (a 1,5× e 2×
passa). Ressalvas: a cor da tinta do Windows não é observável (cinza ajustado de d5); o tamanho medido na referência é 7×4 e o
raster do app dá 8×4 (meio pixel de diferença de posição, `x-0,5` dá 7×4 mas com contraste menor); a medição usa os mesmos
recortes em que o traço foi ajustado.
