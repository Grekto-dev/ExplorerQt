# Painel de detalhes e botão "Detalhes" (fase 8, itens 10 e 12)

Referência: Windows 11 da VM (pt-BR, 1440×900, 100 % físico), só por capturas, claro e escuro. Material em
`.state/p8/details-ref/` (`REPORT.md`, `MANIFEST.md` com SHA-256, `full/`, `data/`). Implementação: `pcmanfm/explorerdetailspane.{h,cpp}`;
testes: `tests/details/tst_explorerdetails.cpp` (CTest `explorer-details-*`).

## O que o Windows faz (medido)

| Item | Medida (px físicos a 100 %) |
|---|---|
| Atalho | `Alt+Shift+P` abre e fecha o painel (capturado nos dois sentidos); o botão faz o mesmo |
| Botão | 92×36 em (1328, 95): 6 px acima, **4 px abaixo** (até a linha inferior da barra), 12 px até a borda direita; todos os botões da barra ocupam y 95–130 |
| Estados do botão | normal / hover / pressionado só trocam o fundo (escuro 25 / 39 / 34); **painel aberto = painel fechado** (diferença 0 px); soltar fora cancela |
| Dica | "Mostrar ou ocultar o painel de detalhes." |
| Painel | sem cabeçalho "Detalhes" no topo: começa com a área da prévia (220 px de altura, fundo escuro 34 / claro 249), depois o cartão (escuro 25 / claro 255) |
| Separador | 3 px (x 1130–1132), linha central de 1 px (escuro 43 com 32 ao lado; claro 247); cursor ↔ só no px central testado |
| Largura | padrão = mínimo = **302 px** (separador + 299); arrastar para a direita trava no padrão; máximo medido 1059 px (a lista fica com 205 px); o Windows guarda o estado em `DetailsContainer` (1 aberto / 2 fechado) e `DetailsContainerSizer` |
| Prévia | imagem: cabe no retângulo 299×220 mantendo a proporção, **ampliada** quando menor (16×16 → 220×220 suavizado); demais tipos: ícone de 96 px centrado (centro y = 110) |
| Título | 16 px semibold, 20 px de margem; arquivos: ícone de 32 px à esquerda (texto em x=61) e uma só linha, elidida com "…" no fim; demais: sem ícone, quebra em linhas de 21 px |
| Botões | "Compartilhar" (só arquivos) e "Propriedades": 29 px de altura, texto 12 px, ícone 16 px, raio 4 px, preenchimento escuro 39 / claro 255 |
| Linhas | rótulo à esquerda (1/3 da largura), valor alinhado à direita, 12 px, passo 22 px; cor secundária (203 / 97); rótulo e valor elididos no fim |
| Caixa de informação | sem seleção ou com vários itens: borda 1 px (41 / 240), raio 4, ícone "i", texto de 14 px quebrado em linhas de 18,5 px |

### Conteúdo por tipo (ordem e rótulos exatos)

* **Arquivo**: título (com ícone) · `Compartilhar` · `Detalhes` · Tipo · Tamanho · Local do arquivo · Data de modificação [· Dimensões] · `Propriedades`.
  Imagens ganham `Dimensões` (`640 x 480`, com "x" minúsculo entre espaços); áudio ganha `Comprimento` e `Taxa de bits`.
* **Pasta**: título (sem ícone) · `Detalhes` · Tipo `Pasta de arquivos` · Local do arquivo · Data de modificação · `Propriedades` (sem Compartilhar, sem Tamanho).
* **Unidade (Este Computador)**: Tipo · Espaço usado (`84%`) · Espaço livre · Tamanho total · Sistema de arquivos · Status do BitLocker · `Propriedades`.
* **Vários itens** (qualquer mistura, até duas imagens): ícone de pilha de cartões · `N itens selecionados` · caixa "Selecione um único arquivo para obter mais informações e compartilhar seu conteúdo de nuvem."
* **Nada selecionado**: ícone do local · `<nome> (N itens)` · a mesma caixa (Início, Galeria, Rede, Lixeira, Este Computador, qualquer pasta).
* **Tamanho**: 3 algarismos significativos, truncados: `0 bytes`, `1 bytes` (sem singular), `1023 bytes`, `1,00 KB`, `2,37 KB`, `46,2 KB`, `430 KB`, `1,00 MB`, `1,46 GB`.
  **Um só formatador** (`ExplorerDetails::formatSize`) para o painel e para a página Este Computador (`explorerComputerSizeText` o chama): sem agrupar milhar ("1000 bytes", não
  "1.000 bytes"), "1 bytes", troca de unidade em **1024** (medido: 1023 bytes / 1,00 KB; 1 MiB = 1,00 MB). **NÃO MEDIDO**: 1000–1023 KB (segue o limiar de 1024; a página antiga trocava em 1000).
* **Espaço usado**: inteiro **arredondado para cima**. A VM mostrou 84 % para o disco cujos textos truncados (62,8 GB / 10,3 GB) limitam o uso real a 83,44–83,63 %: só o teto dá 84 em todo o
  intervalo (o mais próximo daria 83 em parte dele; o truncamento, 83). Um único ponto medido: **não distingue "para cima" de "mais próximo"** para outros valores (declarado). Antes: truncava (83 %).
* **Data**: `dd/MM/aaaa HH:mm`. **Tipo** de extensão desconhecida: `Arquivo XYZ`; sem extensão: `Arquivo`.

## O que o app faz agora

* **Botão** (`explorerDetails`): habilitado, marcável (`checked` = painel aberto), 92×36, atalho `Alt+Shift+P`, dica do Windows. O estado ativo não
  muda o botão (`QToolButton[plainChecked="true"]:checked` volta ao fundo normal; hover e pressionado continuam).
* **Item 12 (espaçamento)**: as margens do `QToolBarLayout` da barra de comandos ficam presas em (esq. 8, topo 6, dir. 12, base 4+1 da linha) por
  `ExplorerDetails::pinCommandBarMargins`. O `QToolBarLayout` aplica `contentsMargins()` transpostos numa barra horizontal ("left" = distância do topo,
  "top" = distância da esquerda), por isso os valores gravados são `(6, 8, 14, 5)`. **Por que 14 e não 12**: medido por sonda no Qt 6.8.3 (teste
  `detailsButtonGeometryMatchesWindows`), a margem direita aparece **2 px menor** que a gravada (12 deixava 10 px até a borda); o código-fonte do
  `QToolBarLayout` não está nesta máquina para citar a linha, então o motivo exato **não foi rastreado**; vale a medida, e o teste trava os 12 px visíveis em DPR 1, 1,5 e 2.
  O pino reaplica as margens **de forma síncrona** (no filtro, antes do `LayoutRequest`/após `StyleChange`/`Show`/`Polish`, e mais uma vez em 0 ms após o `StyleChange`):
  não houve um quadro com as margens do estilo na troca de tema. Em 4 gatilhos de sonda (QSS da barra duas vezes, paleta clara/escura) o Qt 6.8.3 **não** reiniciou as margens
  (teste `commandBarMarginsAreRestoredBeforeTheNextLayoutNotOnATimer`, guarda de regressão: passava também antes da correção; o piscar em si **não foi reproduzido**).
  Antes os botões ficavam a 8 px do topo e **2 px** da linha inferior. O `padding-top:4px` do QSS dos botões mantém glifo e rótulo onde a VM mediu (a placa subiu 2 px, o desenho não).
  O padding esquerdo do Detalhes é **7 px** no QSS (`QToolBar#explorerCommands QToolButton#explorerDetails { padding-left:7px }`; era 2): com os 3 px de folga do glifo dentro da
  caixa de 20 px o desenho cai a **+10 px** do botão, como no Windows (a versão anterior deste documento dizia 8: errado).
  Teste `detailsButtonGeometryMatchesWindows` em DPR 1, 1,5 e 2: 92×36, 6 / 4 / 12 (lógicos), todos os botões no mesmo retângulo vertical.
* **Painel** (`ExplorerDetailsPane`): à direita do conjunto lateral+lista, em tela cheia na vertical; separador de 3 px arrastável (`explorerDetailsGrip`,
  cursor ↔), largura entre 302 e `janela − lateral − 205`; rolagem vertical quando o conteúdo é maior; segue a seleção, o modelo e a aba atuais (seleção,
  renomear, nova pasta, troca de aba/pasta atualizam em um ciclo de eventos; oculto não gasta nada).
* **Propriedades reais**: GIO/libfm (`FileInfo`: tipo MIME localizado, tamanho, data de modificação, pasta), dimensões com `QImageReader::size()` (só o
  cabeçalho), miniatura pelo `Fm::ThumbnailJob` existente (cache XDG). **Unidade**: só a página Este Computador seleciona unidades, e o painel usa os dados da página
  (`describeComputerPage`: fonte GIO, capacidade assíncrona) — Tipo · Espaço usado · Espaço livre · Tamanho total · Sistema de arquivos; o ramo antigo de `describe()`
  (`QStorageInfo`/`statvfs` síncronos num ponto de montagem) era código morto e foi **removido**. CD/DVD (como no Windows) não tem a linha "Espaço usado".
* **Trabalho fora da thread da interface** (revisão): (1) a **miniatura** (herói) roda num pool próprio de 1 thread (`previewPool()`), não na fila única do libfm que a pasta usa para
  centenas de miniaturas (a prévia só aparecia quando a pasta terminava); (2) a **imagem é identificada por caminho + mtime + tamanho**: o mesmo arquivo nunca inicia um 2º job
  (nem enquanto o 1º roda, nem depois), um arquivo reescrito ganha nova prévia e a antiga do mesmo caminho fica na tela até a nova chegar (sem piscar); (3) o job é **cancelado**
  (`g_cancellable_cancel` do `GCancellable` guardado, nunca pelo objeto, que pode já ter sido destruído na thread) ao mudar a seleção, esconder o painel ou destruí-lo;
  (4) `dataChanged` do modelo só reage se tocar **linhas selecionadas** (faixas do `QItemSelectionModel`, sem varrer o modelo); (5) seleção múltipla usa só a **contagem**
  (`describeMany`), `selectedFiles()` só é chamado com 1 item; (6) as **dimensões** são lidas por uma tarefa em `dimensionsPool()` e a linha "Dimensões" entra quando chega; SVG maior que
  1 MiB (`kMaxSvgBytesForDimensions`) e `.svgz` nunca são dimensionados (QtSvg lê o documento todo). Contadores de teste: `refreshCount()`, `previewJobsStarted()`,
  `previewJobsCancelled()`, `dimensionJobsStarted()`.
* **Persistência**: `[Window] DetailsPaneVisible` e `DetailsPaneWidth` (padrão 302) em `Settings`. A largura guardada é restaurada com `restorePaneWidth` (valor **inteiro**, sem
  limitar pela janela, que ainda não tem o tamanho final, e sem emitir `paneWidthChanged`); a largura mostrada = desejada limitada pela janela **de agora** e acompanha a janela nos dois
  sentidos. Antes, 700 salvo voltava 555 (limitado pela janela inicial) e o valor limitado era gravado por cima. Teste `restoredWidthSurvivesTheWindowReachingItsFinalSize` (700, janela 1920).
* **Tema**: cores medidas dos dois esquemas, lidas a cada pintura (`ExplorerAnimation::darkMode()`), então acompanham a troca ao vivo; Clean e Fluent
  usam os mesmos ícones do app (`ExplorerIcons`), DPR 1 / 1,5 / 2 sem pixels fracionários na linha do separador.
* **Texto sem corte**: cada texto é um widget próprio (`CellWidget`) que declara a elisão ao audit (`TextFitCell::elideAtEnd`, elisão no fim como o
  Windows) e leva o texto inteiro na dica; `Compartilhar` mostra "Compartilhar (indisponível nesta versão)" e fica esmaecido, igual ao botão da barra.

## Conferência app × VM (Xephyr privado, 1432×852, 100 %, claro e escuro, Clean e Fluent)

Capturas do app em `.state/p8/details-ref/app/{antes,depois}/` (`cap2.py`/`cap.sh` em `.state/` da worktree), medidas pelas mesmas bandas de tinta das capturas da VM
(a janela do app desenha a borda de 1 px por dentro, então o painel fica 1 px à esquerda do da VM; os números abaixo já descontam isso):

| Medida | VM | App depois | App antes |
|---|---|---|---|
| Botão Detalhes (placa em hover) | 92×36, 6 / 4 / 12 | **92×36, 6 / 4 / 12** (claro e escuro) | desabilitado, sem placa; tinta a 2 px da linha inferior (botões a 8 px do topo) |
| Compartilhar (arquivo) | y 424–452, x 1154–1272 | **idêntico** | — |
| Propriedades | y 636–664 (png), 527–555 (pasta) | **idêntico** | — |
| Cabeçalho "Detalhes" | y 489–497 | **idêntico** | — |
| Linhas | y 517, 539, 561, 583, 605 | idêntico (±1 px de tinta) | — |
| Caixa de informação | y 420–520, x 1154–1410 | **idêntico** | — |
| Título | y 388–403 (sem ícone) | idêntico; com ícone: tinta 1 px mais alta (ícone do app é maior) | — |
| Rótulos elididos | "Local do arqui…", "Data de modi…" | iguais | — |

Diferenças que ficam: ícone de 32 px do título com mais tinta que o do Windows; texto em inglês nas capturas porque o ambiente de captura é `C.UTF-8` (os tipos MIME vêm do shared-mime-info
no idioma da sessão); "Compartilhar" esmaecido (sem back end); sem "Comprimento/Taxa de bits".

## NÃO MEDIDO / diferenças declaradas

* **Animação** de abrir/fechar: capturas a ~0,3 s por quadro não pegam nenhum quadro intermediário do painel (aparece completo entre 0,4 e 0,8 s); o app mostra e oculta sem animação.
* **Comprimento e Taxa de bits** (áudio/vídeo): o app não tem backend de mídia (sem QtMultimedia/GStreamer/ffprobe no build); as linhas são **omitidas**, não inventadas.
* **Status do BitLocker**: não existe no Linux; a linha é omitida nas unidades.
* **Data de criação**: o painel do Windows só mostra "Data de modificação"; o app segue o Windows.
* **Hover/pressionado dos botões do painel** (`Compartilhar`, `Propriedades`): não capturados; o app usa fundos próprios próximos (NÃO MEDIDO).
* **Cursor do separador**: só o pixel central (x 1131) foi testado; o app usa uma área de 3 px.
* **Largura máxima**: medida a 100 % numa janela de 1432 px; o app deriva da janela (lateral + 205 px de lista).
* **Largura padrão numa instalação limpa do Windows**: o valor guardado antes do primeiro uso (277) é menor que o mínimo; só se mediu o painel aberto (302).
* DPR 1,5 e 2 no Windows: não medidos (a VM está a 100 %); no app os valores lógicos são os mesmos e a linha do separador tem `max(1, round(dpr))` px físicos.
* Texto do "Local do arquivo" no Windows usa os nomes localizados (`C:\Usuários\Público`); no app é o caminho real do Linux.
* Prévia de PDF/vídeo/documentos: o Windows mostra o ícone (PDF) ou a miniatura do conteúdo; no app vale o que o `ThumbnailJob` gera.
* Rótulos "Local do arquivo", "Data de modificação": o texto do Windows é elidido a 1/3 da largura ("Local do arqui…") e o app faz o mesmo.
* Pré-existente e fora do escopo: o rótulo `explorerStatusTotal` da barra de status ("9 itens", texto de 16 px em 15 px) é apontado pelo audit de texto
  quando se audita a janela inteira; o audit do painel é feito só no painel.
