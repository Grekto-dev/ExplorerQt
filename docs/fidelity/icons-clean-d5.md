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
  `colored:true` com hex medidos, iguais nos dois temas.

## Método e como ler as métricas

Para cada ícone × tema o driver compara com o recorte 100 % de duas formas:

- **exact**: o SVG é rasterizado (supersampling 8×, média por área) na posição exata do recorte (origem do SVG em `ox,oy`
  do spec) e comparado pixel a pixel: MAE (0–255 por canal, média), SSIM (`compare.ssim`, janela 7×7 sobre luma) e IoU das
  máscaras de tinta (|Δ| > 32). O recorte tem 4 px de margem e ~17–21 px de lado, por isso o SSIM é puxado para 1 pelo
  fundo: **o MAE e o IoU dizem mais**. Também busca ±1,5 px (`best`, passo 0,25) para ver se o posicionamento estaria melhor.
- **aligned**: `tools/icons/compare.py` (caixas de tinta alinhadas + Lanczos). Em glifos de 4–10 px o Lanczos e o limiar
  de 32/255 enrugam as bordas finas e o SSIM cai bastante (ex. lupa 0,52): é artefato conhecido da ferramenta nesse
  tamanho; vale pela **razão de tamanho da tinta** (`razão`) e ΔE do núcleo.

**Ressalva de honestidade**: os parâmetros foram ajustados nos mesmos recortes usados na comparação (sem conjunto de
validação separado); logo as métricas medem a *capacidade de a forma desenhada reproduzir o recorte*, não generalização.
Para os glifos da d4 (`collapse`, `tab-new/close`, `expand`, `pin`, `sort-*`) **não há ajuste**: são a medição independente.

## Resultados (100 %)

Tabela: ícone, tema (l/d), recorte, **exact** MAE / SSIM / IoU, deslocamento ótimo (px), **aligned** SSIM / IoU / ΔE / razão
de tinta w×h (SVG÷ref).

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

`restore`: o IoU 0,90 vem de um pixel do canto superior direito do quadrado de trás (não reproduzido); os demais erros são
< 1 nível de cinza médio. `search`/`search-clear` escuro: o Windows engrossa traço claro sobre escuro (ajuste: 1,03 e 1,16
px contra 0,77 e 0,8 no claro) e o SVG único com `currentColor` usa a espessura do claro; é a divergência medida (MAE 3,3 e 4,7).

### Glifos da d4 contra a nova referência 100 % (sem sobrescrever)

`collapse` é compartilhado: o SVG, o mapeamento e a proveniência são da D4. O driver compara
o SVG integrado; as métricas da versão D5 descartada não se aplicam a ele.

| glifo d4 | t | MAE | SSIM | IoU | shift | decisão |
|---|---|---|---|---|---|---|
| collapse | l / d | 0.61 / 1.52 | 0.999 / 0.988 | 1.00 / 1.00 | 0 | SVG D4 integrado, sem ajustar parâmetros do desenho |
| tab-new | l / d | 0.34 / 1.54 | 0.997 / 0.987 | 1.00 / 1.00 | 0 | **confirmado** (traço 0,75; alvo medido 0,74 claro / 0,85 escuro; o `+` do Windows está centrado no pixel, o da d4 no cruzamento de pixels, sem custo medido) |
| tab-close | l / d | 2.93 / 6.38 | 0.971 / 0.897 | 0.54 / 0.85 | 0 / (0, 0.25) | **ajuste sugerido** (não aplicado, arquivo da d4): traço 0,86 e meia-extensão 3,96 (d4: 0,75 e 4,1) leva o claro a MAE 0,16; no escuro o Windows usa ~1,19 |
| expand | l / d | 2.58 / 4.90 | 0.905 / 0.881 | 0.58 / 0.84 | (0.25,0) | **variante nova `tree-expand`** (traço 1,55, pernas 4×4, ink 6×9; d4: 1,2 e 8,3 de altura): MAE 0,23 / 1,04 |
| pin | l / d | 3.99 / 5.37 | 0.794 / 0.809 | 0.76 / 0.76 | (−0.5, 0.25) | **variante nova `pin-nav`** (tachinha a 45° com flange e agulha): MAE 1,26 / 2,03 |
| sort-asc | l | 7.24 | 0.811 | 0.53 | (−0.5, 0) | **variante nova `header-sort-asc`** (8×5; d4 usa 7×4,7) |
| sort-desc | l | 6.59 | 0.796 | 0.39 | (0, −0.5) | **variante nova `header-sort-desc`**: no Explorer asc e desc **não** são espelhos (asc 8×5, desc 7×4); d4 espelhou |

`chevron-right/down`, `back/forward/up/refresh`, `panel-details`: **não** reconferidos (sem nova referência no meu escopo).

## Medições (do que foi capturado, 100 %, claro/escuro)

- **Botões da janela** (glifo 10×10 px, sem antialias nas retas): tinta **#000000** (claro) / **#FFFFFF** (escuro).
  Minimizar = traço 10×1; maximizar = quadrado 10×10 (traço 1,06 com borda externa no pixel, raio 0,9 no eixo do
  traço); restaurar = quadrado da frente 8×8 + o de trás 8×8 deslocado (+2,−2), recortado por um vão de ~0,94 px;
  fechar = diagonais de canto a canto, traço 1,0 (cobertura de pico 0,9: pixels (22,22,24)). Botão inteiro: 45 px de
  largura no recorte (altura 28–34 conforme o recorte; a ponta do cursor aparece em `extra.cursor_in_crop`).
  Fundo dos botões (do tema do app, **não** do glifo): normal sobre mica (224,212,237) claro / (0,13,22) escuro;
  **hover** claro (215,204,228) ≈ preto 4 %, escuro (15,27,36) ≈ branco 6 %; **pressionado** claro (219,207,231) ≈ preto 2 %,
  escuro (11,23,32) ≈ branco 4,3 %. **Fechar**: hover **#C42B1C** (196,43,28) nos dois temas, glifo (250,238,237);
  pressionado **#C63D30** claro / **#AF281A** escuro, glifo (248,238,237). Nos nomes de arquivo do claro `-max-`/`-norm-` estão
  trocados; usei `extra.mode`. Hover de "maximizar" abre o flyout de Snap Layouts (fora do recorte).
- **Busca**: lupa 12×12 (círculo r 3,76 + cabo 45°), ajuste: #2A2A2A claro (traço 0,77) / #FBFBFB escuro (1,03).
  `×` de limpar 9×9: #585858 claro (0,8) / #C9C9C9 escuro (1,16). Hover/pressionado/foco só mudam o fundo e o sublinhado de
  destaque do campo (não desenhados; UNMEASURED o sublinhado).
- **Caixa de seleção** (13×13, **idêntica nos dois temas**: a lista do Explorer usa a caixa clara): desmarcada borda **#626262**,
  1 px, raio 2,53 no eixo (borda), miolo **#F3F3F3**; marcada preenchida **#005FB8**, raio 3,03, marca branca
  (3,3;6,68)→(5,51;8,83)→(9,88;4,5), traço 0,71. Hover (`hover-caixa`/`hover-linha`/`-item`) muda só o fundo da linha
  (#E5F3FF / #CCE8FF selecionada, #D9EBF9 no cabeçalho claro; #4D4D4D / #505050 / #434343 escuro): os pixels da caixa são
  idênticos (diferença máx. 0 medida em cabeçalho marcado/desmarcado). Contraste de #005FB8 sobre #202020 é 2,4:1 (valor medido do
  Windows; o teste só exige 3:1 contra branco).
- **Cabeçalho**: chevron de ordenação **crescente 8×5** (ajuste: meio-vão 3,69, altura 3,68, traço 0,71, ponta reta) e
  **decrescente 7×4** (meio-vão 2,58, altura 2,64, traço 0,58, pontas redondas). Tinta ajustada #252525–#323232 claro,
  #C7C7C7–#D3D3D3 escuro; o par de cinzas é **inferido** (cobertura de pico) — UNMEASURED o valor exato.
- **Barra de status** (claro): Detalhes = 4 linhas 11,76×1 em passo 3 (ink 12×10); Ícones grandes = moldura 12×10 (borda 1)
  + base 12×1 a 2 px abaixo (ink 12×12); tinta **#555555**. No escuro a captura mostra uma **placa clara (#C2C0C0/#B9B9B9)
  com o glifo preto** — artefato do renderizador, mesma forma; `fill_dark` (#E0DFDF) é a tinta escura da d4, **UNMEASURED aqui**.
- **Abas**: `+` 9,5 de traço 0,74 (claro, #1B1B1B) / 0,85 (escuro, branco); `×` meia-extensão 3,96, traço 0,86 claro / 1,19 escuro.
- **Navegação** (árvore): chevron recolhido (→) tinta **#8B8B8B** claro / **#D9D9D9** escuro, traço 1,55, ink 6×9;
  expandido (↓) **#1B1B1B** claro / **#FFFFFF** escuro (mais escuro que o recolhido), traço 1,55, ink 9×6. Alfinete: **#95A0A6** nos
  dois temas, ink 11×11 a 45°, flange 7 px.

## Conferência dos ícones de 16 px da árvore (d1/d3, **não** redesenhados)

`d5_compare.py --navpane` compara `*@16.svg` com os recortes `navpane/*/icone` (SSIM/IoU/MAE/ΔE com as caixas de tinta
alinhadas; `d5_navpane16.json` e folhas `nav16__*`):

| ícone | t | SSIM | IoU | ΔE | razão | observação |
|---|---|---|---|---|---|---|
| folder@16 (Capturas, Source, Público, Perflogs) | l / d | 0.98 / 0.99 | 0.99 | 0.3 / 0.6 | 0.94×1.00 | bate (1 px mais estreito) |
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
unidade de dados. Revisão sugerida à d3: altura da unidade @16 (7 px contra 11–12 medidos) e `downloads@16`.

## Limitações / o que ficou UNMEASURED

- Só 100 % (200/300 % não capturados, ver `PROVENANCE.pass2.md`): espessuras de 0,58–1,55 px vêm de recortes de 1 px de
  largura; a posição absoluta do glifo dentro da célula de 16 é **escolha de desenho** (centrado; teste exige ±0,7 px).
- Tema escuro: Windows engrossa/acentua glifos claros (search ×, tab ×, chevron); um único SVG com `currentColor` não reproduz.
  Ficou a espessura do claro. Pares de cinza (`header-sort-*`, `search`) são **inferências** de cobertura, não amostras puras.
- Estados hover/pressionado/foco dos botões e do campo: só os fundos de **fechar** (e % de sobreposição dos demais) foram
  registrados; o app desenha os estados. Sublinhado de foco do campo de busca: não medido.
- `view-details`/`view-large-icons` escuro: placa clara com glifo preto (artefato); cor escura não medida.
- Caixa de seleção de "Ícones grandes": recortes cortados pelo ladrilho (`margin_clipped`), usei só a geometria 13×13 do Detalhes.
- `check` isolado (marca de menu) não tem recorte próprio: derivado da marca da caixa; a marca de menu (F6) é da d6.
- Não desenhados (só aparecem em recortes de **menu**, F6): `panel-nav`, `panel-preview`, `properties`. `file-lnk-overlay`
  (d2) **não** foi refeito: a passada 2 só mostra o overlay dentro do ícone do atalho (azul sobre quadro claro ≈ 8×8 em 16 px,
  canto inferior esquerdo), sem arte isolada; estrutura confere visualmente, escala/posição UNMEASURED.
- `tab/icone` (ícone da aba 16 px) é a pasta (d1), não redesenhado.

## Para o coordenador

- Na base `phase7/int` (com e sem este trabalho) já falham 7 testes de `test_clean_d1/d2` e
  `test_clean_d4::test_theme_builds` (este usa o `mapping.json` mesclado inteiro mas só copia os SVG da d4:
  `mapping 'home': missing svg/home.svg`); com os meus fragmentos mesclados a mensagem passa a citar também `search`.
  `test_clean_d5` passa na minha branch e na árvore mesclada. Não editei testes de outra família.
- Sugestões de aliases (sem colisão com a d4): `expand`→usar `tree-expand` na árvore; `pin`→`pin-nav` nos itens fixos do painel
  de navegação; `sort-asc/sort-desc`→`header-sort-asc/desc` no cabeçalho do detalhe.
