# Achados de depuração (w26) — ASan + UBSan + LSan, sem correção

Build: `.state/build-asan` = Debug + `-fsanitize=address,undefined -fno-omit-frame-pointer` (app, testes e libfm-qt6 do overlay **não** instrumentada: só o app/testes). Nada foi corrigido (fase só de medição). Na rodada de ociosidade de 30 min (`mem.py --idle-min 30`) o app encerrou **sozinho entre 10 e 15 min** (o `app.log` termina em `aboutToQuit`; o app tem manipulador de SIGTERM, `application.cpp:169/1308`; **sem crash/ASan**): provavelmente SIGTERM externo de outro agente (máquina compartilhada), **não confirmado**; ver Lacunas. Reproduzir: `tools/perf/ctest-subset.sh build-asan '<regex>' <out>` e `tools/perf/asan_session.py --bin asan` (README em `tools/perf/`).

## Estado após a w28 (`phase8/w28-perf`)

| achado | status | commit |
|---|---|---|
| F1 `sortActions[-1]` (stack-buffer-overflow) | **corrigido** (C1): a página nova não grava coluna -1 | 5239fc58 |
| F2 `eventFilter` com a vista filha em destruição (vptr) | **corrigido** (C2): o filtro sai do filho antigo antes da troca de modo | a5e7d64e |
| F3 `QPointer<QDialog>` de objeto em destruição | **corrigido** (C3): compara o `QObject*` cru | 07490e7d |
| F4 `static_cast<Application*>(qApp)` | **corrigido** (C4): `qobject_cast` | 8990d4b9 |
| F7 balão liberado lido pelo teste `rename` | **corrigido no teste** (`QPointer`) | b0d2a979 |
| F5 vazamentos (LSan), F6 falsos positivos | inalterados (não são do projeto / baixa gravidade) | — |

**Subconjunto ASan "verde" (build-asan, `ASAN_LEAKS=0`, sessão privada por teste):** `explorer-ui` (127 casos), `explorer-w24int`, `explorer-theme-pref`, `bars-fluent-dpr1`, `explorer-home`, `startup-block`, `w19int`, `explorer-content`, `explorer-large-icons`, `explorer-view-persist`, `explorer-addressbar`, `explorer-ctxmenu`, `explorer-computer`, `windows-theme`, `explorer-properties`, `explorer-p8int-dpr-1`, `delpaths-dpr-1`, `neterrors-dpr-1`, `explorer-transferdlg`, `nav-ui`, `explorer-folder-options`, `fileprompts-dpr-1`, `icon-sizing`, `i18n-catalogues` etc.: **zero relatórios ASan/UBSan** (nenhum arquivo `asan.*`/`ubsan.*`). Falhas restantes são de tempo, ver abaixo.

**Falhas sob ASan que NÃO são achados do projeto (classificação):**
* `explorer-chrome` (2 testes de animação: "só 0–2 quadros viram o cartão deslizar"): contam quadros de animação; sob ASan + carga a animação termina entre dois quadros. Sem relatório do sanitizer.
* `msgbox-dpr-1` (`boxesLargerThanTheScreenAreCappedWrappedAndScrollable`): estourou o tempo da função (300 s) na rodada com a máquina carregada; **reexecutado isolado passou (54/54, 0 relatórios)**. Era carga.
* `attrjob`: a **primeira** falha é `aBigFolderDoesNotFreezeTheEventLoopAndEndsInAReport: maxGap < 500` (o laço de eventos parou 883 ms na primeira rodada, 694 ms na reexecução isolada com load ≈ 6, limite 500 ms: ASan deixa a varredura de 20 000 itens ~3× mais lenta). As 10 falhas seguintes são **consequência** (a caixa de progresso do teste anterior ainda está aberta: "20101 de 20101 itens" onde se esperava "3021"). Passa sem ASan (gate). Zero relatórios do sanitizer. Classificação: limite de latência sob ASan, não bug; o teste não foi enfraquecido.

## Lacunas da w28
* Os testes de GUI sob ASan/UBSan dependem de carga baixa; o `attrjob` e a animação do `explorer-chrome` não são determinísticos sob ASan com a máquina compartilhada.
* O build ASan precisa ser recompilado por inteiro depois de reconstruir o overlay libfm (cabeçalhos `-isystem` não são rastreados pelo ninja).
* TSan continua não executado; o desligamento aos 10–15 min do w26 continua não reproduzido.

## URGENTES

**Nenhum crash, perda de dados ou corrida real foi encontrado.** Em particular, a sessão guiada fez **Shift+Delete em 45 arquivos e cancelou** (a caixa "Excluir Vários Arquivos… 45 itens?" apareceu; Escape): **os 45 arquivos continuaram na pasta** (conferido em disco no fim do passo). O achado mais sério é o F1 abaixo (UB real com leitura fora do vetor, hoje inofensivo mas dispara o ASan e aborta quase todos os testes de GUI no build sanitizado).

TSan **não foi executado**: precisaria de um terceiro build completo (≈20 min a `-j2`) e o Qt 6.8 pré-compilado do SDK não é instrumentado para TSan (falsos positivos em todo `QObject`); sem tempo/valor para filtrar. Fica como lacuna. As áreas candidatas a corrida (threads de `QThreadPool` de miniaturas com `BlockingQueuedConnection`, `ExplorerGioHomeSource` com `pthread_create` e watchdog, `ExplorerFreeSpace`, `StartupGuard`) merecem revisão manual — não houve sintoma em 4 rodadas de ASan + 15 de workload.

## Achados do código do projeto

### F1 — `sortActions[-1]`: **stack-buffer-overflow** (ASan) em `MainWindow::updateViewMenuForCurrentPage` — gravidade **média** (UB; leitura 8 B antes de um array de pilha)
* **Onde**: `pcmanfm/mainwindow.cpp:1882` (`auto action = sortActions[tabPage->sortColumn()];`, array `QAction* sortActions[8]` na pilha, linha 1868). Pilha: `addTabWithPage` (`mainwindow.cpp`) → `QTabBar::insertTab` → `currentChanged` → `onTabBarCurrentChanged` (`:1748`) → `updateUIForCurrentPage` (`:1983`) → `updateViewMenuForCurrentPage` (`:1882`).
* **Causa**: `sortColumn()` vale **-1** (`0xFFFFFFFF` como `ColumnId`) durante a criação da aba. A origem é `TabPage::saveFolderSorting()` (`tabpage.cpp:1321`): `folderSettings_.setSortColumn(static_cast<ColumnId>(proxyModel_->sortColumn()))`, e o `QSortFilterProxyModel` devolve **-1** enquanto ainda não foi ordenado; o lambda de `sortFilterChanged` (`tabpage.cpp:135-139`) é disparado já em `addFilter` no construtor (`tabpage.cpp:166`, `changingDir_` ainda falso). O próprio UBSan acusa o valor em `pcmanfm/settings.h:79` ("load of value 4294967295, which is not a valid value for type 'ColumnId'"; 25× nos 31 testes, 1× na sessão).
* **Efeito no app real**: o índice -1 lê 8 bytes lixo da pilha, `actions.contains(action)` dá falso e cai no ramo que desmarca os checks do menu — **inofensivo hoje**, mas depende do conteúdo da pilha (poderia coincidir com um ponteiro e marcar o item errado) e **aborta o processo sob ASan** (o app ASan também passa por esse caminho ao criar a primeira aba; por isso `mainwindow.cpp` foi compilado sem ASan na sessão guiada — ver nota de método). Também `lastSortColumn_` (`tabpage.cpp:1334`) recebe -1 e a primeira ordenação do usuário é tratada como "mudou" e gravada (`:1334-1337`) — efeito colateral de gravar uma entrada por pasta a mais; confirmar com teste.
* **Impacto nos testes**: 7 dos 26 testes do subconjunto ASan são **abortados** nesse ponto (`explorer-ui`, `explorer-theme-pref`, `explorer-w24int`, `bars-fluent-dpr1`, `explorer-home`, `startup-block`, `w19int`; 7 dos 8 relatórios do ASan). **Não é Release nem carga**. Outros testes passam pelo mesmo caminho sem abortar (o resultado depende do layout da pilha), logo o app real o executa **em toda criação de aba**.
* **Como corrigir (não feito)**: clamp em `saveFolderSorting` (`if(col >= 0)`) e em `updateViewMenuForCurrentPage` (`if(col >= 0 && col < 8)`). **Teste**: um QTest que cria `TabPage` e afirma `sortColumn() >= 0`; o build ASan do próprio CI pegaria a regressão.

### F2 — `eventFilter` chamado com a vista filha **em destruição** (UBSan, `-fsanitize=vptr`) — gravidade **baixa-média** (UB de ciclo de vida)
* **Onde**: `pcmanfm/view.cpp:251, 276, 317, 321` e `pcmanfm/tabpage.cpp:259` ("member call on address … which does not point to an object of type 'QAbstractScrollArea' / object is of type 'QWidget'"). Pilha: `explorerApplyViewMode` (`explorercontent.cpp:998`) → `TabPage::setExplorerViewMode` (`tabpage.cpp:1191`) → `TabPage::setViewMode` (`:1245`) → `View::setViewMode` (`view.cpp:189`) → o antigo `child` é destruído e os eventos finais (`ChildRemoved`, `Hide`, …) chegam em `View::eventFilter`/`TabPage::eventFilter`, que chamam `childView()->viewport()` num objeto cuja parte `QAbstractScrollArea` já foi destruída (o vptr já é o de `QWidget`).
* **Efeito**: hoje funciona porque `viewport()` só lê `d_ptr`, mas é uso após a destruição parcial; pode quebrar com outro compilador/Qt. Ocorre **a cada troca de modo de visualização** (Ctrl+Shift+1–4), 7× no conjunto de testes.
* **Correção sugerida**: `removeEventFilter` no antigo `child`/`viewport` **antes** de `deleteLater()/delete`, e guardar o `QPointer` do `childView()` (`qobject_cast` em vez de `static_cast`). **Teste**: `explorer-content`/`explorer-large-icons` já trocam de modo; basta rodá-los no build ASan.

### F3 — `QPointer<QDialog>` convertido de um objeto em destruição (UBSan) — gravidade **baixa**
* **Onde**: `include/QtCore/qpointer.h:75` chamado de `ExplorerDialogChrome::eventFilter` (`pcmanfm/explorerdialogchrome.cpp:312`), durante `ExplorerTransferDialog::~ExplorerTransferDialog` (`explorertransferdialog.cpp:264`) e, na sessão guiada, ao fechar **Preferências** (`explorerdialogskin.cpp:518`). Mesmo padrão do F2 (`dialog_` é `QPointer<QDialog>` e o filtro ainda recebe eventos do diálogo no destrutor).
* **Correção sugerida**: `removeEventFilter(this)` no destrutor do chrome (ou na 1ª linha do destrutor do diálogo).

### F4 — `Application::styleHint` faz `static_cast<Application*>(qApp)` (UBSan) — gravidade **informativa** (só em testes)
* `pcmanfm/application.cpp:88`: os testes criam um `QApplication` simples, o `static_cast` para `Application*` é inválido ali ("object is of type 'QApplication'"). No app real é válido. Só aparece nos binários de teste (`attrjob`); mude para `qobject_cast`/checagem se se quiser o build ASan limpo.

### F5 — Vazamentos (LSan, fim da sessão guiada: 3 030 bytes em 58 alocações; 17 blocos) — gravidade **baixa**
Todos pequenos e únicos por execução (3 KB no total):
* `Fm::PathEditJob::runJob()` — `libfm-qt-src/src/pathedit.cpp:37` (4 blocos): o `GFileEnumerator`/lista do job de **autocompletar do campo de endereço** quando o app sai com um job em andamento (código upstream da libfm-qt).
* `Fm::PlacesModelMountItem::update()` — `placesmodelitem.cpp:177` (`g_strdup`, 12+4+4 objetos nos testes; 1 na sessão): o item de montagem do painel lateral aloca strings que nunca libera ao ser substituído; código **patch 0004 (places-trash-async)** do overlay ou upstream — conferir se a string é liberada em `update()` antes do `g_strdup` seguinte. Cresce **só com montagens/desmontagens** (poucas bytes por evento).
* `Fm::LibFmQtData::LibFmQtData()` — `libfmqt.cpp:71`: singleton upstream, destruído no fim (falso positivo de LSan).
* Entradas atribuídas a `View::eventFilter`/`TabPage::eventFilter`/`explorerdialogskin.cpp:518` nas listas de vazamento são **alocações do próprio relatório do UBSan** (símbolo de demangle), não do projeto.

### F6 — Falsos positivos do ASan com bibliotecas de sistema (não são do projeto)
`strndup` em `libxkbcommon-x11` (`xkb_x11_keymap_new_from_device`) e `strchr` em `libxcb-cursor` (`xcb_cursor_load_cursor`) acusam `heap-buffer-overflow` ao ler strings do servidor X sem NUL (interceptadores do ASan). O script usa `intercept_strchr=0:intercept_strndup=0:intercept_strlen=0:intercept_strstr=0`. Em `QXcbIntegration` isso derrubava o app ASan antes de abrir a janela.

## Cobertura e resultados da bateria

**Release (28 testes de GUI): 28/28 passam.** Detalhe em `baseline.md` §5.1.

**ASan+UBSan+LSan — duas rodadas do mesmo subconjunto de GUI (`ctest-asan-run1.log`/`ctest-asan/` com LSan ligado: 31 testes; `ctest-asan-noleak/` com `detect_leaks=0`: 26 testes, máquina com load 4–8)**. Nota: os relatórios do ASan/LSan saem nos arquivos `ubsan.<pid>`/`lsan.<pid>` do `log_path`, **não** no `ctest.log` (o runtime de sanitizers compartilha o arquivo de relatório); a tabela abaixo leu esses arquivos.

| resultado (sem LSan, 26 testes) | testes | causa |
|---|---|---|
| **Passam (13)** | `explorer-hover` (136 s), `explorer-large-icons`, `explorer-view-persist`, `explorer-addressbar`, `explorer-ctxmenu`, `explorer-computer`, `windows-theme`, `explorer-properties`, `explorer-details-dpr-1`, `explorer-p8int-dpr-1`, `delpaths-dpr-1`, `neterrors-dpr-1`, `explorer-transferdlg` | — (os 12 sem `hover` aparecem como `Failed` na rodada **com** LSan só porque o LSan devolve exit≠0 por vazamentos pequenos no fim do processo: F5) |
| **Abortados pelo ASan em F1 (7)** | `explorer-ui`, `explorer-theme-pref`, `explorer-w24int`, `bars-fluent-dpr1`, `explorer-home`, `startup-block`, `w19int` | `AddressSanitizer: stack-buffer-overflow … mainwindow.cpp:1882` (7 de 8 relatórios) |
| **Heap-use-after-free (1)** | `rename-dpr-1` (`RenameTest::invalidCharactersAreRefusedWithTheBalloon`) | **F7** abaixo |
| **Timeout por lentidão do ASan (4)** | `nav-ui` (120 s), `explorer-chrome` (120 s), `explorer-folder-options` (45 s), `msgbox-dpr-1` (180 s) | ASan 5–10× mais lento; cada um tem 42–55 `PASS` antes do corte. No Release terminam em 3–72 s. **Não é falha do código.** |
| **Falha de asserção sob ASan, passa isolado (1)** | `fileprompts-dpr-1`: `aFileSwappedForAnotherBetweenTheSimAndTheEndIsNotDeletedAndTheUserIsTold` (`tst_fileprompts.cpp:1106`, `'told' returned FALSE`) | **flaky por tempo**: passa 3/3 sozinho e o binário inteiro passa 38/38 (44 s, load 3,7); falhou só em ctest com a máquina carregada. Teste de segurança de dados (arquivo trocado entre simulação e fim não é apagado): vale **rodar em loop no CI sob carga** para provar que não é uma janela real. |
| (`attrjob`, só na 1ª rodada) | `attrjob` | 21/21 passam sob ASan em 6 s com a máquina livre; na 1ª rodada (load 8–14) deu 11 `FAIL!` em 143 s: **carga/tempo**, não bug |

Resposta objetiva às duas perguntas: **`explorer-w24int` falhou por causa do ASan achando F1** (confirmado rodando o binário direto: `stack-buffer-overflow`; não é Release nem carga); **`explorer-folder-options` falhou por tempo** (45 s no ASan sob carga) e, na 1ª rodada Release, por eu ter matado o `ctest` (SIGKILL ao limpar processos): reexecutado, passou em 3,0 s.

### F7 — `heap-use-after-free` no teste `rename` (`invalidCharactersAreRefusedWithTheBalloon`) — gravidade **baixa-média**
* `READ of size 8` no próprio teste (`tests/rename/tst_rename.cpp`, função do teste) de um `NameBalloon` **liberado** por `ExplorerRename::NameBalloon::~NameBalloon()` (`pcmanfm/explorerrenameprompts.cpp:552`, o destrutor tem um `QTimer timer_` com `QWidget::hide` na linha 548) e **alocado** em `ExplorerRename::EditorFilter::refuse()` (`explorerrenameprompts.cpp:1052`, chamado de `EditorFilter::eventFilter`, `:1179`). O teste guarda um ponteiro bruto do balão e o lê depois que o balão foi destruído (o balão some sozinho por timer/`deleteLater`). **Provável bug do teste**, mas indica propriedade pouco clara do balão (`QPointer` resolveria). No app real, o balão pertence ao `EditorFilter`; confirmar que `refuse()` não guarda ponteiro bruto depois do `delete`.

**Sessão guiada (`asan_session.py`, Xephyr privado, `.state/p8/w26-perf/asan-session/`, capturas de cada diálogo)**: abrir; navegar 10 pastas; voltar ×3 + subir; Ícones/Miniaturas/Compactos/Detalhes; ordenar por tipo; **Preferências (Ctrl+,) abre e fecha**; **Shift+Delete em 45 itens + cancelar (nada apagado)**; abrir/fechar 4 abas; selecionar tudo; arrastar um arquivo para a pasta `Alfa`; menu de contexto; Propriedades; Este Computador, Lixeira, Rede, Início; 2 000 imagens com miniaturas; sair com Alt+F4. **Zero erros do ASan** (sem heap/stack/use-after-free no app, com F1 neutralizado por compilar só `mainwindow.cpp` sem `-fsanitize=address`; ver nota), 8 locais de UBSan (F1–F4) e os vazamentos de F5. *Lacunas da sessão*: os passos "Opções de Pasta" e "Sobre" (menus pop-up) **não abriram** pelo script (o clique XTEST no botão `…`/menu superior não abriu o pop-up nesse build; verificado nas capturas) — o código de Opções de Pasta é coberto pelo teste `explorer-folder-options` (passa no Release; no ASan estourou o tempo); `explorer-about` não foi incluído nesta rodada.

> Nota de método: para a sessão guiada ir além do F1, `mainwindow.cpp.o` foi recompilado **sem** `-fsanitize=address` (só no build de teste `build-asan`, objeto fora do ninja; não é código de produção). Backup do objeto original no scratch (removido ao final).

## Lacunas de depuração
* **Encerramento aos 10–15 min de ociosidade**: o app (Debug instalado, Xephyr privado) saiu com `aboutToQuit` entre o ponto 10 min e o 15 min da rodada de 30 min; RSS estável em 84 MB até o 10º minuto. Não reproduzido nem explicado (só uma rodada; sem `strace` ligado). Repetir com `strace -f -e trace=signals` para ver quem enviou o SIGTERM.
* TSan não executado (acima). * Passos Opções de Pasta/Sobre da sessão guiada não abriram (menus pop-up). * O conjunto ASan teria que ser repetido após corrigir F1 para ver os testes seguintes (28 abortaram/timeout cedo): recomenda-se rodar os 28 de novo com F1 corrigido e `ASAN_OPTIONS=detect_leaks=1`, sem outros agentes rodando, para fechar F2–F5.
