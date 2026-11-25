# Cantos arredondados da janela principal (fase 8, Onda 4)

Pedido do usuário: "também queremos que a janela tenha cantos arredondados". Este documento diz o que foi medido nas capturas
da VM (sem usar a VM), o que foi implementado, como foi verificado e **o que não foi medido ou não foi verificado**.

## 1. Diagnóstico da janela principal (antes)

| Ponto | Situação em `phase8/int` (8f70f14) |
|---|---|
| Criação | `MainWindow` (QMainWindow) com `Qt::FramelessWindowHint` (`setupExplorerChrome`), sem decoração do gerenciador de janelas (`_MOTIF_WM_HINTS` sem decoração), tipo `_NET_WM_WINDOW_TYPE_NORMAL`, sem `WM_TRANSIENT_FOR` |
| Barra de título | própria: `TitleBar` (abas + `CaptionButton` minimizar/maximizar/fechar), 38 px + divisor |
| Mover | `mousePressEvent` do `TitleBar` → `QWindow::startSystemMove()`; duplo clique → `showMaximized()/showNormal()` |
| Redimensionar | `FrameController` (filtro global): bordas de 5 px **dentro** da janela → `startSystemResize(edges)` + cursores de borda |
| Borda de 1 px | QSS `QMainWindow#MainWindow { border:1px solid @windowBorder@ }` + `setContentsMargins(1,1,1,1)` (1 px **lógico**) |
| Sombra | nenhuma (janela opaca, sem margem) |
| Snap/tiling | por conta do gerenciador de janelas; o app não sabia (cantos sempre retos hoje) |
| Cantos | quadrados (a janela inteira é o retângulo opaco) |

## 2. O que as capturas da VM mostram (medido) e o que não

Medidas em capturas já existentes (`.state/reference`, `.state/p5/props-20261121`, `.state/p5/annotated-20261119`,
`.state/p8/details-ref`); a VM não foi tocada.

| Item | Valor | Fonte / observação |
|---|---|---|
| Raio do canto, janela do Explorer flutuante (escuro, 100 %) | **8 px**: o arco da borda esquerda/topo vai de (169,128) a (177,121) | `props-20261121/props-folder-general.png` (Explorer escuro atrás de Propriedades, janela em x=169..1271, y=121..762) |
| Raio da janela de Propriedades | 8 px (já medido na fase 8, `properties-reference.md`) | mesma fonte |
| Sombra (escuro, ativa) | escurece o fundo 42 % a 1 px da borda esquerda, 30 % a 5 px, 17 % a 9 px, 9 % a 13 px, 5 % a 17 px, 2 % a 25 px (≈ 30 px de alcance); em cima é mais fraca (27 % a 2 px, 10 % a 8 px, 1,5 % a 14 px): fonte deslocada para baixo | perfis de luminância na mesma captura, fundo de papel de parede em degradê (a razão usa a coluna sem sombra 100 px adiante) |
| Borda de 1 px (claro) | `#7f93a3` (token `windowBorder` `#7f93a1`) | `explorer-desktop.png`, pixel (127,100) e linhas vizinhas |
| Janela maximizada | **cantos retos**, colada na tela, sem sombra | `p8/details-ref/full/btn-open-hover-light.png` e todas as capturas F1–F6 (maximizadas) |
| Quadro invisível de redimensionamento | `visible=[168,120,1272,762]` × `outer=[161,120,1279,769]`: 7 px à esquerda/direita/embaixo, 0 em cima | `annotated-20261119/guest-window.json` |
| **Discrepância** | a captura **clara de 30/10** (`explorer-desktop.png`, 1440×900, janela em 128..1232 × 100..742) mostra os cantos da janela do Explorer **retos**, borda 1 px `#7f93a3`, **sem sombra visível**; a captura **escura de 21/11** mostra cantos de raio 8 e sombra | Dois estados/sessões diferentes da mesma VM (build 26300.9711 nas duas? só a de 21/11 tem o build registrado). Seguimos o pedido do usuário (cantos arredondados, raio 8 = padrão do Windows 11) e a captura de 21/11; a de 30/10 fica registrada como contra-exemplo **não explicado** |
| NÃO MEDIDO | cor da borda **escura** exata (o token `#3a3a3a` é próprio); sombra de janela **inativa**; sombra no lado direito/embaixo com precisão (a captura tem a taskbar e outras janelas); raio em 125 %/150 %/200 % da VM (a VM só tem capturas de 100 % com janela flutuante); espessura da borda a 150–300 % (o DWM usa 1 px físico; ver §4); comportamento da borda ao arrastar para o canto (snap) | — |

## 3. Implementação

`pcmanfm/explorerwindowshape.{h,cpp}` (novo, compartilhado com a janela de Propriedades, que deixou de ter cópia própria):

* `ExplorerWindowShape::compositorPresent()` / `automaticChrome()` / `chromeFromName()` / `roundedPath()` / `applyRoundedMask()` /
  `publishFrameExtents()`: o mecanismo da janela de Propriedades extraído sem mudança de comportamento (compositor só por **prova**:
  `_NET_WM_CM_S0` com dono; Wayland/offscreen sempre compõem).
* `ExplorerWindowShapeController` (um por `MainWindow`, filho dela; `attach()` é chamado em `setupExplorerChrome` antes de `setStyleSheet`):

| Modo | Quando | O que faz |
|---|---|---|
| **Translucent** | compositor provado | `WA_TranslucentBackground` (visual ARGB de 32 bits); margem transparente de **24 px** ao redor do quadro visível **só no X11** (`kShadowMargin`; `_GTK_FRAME_EXTENTS` = 24·DPR); `WindowBackdrop` (filho mais baixo) desenha a sombra (modelo medido, §2) e o quadro preenchido com `@window@` recortado por caminho arredondado com antialias; `WindowCorners` (filho mais alto, só no anel de 1 px + quadrados dos cantos) troca o que o conteúdo pintou fora do arco pela sombra (cobertura exata, sem entalhe claro) e traça a borda de 1 px no arco |
| **Mask** | X11 sem compositor | janela opaca (24 bits) com `setMask` de retângulo arredondado (serrilhado, nunca canto preto); `WindowCorners` traça a borda no arco; QSS original mantido |
| **Plain** | `RoundedWindowCorners=false`, `EXPLORER_WINDOW_CHROME=plain`, ou estado reto | exatamente o visual anterior |

* **Reto** (sem margem, sem máscara, borda de 1 px quadrada) quando a janela está **maximizada, em tela cheia ou ladrilhada**:
  reaplicado em `QEvent::WindowStateChange` (e em `Show`/`WinIdChange`); o ladrilhamento vem de `_GTK_EDGE_CONSTRAINTS`
  (bits 0,2,4,6 = borda ladrilhada), que o Muffin publica (verificado: 170 normal, 85 maximizada, 89 em Super+Esquerda).
  A margem também sai de `contentsMargins` (24+1 → 1) e do tamanho mínimo (+2·24), e o tamanho gravado/restaurado no perfil
  (`LastWindowWidth/Height`, `launcher.cpp`, `autorundialog.cpp`) é o do **quadro visível**: a margem não vaza para a configuração.
* **Mover/redimensionar/snap**: filhos transparentes ao mouse (`WA_TransparentForMouseEvents`); `FrameController` pergunta a
  `ExplorerWindowShapeController::resizeEdgesAt()`: faixa de **8 px fora** (`kResizeOutside`) até **5 px dentro** (`kResizeInside`) do
  **quadro visível**. O resto da margem de 24 px deixa o clique passar: no X11 a janela publica a **região de entrada** (extensão Shape,
  tipo Input, requisição `ShapeRectangles` enviada crua porque os cabeçalhos xcb-shape não fazem parte do build) = quadro visível + 8 px,
  refeita em Show, Resize, mudança de estado/tela/escala; janela quadrada (maximizada/tela cheia/ladrilhada) volta à área inteira.
  O Windows tem ~7–8 px invisíveis;
  o arraste de aba para fora da janela (`tabbar.cpp`) usa o quadro visível.
* **Reversão** (cantos retos se o usuário pedir): um só ponto, a chave de perfil `[Window] RoundedWindowCorners=false` em
  `settings.conf` (padrão = `ExplorerWindowShape::kRoundedByDefault`, hoje `true`; vale para janelas abertas depois). Sem interface de
  preferências (não pedido). `EXPLORER_WINDOW_CHROME=plain|mask|translucent` e `EXPLORER_WINDOW_SHADOW=0|1` forçam modos (diagnóstico/testes).
* Menus/popups/flyouts: usam `mapToGlobal` do botão, portanto independem da margem. Verificado no X11 (§5): o menu **Classificar** abre em
  (397,131) relativo ao quadro visível com e sem margem.

### Borda e HiDPI
O anel é de **floor(DPR) pixels físicos inteiros**: 1 px a 100 % e a 150 %, 2 px a 200 %. Sempre nítido (um anel de 1,5 px tingiria meio pixel do vizinho
e quebrou o teste de "pixel perdido" do botão Fechar a 150 %), nunca mais largo que a faixa de 1 px **lógico** que o conteúdo já deixava livre
(`contentsMargins` 1; o QSS antigo também era 1 px lógico). Um anel de 1 px físico a 200 % deixaria uma linha de 1 px da cor da janela por dentro (a franja que o
pedido proíbe), por isso lá são 2. Resta **meio pixel** de folga a 150 %: o `WindowBackdrop` pinta a cor da faixa de título sob a faixa
(`stripBg`), então a folga some no topo (capturas ampliadas: sem linha clara). O Windows usa 1 px físico em qualquer escala: **diferença declarada** (200 %). O raio é
8·DPR px físicos exatos (12 a 150 %, 16 a 200 %).

## 4. Verificação (o que foi rodado)

Ver o fim deste arquivo (§7) para os números da execução final.

* `tests/windowshape/tst_windowshape.cpp` (CTest `explorer-windowshape-dpr-1|1.5|2`, offscreen, janela **real**): os 4 cantos são transparentes
  (alfa 0 no pixel do canto) e, linha a linha, a corrida transparente segue um círculo de raio `8·DPR` (±1,2 px); arco com antialias; borda
  de floor(DPR) px exata nas 4 bordas retas (cor do token claro/escuro; ≤ 4/765 a 1,5 por quantização de 8 bits da cobertura), e o anel segue o arco (alguma linha do canto tem a cor da borda quase pura); margem de sombra (visível = 1104×642 + 24 px), sombra decrescente para fora, mais fraca em cima que embaixo, sem entalhe claro no
  canto; maximizada/tela cheia/ladrilhada → cantos retos, margem 0, tamanho mínimo restaurado; tamanho gravado = visível; **máscara** sem compositor
  (cantos fora, meio dentro, raio ≈ 5 px na linha 0, some ao maximizar); cantos retos pelo perfil e por `plain`; leitura do backing store
  depois de repinturas parciais dos cantos (idempotente); duas janelas.
* **RED**: o mesmo teste contra o binário sem `ExplorerWindowShapeController::attach` falha (ver §7); o verificador X11 contra a base
  `8f70f14` falha nos 4 cantos (`TL corner is not the desktop colour: (127,147,161) vs (0,0,0)`).
* `tests/run_main_window_x11.sh <binário> <none|compositor> <saída>` (CTest `main-window-x11-none|compositor`, `-DEXPLORER_X11_TESTS=ON`, rótulo `x11`):
  Xephyr privado (nunca :0/:1) + metacity `--no-composite` / Muffin (GL, `_NET_WM_CM_S0` com dono). Afirma: `WM_TRANSIENT_FOR` ausente, tipo NORMAL,
  sem SKIP_TASKBAR; com compositor visual de 32 bits + `_GTK_FRAME_EXTENTS`=24, cantos do quadro visível **não pretos** sobre o desktop branco e com sombra
  à direita; sem compositor visual de 24 bits, sem extents, cantos **iguais ao desktop** (a máscara deixa ver o fundo); arrasto pelo título
  move o quadro exatamente; menu Classificar na posição esperada relativa ao quadro visível; redimensionar por borda, por canto e (com compositor) pela margem
  transparente; maximizar (duplo clique com Muffin; botão com metacity, ver §6), `_NET_WM_STATE_MAXIMIZED_*`, extents 0, borda reta nos cantos, restaurar com o mesmo tamanho visível e
  a margem de volta; tela cheia por `_NET_WM_STATE_FULLSCREEN`; ladrilhar com Super+Esquerda (só registrado se o WM não ladrilhar); minimizar/restaurar;
  segunda janela (Ctrl+N) com os mesmos extents; fechar uma com Alt+F4 sem afetar a outra.

## 5. O que NÃO foi verificado

* **Cinnamon real** (sessão pessoal intocada): Muffin dentro do Xephyr+GL foi o banco de teste. O comportamento do `_GTK_FRAME_EXTENTS` com o painel,
  o Alt+Tab/miniaturas e a sombra do próprio Muffin sobre janelas ARGB não foram observados na sessão real.
* **Custo do fallback sem compositor**: a máscara é serrilhada (degraus de 1 px; a 150 % a máscara lógica é escalada e fica com degraus de 1,5 px) e
  não há sombra. Um WM que compõe **sem** publicar `_NET_WM_CM_S0` cai nesse modo (lado seguro). Se o usuário ligar/desligar a composição
  com o app aberto, o modo só muda na próxima janela.
* Wayland (só o caminho "sempre compõe", sem sombra), 125 %/175 %, monitores com escalas diferentes, RTL com a barra de título invertida.
* (Resolvido na onda 6) A margem de sombra já não engole cliques: só a faixa de 8 px redimensiona; o resto é transparente à entrada. A janela de **Propriedades** ainda trata a margem dela (12 px) como antes.
* Mudança de monitor com escala diferente: reconstrução da sombra/extents coberta por teste unitário (evento `DevicePixelRatioChange` / `screenChanged` com escala simulada); **não** exercitada com dois monitores reais.
* Sombra de janela inativa, borda escura medida, e o raio a 125–300 % do Windows (não há capturas).
* A restauração do maximizado/ladrilhado depende de o WM reaplicar `_GTK_FRAME_EXTENTS` (testado só com Muffin e metacity).
* `Settings` não tem tela de Preferências para a chave `RoundedWindowCorners`.

## 6. Achado lateral (não corrigido)

Sob **metacity** o duplo clique no título **não** maximiza (nem na base `8f70f14`): a pressão inicial vira `startSystemMove()` e o WM engole o
release, então o Qt não vê o segundo clique como duplo. Sob **Muffin** maximiza. O verificador usa o botão maximizar quando o duplo clique não funciona e registra qual foi usado.

## 7. Execução final

Árvore em `caadd66` (código = `69d6fe3`, depois só docs). CTest serial `-j1`, ambiente privado, overlay libfm de `p6-integration` verificado (`diff -r` do fonte reconstruído = idêntico, cabeçalhos e `fm-qt6_export.h` iguais, `.so` mais novo que o fonte):

| Build | Resultado |
|---|---|
| `EXPLORER_ICON_THEME=clean` | 100/100 passam (840 s), inclui `explorer-windowshape-dpr-1/1.5/2`, `explorer-chrome*`, `nav-ui*`, `explorer-p8int*`, `fidelity-harness`, `explorer-properties*` |
| só-Fluent | 75/75 passam (518 s) |
| Verificador X11 (Xephyr privado) | `main-window-x11` none/compositor a 100 % e 150 %, claro e escuro: todos os fatos afirmados passam; `props-window-x11` (Propriedades, após a extração do helper) none/compositor passam |
| RED | sem `attach()` os testes falham (`WA_TranslucentBackground` falso, `shape` nulo); verificador X11 contra a base `8f70f14` falha nos 4 cantos |

Único ajuste em teste existente: `explorer-chrome*` (`cleanCaptionButtonsPaintTheD5SvgsInEveryState`) passou a ignorar os pixels do canto superior direito da **janela** (quadrado (raio+1)²) ao procurar "pixels perdidos" do botão Fechar: medido, a 200 % o anel interno do arco tinge (78,0) em 4/255 e a 150 % o pixel (68,12); pertencem à forma da janela, não ao botão. Tolerância não relaxada. Rodada com `EXPLORER_WINDOW_CHROME=translucent EXPLORER_WINDOW_SHADOW=1` forçado em todo o CTest (modo X11 composto no offscreen): **falha** em testes que medem a janela inteira (`explorer-ui` largura mínima 808≠760, `nav-ui`, `explorer-chrome`: posições deslocam 24 px), como esperado: esse modo só existe no X11 composto, fora do alcance do CTest offscreen; os testes de geometria rodam no modo padrão do offscreen (sem margem).

Capturas (Xephyr+Muffin GL / metacity, `docs/fidelity/window-corners/`): `canto-sup-esq-ampliado-12x.png` (compositor claro/escuro, máscara claro/escuro), `compositor-escuro.png`, `sem-compositor-claro.png`, `maximizada-reta.png`. Inspecionadas a olho: arco liso com antialias e borda contínua no compositor (sombra suave, sem pixel preto ou entalhe); degraus de 1 px e sem canto preto na máscara; maximizada reta, borda de 1 px, sem margem.

**Conflito com `phase8/polish-bars` (9260162)**: `git merge-tree` com este ramo não acusa conflito textual (explorerchrome.cpp, tests/CMakeLists.txt, tst_explorerchrome.cpp tocam trechos distintos). Risco semântico não testado: `tst_bars` mede glifos nas barras em coordenadas da janela (no offscreen a margem é 0, então não deveria mudar) e o teste do botão Fechar de ambos os ramos mexe perto do mesmo laço.

## 8. Onda 6 (polimento)
* **Região de entrada** (RED→GREEN no verificador X11, Xephyr + Muffin): na base, arrastar a 20 px fora do quadro redimensionava (largura 1230→1250) e a janela estava sob o ponteiro a 20 px; depois, o arraste a 20 px não redimensiona, a 4 px redimensiona, a janela está sob o ponteiro a 4 e 7 px e **não** a 20 px, `input_shape` = [16,16,quadro+16]; maximizada = área inteira; restaurada = quadro + faixa de novo. Sem compositor (metacity) tudo igual ao antes.
* `makeShadow` não aloca imagem do tamanho da janela com margem 0 (o `Source` transparente que ela fazia, para o repaint parcial começar do vazio, virou `fillRect` transparente no backdrop); `of()` é busca em registro, não varredura dos filhos a cada MouseMove.
* Botão Fechar: o quadrado de canto da janela deixou de ser ignorado no teste; cada pixel tem de ser placa, anel, mistura com a cor da faixa/janela ou transparente.
