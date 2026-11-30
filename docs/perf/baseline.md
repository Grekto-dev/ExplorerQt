# Linha de base de desempenho (w26) — Debug instalado × Release

> **w28:** a seção 8 abaixo traz a coluna "depois" (Debug do w28 × Debug instalado). As seções 0–7 são a medição original do w26.

Fase **só de medição**: nenhum código de produção foi alterado. Commit medido: `phase8/int 33cee270` (instalado em `p8-int/.state/install`, sha256 `124f054b…`).
Como reproduzir cada medição: `tools/perf/README.md`. Dados brutos (CSV/JSON/logs/perfis): `.state/p8/w26-perf/` (não versionado; os números abaixo são cópias).

## 0. Como ler

* **Máquina**: 12 núcleos, 31 GB, compartilhada com outros agentes (4 builds + VM). Load average registrado por linha de CSV (`load_before/load_after`): 8–18 nas rodadas de abertura/memória, 4–9 nas finais. Por isso os números de **tempo de parede** têm ruído; os de **CPU consumida** (`cpu_s`, `cpu_pct`) e de **wake-ups** quase não sofrem com a carga e são os que sustentam as conclusões. Debug e Release foram sempre medidos na mesma corrente de execução (alternando), cada configuração com **5 repetições** → mediana / p90.
* `perf record/stat` **não funciona** aqui (`perf_event_paranoid=4`, sem root); valgrind/heaptrack não existem. Substitutos: amostrador SIGPROF por `LD_PRELOAD` (`tools/perf/w26shim.c` + `symprof.py`), `/proc/PID/{smaps_rollup,status,task/*}`, `strace -f -tt -T`, `LD_DEBUG=statistics`, glibc `malloc_info/mallinfo2`.
* Três binários comparados (`pflib.BINS`):
  * **Debug (instalado)**: `CMAKE_BUILD_TYPE=Debug`, `-g` sem `-O` (= `-O0`), libfm-qt6 também Debug.
  * **Release app (relapp)**: app `-O2 -DNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,--as-needed`, mas com a libfm-qt6 **Debug** do overlay (o que acontece se só se mudar o `CMAKE_BUILD_TYPE` do app).
  * **Release completo (relfull)**: o mesmo app + libfm-qt6 Release (`LIBFMQT_OVERLAY_BUILD_TYPE=Release`). **É o que o `.deb` precisa.**
* Ambiente de cada medição: Xephyr privado (`:17x`), metacity, `dbus-daemon` privado, HOME/XDG/lixeira privados, fixtures em `/dev/shm/w26p-fx`. Pasta "pequena" = 45 entradas; `big50k` = 50 000 entradas (50 pastas + 49 950 arquivos **vazios** — 20% `.png/.jpg` falsos, ver §7 "limitações"); `img2000` = 2 000 PNG 96×72.

## 1. Resumo Debug × Release (medianas)

| métrica | Debug instalado | Release completo | ganho |
|---|---|---|---|
| Binário do app (arquivo) | 63,1 MB (49,5 MB só de `.debug_*`) | **6,1 MB** | 10,3× menor |
| libfm-qt6.so | 38,9 MB | **2,5 MB** | 15,7× menor |
| Abertura → lista pintada, **a quente**, perfil limpo, tema Fluent | 0,48 s (p90 0,58) | **0,30 s** (p90 0,44) | −38% |
| Abertura → lista pintada, **a frio** (page cache do app+libs evictado, bus novo) | 0,87 s (p90 0,97) | **0,47 s** (p90 0,72) | −46% |
| CPU gasta até ficar ocioso (abertura, quente) | 0,43 s | **0,25 s** | −42% |
| RSS recém-aberto | 70 MB (PSS 43, anon 17) | 67 MB (PSS 41) | −4% |
| Abrir pasta de 50 000 entradas até ocioso (CPU) | **40,1 s** (p90 46,3) | **9,6 s** (p90 14,4) | 4,2× |
| Mesma pasta, trocar para modo Compactos (CPU) | 34,2 s | 8,4 s | 4,1× |
| Detalhes: rolar 200 cliques de roda (CPU) | 2,83 s | 1,90 s | 1,5× |
| Ícones grandes: rolar 200 cliques (CPU) | 1,14 s | 0,44 s | 2,6× |
| Ordenar 50 000 (nome/tipo/data/tam., CPU) | 2,2–2,8 s | 1,6–1,9 s | 1,3–1,5× |
| CPU em repouso (janela focada) | 0,033% | 0,033% | = |
| Wake-ups em repouso | 5,0–5,6 /s | 5,0–5,6 /s | = |
| RSS com 50 000 entradas | 280 MB | 278 MB | = (RSS não depende do tipo de build) |
| Testes de GUI (subconjunto) | — | **28/28 passam** (§5) | — |

Duas conclusões já visíveis: (1) **o Release importa muito para pastas grandes e para o arranque**, mas **não muda memória nem repouso** (esses dependem do código); (2) **só trocar o build do app não basta**: `relapp` (app Release + libfm Debug) abre a pasta de 50 000 em ~58 s, igual ao Debug; o ganho de 4× só vem com a **libfm-qt6 também em Release** (mem.py: `big50k-open` 61 s Debug / 58 s relapp / 16 s relfull).

## 2. Tempo de abertura (`tools/perf/startup.py`, 5 repetições, `startup.csv`)

`t_map` = exec → primeira janela visível do app; `t_list` = primeiro quadro igual ao final (lista populada e pintada); `t_cpuidle` = último instante em que o processo ainda usou ≥ 20 ms de CPU por 200 ms. Colunas em s, mediana / p90. A frio = nova sessão (bus novo, sem gvfs, caches de `$XDG_CACHE_HOME` vazios) + `posix_fadvise(DONTNEED)` no binário e em todas as `.so` do `ldd`.

| perfil | tema de ícones | modo | binário | t_map | t_list | t_cpuidle | CPU s | RSS MB | load |
|---|---|---|---|---|---|---|---|---|---|
| limpo | Fluent | quente | Debug | 0,41 / 0,47 | 0,48 / 0,58 | 0,64 / 0,69 | 0,43 | 70 | 13,9 |
| limpo | Fluent | quente | Release app | 0,23 / 0,28 | 0,29 / 0,33 | 0,45 / 0,94 | 0,24 | 66 | 11,5 |
| limpo | Fluent | quente | **Release completo** | 0,27 / 0,40 | 0,30 / 0,44 | 0,48 / 0,62 | 0,25 | 66 | 10,3 |
| limpo | Fluent | frio | Debug | 0,78 / 0,90 | 0,87 / 0,97 | 1,05 / 1,81 | 0,54 | 67 | 13,8 |
| limpo | Fluent | frio | Release app | 0,54 / 2,92* | 0,66 / 2,99* | 0,96 / 3,13* | 0,26 | 66 | 10,7 |
| limpo | Fluent | frio | **Release completo** | 0,42 / 0,68 | 0,47 / 0,72 | 0,64 / 0,89 | 0,27 | 66 | 10,4 |
| limpo | Windows (cache Hayden) | frio | Debug | 0,56 / 0,69 | 0,63 / 0,79 | 0,77 / 0,91 | 0,39 | 73 | 10,6 |
| limpo | Windows | frio | Release completo | 0,47 / 0,58 | 0,55 / 0,67 | 0,68 / 0,79 | 0,36 | 71 | 9,6 |
| **usuário copiado** (settings reais) | Windows | quente | Debug | 0,31 / 0,44 | 0,80 / 1,05 | 0,62 / 1,75 | 0,43 | 80 | 12,0 |
| usuário copiado | Windows | quente | Release completo | 0,30 / 0,31 | 0,68 / 0,73 | 0,52 / 0,54 | 0,33 | 77 | 10,1 |

\* um outlier de ~3 s numa das 5 repetições (disco/carga); a mediana é a coluna confiável. O tema Windows custa ≈ +0,1 s de CPU no arranque (§2.2).
A "lista pintada" do perfil do usuário chega mais tarde que o `t_map` (0,3 → 0,7–0,8 s) porque as abas/estado salvos reabrem depois da janela.

### 2.1 O que é tocado no arranque (`starttrace.py`, strace -f, Debug, locale pt_BR, pasta pequena, 6 s)

* **8 818 `openat`** (6 487 falhos), 5 045 `newfstatat`, 781 `readlink`, 525 `access`; **184** `.so` distintas abertas; 14 `connect` (7× ao bus D-Bus da sessão, 4× `gvfsd/socket-*`, 2× `nscd`).
  Quase todos os `openat` falhos são a busca de `.so` pelo `LD_LIBRARY_PATH` de desenvolvimento (overlay + SDK + sysroot + Qt: 5 396 falhos, repetidos nos 11 processos filhos) — **artefato do ambiente de dev, não existe num `.deb`** (RUNPATH curto).
* **Só 3 catálogos `.qm` abertos** (`pcmanfm-qt_pt_BR`, `libfm-qt_pt_BR`, `qtbase_pt_BR`), dos 128 instalados (8,5 MB em disco). **O app já carrega só o idioma ativo** — a hipótese "carrega os 128" é falsa. (Custo em disco/pacote, não em RAM/arranque.)
* **10 `execve` de miniaturizadores externos** (`xapp-mp3-thumbnailer`, `xreader-thumbnailer`) durante o arranque numa pasta de 45 itens mostrada em **Detalhes** (há `.pdf`/`.mp3` falsos): o libfm pede miniaturas de documentos mesmo quando a vista não mostra miniaturas (`Fm::Thumbnailer::run` = 2,7–5,2% da CPU do arranque).
* `ld.so`: relocações do app ≈ 23 mil, ~25 M ciclos ≈ **8 ms (≈1,5% do arranque)** — desprezível (`-fvisibility=hidden` já está ligado; `-z now/-Wl,-O1,--hash-style=gnu` renderiam <2 ms).
* Arquivos de ícones/tema: 82 `.svg` e 41 `.ico` procurados e **não encontrados** (probes do tema do sistema e do cache Hayden, tema Fluent ativo), 218 `png/jpg` falhos (índice de ícones do tema GTK procurado em cada diretório).

### 2.2 Decomposição do arranque por CPU (SIGPROF 1 kHz, `startprof.py`, 0,25–0,40 s de CPU)

| etapa (carregada à 1ª função do app/libfm na pilha) | Fluent, perfil limpo | Windows, perfil do usuário |
|---|---|---|
| `Ui_MainWindow::setupUi` (construção das ações/menus/widgets do `.ui`) | **14,5%** | 11,8% |
| `MainWindow::setupExplorerChrome` | 5,3% | 4,2% |
| sombra da janela (`makeShadow` + `ExplorerWindowShapeController::rebuildShadow`) | **6,5%** | 3,4% (+ `rebuildShadow` 5%) |
| `Application::Application` (settings, tradutores, libfm) | 3,1% | 2,0% |
| `PlacesModel` (libfm: GVolumeMonitor/lixeira) | 3,1% | — |
| `Fm::Thumbnailer::run` (exec de miniaturizadores) | 2,7% | 2,2% |
| `setupExplorerNav` + `NavTree::applyStyle` | 4,2% | — |
| tema Windows: `WindowsIcons::sha256Hex` + `decodeFrames` (relê e **re-hasheia/decodifica os `.ico`** do cache Hayden) | — | **12,6%** |
| por módulo: libc 25–30%, QtGui 19–25%, QtCore 18%, **fontconfig 7–8%** | | |

Folha de estilo (`W26_QSS`, hook em `QWidget::setStyleSheet`): **35 chamadas**, 31 pares (widget, folha) distintos, **4 reaplicações idênticas**; 29 432 unidades UTF‑16 no total (maior folha 6 135 = `explorerStyleSheet()` do `MainWindow`; 10 chamadas de 763 = botões da barra). Custo medido de parse: pequeno no arranque (`QStyleSheetStyle` não aparece no topo); a folha **reaplicada a cada troca de tema** e a do conteúdo (`explorerApplyContentTheme`, `applyRubberBandStyle`) é que pesa nas trocas de modo (§4).

## 3. Memória (`tools/perf/mem.py`, 1 sessão por binário; `mem-*.csv`)

RSS / PSS em MB (Debug | Release completo). `anon` = heap+pilhas (o que é só do processo).

| passo | Debug RSS | Debug PSS | Debug anon | Release RSS | Release PSS |
|---|---|---|---|---|---|
| recém-aberto (pasta pequena) | 70 | 43 | 17 | 68 | 42 |
| após navegar 50 pastas | 70 | 57 | 18 | 68 | 55 |
| com 8 abas | 74 | 61 | 22 | 71 | 59 |
| página Início | 74 | 61 | 22 | 71 | 59 |
| pasta de **50 000** entradas (Detalhes) | **280** | 259 | 228 | 278 | 252 |
| + selecionar tudo | 284 | 263 | 232 | 283 | 257 |
| Ícones / Miniaturas / Compactos / Detalhes (50 000) | 278–279 | 251–257 | ~226 | 276–278 | 250 |
| pasta de 2 000 imagens com miniaturas | 280 | 267 | 228 | 271 | 243 |
| após fechar as 7 abas extras | 273 | 260 | 221 | 271 | 243 |
| voltando à pasta pequena | 273 | 260 | 221 | 271 | 243 |
| **após `malloc_trim(0)`** | **83** | 70 | 31 | **77** | 50 |

* **Custo por entrada ≈ 4,2 KB de heap** (228 MB anon / 50 000): FileInfo + GFileInfo + QString + ícone por item. É o maior consumo do app.
* **A memória não volta ao SO**: depois de sair da pasta grande o RSS fica em 273 MB com só **16 MB em uso** (`mallinfo2`: arena 224 MB, `uordblks` 16 MB, `fordblks` 208 MB). `malloc_trim(0)` devolve **190 MB** (273 → 83 MB) sem custo perceptível → fragmentação do heap principal da glibc, não vazamento.
* Entre abas/navegações: +0,03 MB por pasta navegada (50 pastas: +1,4 MB), +0,6 MB por aba aberta. Sem crescimento ilimitado visível nesses fluxos.
* Ocioso: após o `malloc_trim` o RSS ficou em **84,0 MB aos 5 e aos 10 min** (PSS 55→48 MB, anon 28,1 MB, 6 threads, 23 fds): **sem crescimento em repouso**. A rodada de 30 min **não completou**: o app encerrou sozinho (`aboutToQuit`, sem crash) entre 10 e 15 min — ver `findings.md`, Lacunas.
* Caches (código lido): `ExplorerFileIcon::fromInfo` 2 048 entradas (limpa tudo ao estourar), `framed` de ícones enquadrados 4 096 imagens (limpa tudo), `ExplorerIcons` 512 pixmaps, `renderCache` do glifo do endereço sem limite (chave por tipo+tamanho: pequeno), `inkBoxOnCanvas` sem limite (chaves por papel/DPR: pequeno), `severityPixmap` sem limite (chaves finitas). Nenhum cache grande sem limite; `QPixmapCache` nunca é ajustado (padrão Qt 10 MB). Miniaturas libfm: 2 001 PNG em `$XDG_CACHE_HOME/thumbnails` após `img2000`, mais 1 entrada de `mkdir` por arquivo (§7).

## 4. Carga de trabalho (`tools/perf/workload.py`, 5 repetições; `workload-*.csv`; perfil SIGPROF por cenário)

Segundos de CPU do app (mediana / p90) e tempo de parede (mediana) até a vista parar de mudar **e** a CPU ficar ociosa 1 s.

| cenário (50 000 entradas, exceto onde dito) | Debug CPU | Release CPU | parede D → R | razão |
|---|---|---|---|---|
| abrir pasta (Detalhes) | 40,1 / 46,3 | 9,6 / 14,4 | 40,5 → 10,0 | 4,2× |
| selecionar tudo (Ctrl+A) | 0,19 / 0,21 | 0,14 / 0,19 | 0,47 → 0,47 | 1,4× |
| rolar 200 cliques (Detalhes) | 2,83 / 2,95 | 1,90 / 2,52 | 2,97 → 2,08 | 1,5× |
| trocar para Ícones | 0,17 / 0,23 | 0,12 / 0,14 | 0,26 → 0,24 | 1,4× |
| rolar 200 cliques (Ícones) | 1,14 / 1,29 | 0,44 / 0,50 | 1,35 → 0,50 | 2,6× |
| trocar para Miniaturas | 0,17 / 0,18 | 0,10 / 0,15 | 0,24 → 0,24 | 1,7× |
| trocar para **Compactos** | **34,2 / 39,4** | **8,4 / 14,1** | 34,5 → 8,4 | 4,1× |
| trocar para **Detalhes** | **7,9 / 8,7** | **5,5 / 6,6** | 8,2 → 5,7 | 1,4× |
| ordenar por tamanho / tipo / data / nome | 2,2 / 2,8 / 2,3 / 2,4 | 1,7 / 1,9 / 1,7 / 1,6 | 2,3–2,8 → 1,6–2,1 | 1,3–1,5× |
| redimensionar a janela ×20 | 0,52 | 0,47 | 1,63 → 1,64 | 1,1× |
| pasta de 2 000 imagens (Detalhes; gera 2 001 miniaturas) | 1,96 | 1,83 | 2,5 → 2,3 | 1,1× |
| trocar para Miniaturas (2 000 imagens, cache quente) | 0,04 | 0,03 | 0,25 | = |
| rolar 200 (Miniaturas) | 0,29 | 0,28 | 0,46 | = |

Onde o tempo vai (perfis `prof-*-<cenário>.txt`):

* **Abrir 50 000 / trocar para Compactos (85–95% da CPU)**: `Fm::FolderModel::onThumbnailLoaded` → **`findItemByFileInfo`**, uma **busca linear em `QList<FolderModelItem>`** para cada miniatura/ícone que chega (`.deps/src/libfm-qt/src/foldermodel.cpp:483`, chamada em `:667`) = **O(n²)**: 65% da CPU no Release, 86% no Debug. A fixture tem 10 000 `.png/.jpg/.pdf` vazios que geram "miniatura" (falha) via `Qt::BlockingQueuedConnection` (a thread da pool **bloqueia** até a GUI processar cada uma). No Debug o std::shared_ptr/QList não inlinados fazem isso 4× pior.
* **Detalhes: rolagem, ordenação, troca de modo (30–50% da CPU)**: `ExplorerContentStyle::sizeFromContents` (`explorercontent.cpp:573`, **chamado por `QCommonStyle`/`QTreeView::sizeHintForRow` para cada linha** porque a vista não usa `uniformRowHeights`; o resultado é sempre `kRowHeight`) + `ExplorerFolderProxy::data`, `explorerDateText/ShortDateTime` (formata a data a cada `data()`), `ProxyFolderModel::lessThan` (QCollator por comparação) e `TabPage::applyFilter` (reexecuta o filtro, `proxyModel_->updateFilters()`, a cada rolagem/ordenação).
* **Ctrl+A**: 49% em `Fm::FolderView::selectedRows` (recontado para a barra de status).
* **Redimensionar**: 15% `ExplorerWindowShapeController::rebuildShadow` (refaz a sombra a cada resize), 9% `ThemedSvgEngine::actualSize`, 6% `NavDelegate::paint`.
* **Miniaturas (2 000 PNG)**: 31% `ThumbnailJob::generateThumbnail`, 14% `loadForFile`, **14% `Fm::Folder::~Folder`** (destruição da pasta anterior na GUI), 6% leitura; no `strace` do fluxo: **38 990 `openat`, 19 361 stat, 2 003 `mkdir`, 2 004 `statfs`, 2 001 aberturas de `gvfs-metadata/root`** — 20 `openat` por imagem (cada PNG aberto 2×, `QDir().mkpath(thumbnailDir)` por arquivo em `thumbnailjob.cpp:130`, `statfs`+metadata gvfs por arquivo).

## 5. Tamanho, ligação e Release (`tools/perf/size_report.sh`, `size-report.txt`)

| item | Debug (instalado) | Release (`-O2 -DNDEBUG`, gc-sections, as-needed) |
|---|---|---|
| `explorerqt` | 63 141 264 B | **6 102 072 B** |
| `.text` | 4,49 MB | 2,61 MB |
| `.rodata` (inclui recursos Qt) | 1,92 MB | 1,77 MB |
| `.eh_frame` | 1,08 MB | 0,25 MB |
| `.debug_*` | **49,5 MB** (info 37,0; str 7,1; line 3,5; …) | 0 |
| `.symtab` | 51 075 símbolos | 9 311 |
| libfm-qt6.so.17 | 38 858 688 B (Debug `-g`, sem `-O`) | 2 479 256 B |
| NEEDED / `ldd -u` (dependências diretas não usadas) | 16 / **0** | 16 / 0 |
| RUNPATH | caminho absoluto do sysroot (artefato do dev) | idem |
| bibliotecas mapeadas (`ldd`) | 63 arquivos, 93,4 MB (Qt, glib, X, ICU…) | idem |

Flags **atuais** do instalado (`DW_AT_producer`): `GNU C++20 13.3.0 -mtune=generic -march=x86-64 -g -std=c++20 -fno-exceptions -fvisibility=hidden -fvisibility-inlines-hidden -fPIC -fasynchronous-unwind-tables -fstack-protector-strong -fstack-clash-protection -fcf-protection` — **sem nenhum `-O`** (`CMAKE_BUILD_TYPE=Debug`, `CMAKE_CXX_FLAGS` vazio). `-fno-exceptions` e `-fvisibility=hidden` já vêm do projeto.

Observação: o Debug do instalado vem da **receita de instalação** (`configure-install-w16.sh`, `-DCMAKE_BUILD_TYPE=Debug`); `scripts/build.sh` usa `RelWithDebInfo` por padrão (aceita só Debug|RelWithDebInfo) e repassa o tipo ao overlay da libfm — o build `Release` medido aqui é equivalente em velocidade ao `RelWithDebInfo` (`-O2 -g -DNDEBUG`), que **não foi medido** (ELF maior por causa do `-g`).

Recursos embutidos (fontes `qrc_*.cpp` do build Release; array C ≈ 4× o payload): `redrawn_icons` 5,25 MB de C (≈1,3 MB: 1,6 MB de SVG em `icons/clean`, só consultado no tema Windows), `fluent_icons` 2,0 MB de C (≈0,5 MB), `selawik_fonts` 0,64 MB (152 KB), `explorer_icons` 0,12 MB. Os recursos não são lidos do disco (ficam no `.rodata` mapeado e só são paginados ao serem usados). **Catálogos**: 128 `.qm` instalados (56 `pcmanfm-qt_*`, 45 `libfm-qt_*`, 27 `qtbase_*`) = 8,5 MB em disco; **carregado em runtime só o do idioma ativo (3 arquivos)**.

### 5.1 Testes de GUI no Release (`tools/perf/ctest-subset.sh build-release …`)

28 testes distintos, em duas rodadas: **28/28 passaram** (`explorer-ui, explorer-content, explorer-hover, explorer-large-icons, explorer-view-persist, explorer-theme-pref, nav-ui, explorer-chrome, explorer-addressbar, explorer-w24int, explorer-folder-options, explorer-ctxmenu, bars-fluent-dpr1, statusinfo-dpr1, explorer-navmenu, explorer-computer, explorer-home, icon-sizing, windows-theme, explorer-properties, i18n-catalogues, fileprompts-dpr-1, delpaths-dpr-1, rename-dpr-1, attrjob, w17int, startup-block, w19int`). Nenhuma falha por `assert` que só exista no Debug (`NDEBUG` não removeu nenhuma verificação da qual os testes dependam). O único "Subprocess killed" da 1ª rodada (`explorer-folder-options`, 7,5 s) foi **eu matando o ctest** ao limpar processos; reexecutado, passou em 3,0 s. Os testes em Release rodaram 2–5× mais rápido que no Debug (ex.: `explorer-hover` 95 s).

**Falhas/timeouts observados no build de teste ASan** (não são Release nem carga): ver `findings.md` — `explorer-w24int` e quase todos os testes de GUI abortam no ASan por um **stack-buffer-overflow real** em `MainWindow::updateViewMenuForCurrentPage` (`mainwindow.cpp:1882`); `explorer-folder-options` estourou 45 s no ASan por lentidão (ASan ~5–10×) e porque o teste vazou ao sair. Detalhe na seção de depuração.

## 6. CPU em repouso e wake-ups (`tools/perf/idle.py`, 45 s por fase; `idle-*.csv`, `idletrace-*.json`)

| fase | CPU % (Debug / Rel.) | wake-ups/s (Debug / Rel.) | notas |
|---|---|---|---|
| janela focada, ociosa | 0,033 / 0,033 | **5,6 / 5,6** | só a thread principal acorda; `poll(…, 199 ms)` 40× em 10 s, intervalo 0,2 s em 48 de 57 acordadas |
| barra de endereço em edição (cursor piscando) | 0,13 / 0,13 | 10,2 / 10,3 | +5/s do cursor de texto (`QXcbEventQueue` 2/s) |
| minimizada | 0,033 / 0,000 | **5,0** / 5,0 | **continua acordando 5×/s com a janela invisível** |
| em outra área de trabalho | 0,033 / 0,033 | **5,0** / 5,0 | idem |
| 8 abas, ociosa | 0,033 / 0,067 | 5,0 / 5,0 | não escala com o número de abas |

* **A causa dos 5 wake-ups/s** é um `QTimer` periódico de **200 ms por vista**: `View::` (rotina que liga o tema do conteúdo, `view.cpp:129-135`) (`timer->setInterval(200)` → `updateEmptyLabel()`, que só decide se mostra "Esta pasta está vazia"). Nunca para (nem com a janela oculta). O resto dos timers do código são *single-shot*/debounce e ficam parados no repouso: `ExplorerFreeSpace::periodic_` 15 s (só enquanto ativo), `ExplorerGioHomeSource::watchdog` 8 s (single-shot, só durante o carregamento), `saveTimer_` 1 s single-shot, `lateTabsTimer_` 300 ms (só com abas tardias), `ExplorerHomeStore` 1,5 s single-shot.
* Zero chamadas `timerfd_settime` no repouso, **0,0–0,07 mensagem D-Bus/s** (só `NameAcquired/NameLost` no início), **sem consulta periódica**.
* Threads vivas: **13–14** no arranque (`explorerqt`, `QXcbEventQueue`, `gmain`, `gdbus`, `QDBusConnection`, `pool-spawner`, `pool`, 7× `Thread (pooled)`); 6–7 depois de ociosas (a pool devolve). Fds: 31 (7 arquivos, 8 sockets, 13 eventfd, **2 inotify**, 1 epoll). **Watches inotify: 4 no total** (2 fds), não crescem com abas (8 abas = 4) → monitoramento de pasta é barato.
* 5,6 wake-ups/s ≈ 0,03% de CPU: irrelevante para a bateria de um desktop, mas é o único consumo em repouso e some trocando o timer por sinais (`rowsInserted/Removed`, `folder->loaded`).

## 7. Caminhos frios de I/O na thread da GUI (`tools/perf/iotrace.py`, `strace -f -T`, `iotrace-{installed,relfull}.json`)

Por fluxo (Debug | Release completo): tempo até ociosidade, CPU, `execve`/`connect`/`openat`/`stat` totais e syscalls ≥ 5 ms **na thread da GUI**.

| fluxo | ocioso após (s) | CPU (s) | openat | stat | syscalls lentas na GUI (Debug) |
|---|---|---|---|---|---|
| menu de contexto num arquivo | 0,24 \| 0,20 | 0,05 \| 0,03 | 42 \| 43 | 83 \| 90 | 1 `write` 7 ms |
| **Propriedades de pasta com 50 000 entradas** (Alt+Enter) | 2,28 \| 1,45 | 0,67 \| 0,49 | 59 \| 59 | **48 449** \| 48 394 | nenhuma (a soma roda fora da GUI; ok, w12 M8) |
| Este Computador (`computer:///`) | 0,21 \| 0,21 | 0,17 \| 0,13 | 17 \| 6 | 140 \| 130 | 2 × `fdatasync` 14+6 ms |
| Lixeira (`trash:///`) | 0,21 \| 0,04 | 0,02 \| 0,02 | 0 \| 5 | 4 \| 25 | — |
| Rede (`network:///`) | 0,21 \| 0,21 | 0,12 \| 0,12 | 10 \| 5 | 150 \| 115 | — |
| pasta mista (Detalhes, 45 itens) | 0,03 \| 0,04 | 0,03 \| 0,01 | 5 \| 5 | 25 \| 42 | 2 × `fdatasync` 34+13 ms (Debug), 1 × 10 ms (Release) |
| pasta de 2 000 imagens | 7,0 \| 6,1 | 4,24 \| 3,64 | **39 758** \| 39 731 | **20 076** \| 20 043 | 1 × `fdatasync` 12 ms |
| Início (`home:///`) | 0,21 \| 0,20 | 0,05 \| 0,05 | 14 \| 14 | 61 \| 57 | — |

* Nenhum `execve` nem `connect` por arquivo/pasta nos fluxos comuns (os 2 `connect` das Propriedades são o bus/gvfs); nenhuma leitura/rede ≥ 5 ms na GUI. Os tipos MIME vêm do cache local do GIO (`mime.cache`), sem processo externo.
* **Única pausa síncrona real da GUI**: **`fdatasync` de 6–34 ms ao salvar `home.conf`/`settings.conf`** (`ExplorerHomeStore::flush`, `explorerhomestore.cpp:93-135`, QSettings + arquivo de trava; `Settings::save`, `settings.cpp:732`), disparado por abrir Este Computador/Início/pasta mista; 13 chamadas = 163 ms numa sessão. Em HDD seria bem mais.
* Pasta de 2 000 imagens: 20 `openat` + 10 `stat` por imagem (cada PNG aberto 2×; `mkdir` do diretório de miniaturas 2 003×, `statfs` 2 004×, `gvfs-metadata/root` aberto 2 001×) — ver §4 e proposta B3.
* `QFileInfo` na GUI: as Propriedades de pasta grande não bloqueiam (0 syscalls lentas); o resto dos fluxos usa o `FileInfo` do libfm (sem `stat` extra na GUI além dos listados).

## 8. Limitações / lacunas desta baseline

* Sem `perf` (paranoid=4): perfis por amostragem de `SIGPROF` (resolução ~1–2,5 ms, sem kernel); funções inlinadas no Release aparecem pelo símbolo exportado mais próximo.
* Fixture de 50 000 entradas com arquivos **vazios** (20% `.png/.jpg` e 10% `.pdf`/`.doc` falsos): os 4× de ganho do Release e o O(n²) de miniaturas ocorrem aqui porque cada arquivo "tem miniatura" para tentar; numa pasta real de 50 000 `.txt` o caminho `onThumbnailLoaded` quase não é usado. O custo de Detalhes (`sizeFromContents`, filtro, `data()`) é independente disso.
* **Perfil do usuário**: só medido no tema Windows a quente (o perfil real tem `IconTheme=windows`); a frio com perfil real e "gvfsd-trash preso" **não** foram medidos (o teste `startup-block` cobre o comportamento e passa no Release).
* 30 min de ocioso: só 10 min medidos (o app foi encerrado por SIGTERM de origem desconhecida entre 10 e 15 min; ver `findings.md`).
* Parede em máquina compartilhada: p90 de abertura tem ruído (outliers de 1–3 s com load > 12).

## 8. Depois da w28 (`phase8/w28-perf`) — mesmos scripts de `tools/perf`, mesma máquina

**Como foi medido.** "Antes" = o app instalado (`phase8/int 79d8a4cc`, Debug, sha256 `446eda7d…`, overlay libfm 0001..0005, `937343cf…`). "Depois" = o build Debug desta árvore (`.state/build-fluent`) com o overlay local reconstruído com o patch `0006` (`libfm-qt6.so.17.0.0` `cf42ce06…`). Cada binário rodou a cadeia `startup.py` (5 repetições, mediana), `workload.py`, `mem.py`, `idle.py` e `iotrace.py` num Xephyr/dbus privado.

**Ressalva de carga (importante).** O "antes" rodou com **load average 12–16** e o "depois" com **load ≈ 5** (outros agentes na máquina). A CPU consumida (`cpu_s`) é menos sensível que o tempo de parede, mas **parte da diferença do arranque e dos cenários curtos vem da carga**; os ganhos de ordem de grandeza (abrir 50 000, Compactos, rolar, ordenar) são grandes demais para isso. No w26 o mesmo cenário "abrir 50 000" deu 40,1 s no Debug (load menor); no "antes" desta rodada deu 73,7 s (load maior). Os dois números aparecem abaixo. O workload foi rodado **uma vez** por binário (não 5×); só o Release do B1 teve 5 repetições.

| métrica (Debug) | antes (instalado) | depois (w28) | itens |
|---|---|---|---|
| Arranque Fluent, quente, `t_map` / `t_list` / CPU (mediana de 5) | 0,344 / 0,385 s / 0,30 s (load 15,8) | 0,184 / 0,223 s / 0,18 s (load 5,1) | A5, A6, B5 (+ carga) |
| Arranque tema Windows, quente, `t_list` / CPU | 0,420 s / 0,28 s | 0,218 s / 0,17 s | B5, A6 (+ carga) |
| Abrir pasta de 50 000 (CPU) | **73,7 s** (w26: 40,1 s) | **1,87 s** | B1 (+ A4) |
| Trocar para Compactos (CPU) | 56,9 s (w26: 34,2 s) | 1,53 s | B1 |
| Trocar para Detalhes (CPU) | 12,9 s | 6,33 s | A4 |
| Rolar 200 cliques, Detalhes (CPU) | 4,54 s | 0,79 s | A4 |
| Rolar 200 cliques, Ícones (CPU) | 1,56 s | 0,15 s | carga / B1 |
| Ordenar 50 000: nome / tamanho / tipo / data (CPU) | 4,1 / 3,8 / 4,8 / 4,2 s | 0,49 / 0,31 / 0,82 / 0,38 s | A4, A5 |
| Selecionar tudo (CPU) | 0,30 s | 0,19 s | — |
| Redimensionar ×20 (CPU) | 0,68 s | 0,41 s | A6 |
| Abrir 2 000 imagens, Detalhes (CPU) | 3,27 s | 0,48 s | A4 (ver nota) |
| `iotrace`: abrir 2 000 imagens | 38 988 `open`, 4,07 s de CPU | 4 084 `open`, 0,39 s | A4 (ver nota) |
| `iotrace`: `fdatasync` lento na thread da GUI (Este Computador, Rede) | 16 ms + 10 ms em cada | **nenhum** | B6 |
| RSS recém-aberto | 70,2 MB | 71,2 MB | = |
| RSS com 50 000 entradas | 286,6 MB | 285,9 MB | = |
| RSS depois de sair da pasta grande e fechar as abas | 279 MB (82 MB só após `malloc_trim` manual) | **86 MB** (sem intervenção) | A2 |
| Wake-ups em repouso: focada / minimizada / outra área de trabalho | 5,4 / 5,0 / 5,0 por s | **0,5 / 0,2 / 0,1 por s** | A3 |
| Wake-ups com a barra de endereço em edição (cursor piscando) | 10,2 /s | 6,0 /s | A3 |
| Threads em repouso | 6 | 7 (thread escritora do B6) | B6 |

**Notas.**
* **A4 e as miniaturas**: com linhas de altura uniforme o `QTreeView` não pergunta o tamanho de **todas** as linhas e por isso não pede miniaturas de todas as 2 000 imagens ao abrir em Detalhes (2 001 arquivos no cache de miniaturas antes, 19 depois). Elas são geradas quando a vista de Miniaturas as mostra/rola (`scroll-200-thumbs`: 0,00 → 0,36 s de CPU). O resultado visível é o mesmo; o trabalho de fundo desnecessário sumiu.
* **B1 em Release (libfm Release com o patch 0006)**: abrir 50 000 deu, em 5 repetições, CPU 1,47 / 1,56 / 1,58 / 1,64 / 1,64 s (mediana **1,58 s**); Compactos 1,27 s; Detalhes 5,04 s; ordenar por nome 0,31 s. O w26 mediu 9,6 s no Release completo **sem** o patch. **O ganho do B1 em Release NÃO foi isolado**: o binário Release antigo não roda contra o overlay novo (o layout de `FolderModel` mudou) e não foi reconstruído um Release sem o patch; a comparação 9,6 s → 1,58 s mistura B1, A4 e a carga da época.
* **PSS** do app recém-aberto (38 → 57 MB) não é comparável: o instalado compartilha páginas com outras instâncias abertas na máquina.
* Trocar para Detalhes numa pasta de 50 000 continua em ~5–6 s: é o custo de construir as 50 000 linhas (B4, adiado).
* Dados brutos: `.state/p8/w28-perf/` (não versionado).
