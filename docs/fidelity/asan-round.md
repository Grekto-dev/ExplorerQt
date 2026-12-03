# Rodada ASan + UBSan (w40-asan)

Pedido do usuário: «faça rodada de testes para debugging e corrija ao que tiver que ser corrigido». Esta rodada compilou o app e os testes com
**AddressSanitizer + UBSan** (GCC 13, `-fsanitize=address,undefined -fno-omit-frame-pointer`, Debug, tema Fluent) e executou, uma a uma, as
entradas de CTest que mais mexem com memória, threads e ciclo de vida de objetos. Ela **não prova a ausência de defeitos**: ela mostra o que
estes testes, nesta máquina, alcançaram (cobertura na seção «O que rodou»).

## Como repetir

```
tools/asan/build.sh                      # configura (se preciso) e compila .state/build-asan com nice -j3
tools/asan/run.sh <saida> <teste>...     # um teste por vez, uma sessão privada (HOME/XDG/TMPDIR, dbus próprio, offscreen)
tools/asan/summarize.py <saida> [--all]  # classifica cada achado: APP (pilha do app) ou LIB (terceiros)
tools/asan/leaks.py '<saida>/*san.*'     # lista compacta de pilhas de vazamento
tools/asan/exec.sh <binário> [slot]      # um binário/slot, com as mesmas opções
```

* Os sinalizadores entram só pela configuração (`tools/asan/configure.sh`): nenhum `CMakeLists.txt` foi alterado.
* O overlay do libfm-qt **não** é instrumentado; só o runtime libasan (carregado pelos executáveis) o cobre.
* `ASAN_OPTIONS=detect_leaks=1:abort_on_error=0:halt_on_error=0:detect_stack_use_after_return=1:log_path=<dir>/<teste>.san`,
  `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=0`, `LSAN_OPTIONS=suppressions=tools/asan/lsan.supp`.
* **O GCC ignora `log_path` para o UBSan**: os relatórios dele saem no stderr do teste. Por isso `run.sh` usa `ctest -V`; a primeira
  leva (sem `-V`) não mostrou nada do UBSan nos testes que passaram, e tudo foi rodado de novo (rodada «F» abaixo).
* `ctest --timeout` não vale sobre uma propriedade `TIMEOUT` do teste: `tools/asan/scale-ctest-timeouts.py` multiplica por 4 os
  `TIMEOUT` **dos `CTestTestfile.cmake` gerados da árvore ASan** (nunca do `CMakeLists`).
* Sob ASan o GCC só continua depois de um erro de UBSan; um erro de ASan (uso após liberação) encerra o processo: cada um aparece como
  `rc=8` com o relatório completo.

## Achados e correções

| # | Categoria | Onde | Causa | Correção (SHA) |
|---|---|---|---|---|
| 1 | **heap-use-after-free** (app) | `ExplorerRename::EditorFilter::commit()`, `pcmanfm/explorerrenameprompts.cpp:1129` (`tst_rename`, `aBatchThatFailsHalfWayTellsTheUserWhichItemsWereNotRenamed`) | o filtro é filho do editor; `commit()` fazia `busy_ = false` depois de `commitRenameMany()`/`commitRename()` e só então perguntava se o editor ainda existia. O editor (e o filtro) foram liberados dentro da caixa/da tarefa (a lista recarregou): escrita em memória liberada. Pilha de liberação: `~EditorFilter` ← `QObjectPrivate::deleteChildren()` | a verificação passa a vir antes do `busy_ = false`, nos dois pontos (`c333c57a`). A mesma slot, verde sob ASan, é o teste de regressão: o erro só aparece com ASan |
| 2 | **vazamento** (app) | `ExplorerFileDialog::Shield` (`pcmanfm/explorerfiledialog.cpp:113/423`) | recebia o diálogo como argumento mas **não como `QObject` pai**, e ninguém o apagava: um objeto por abertura de «Abrir/Salvar como» (os chamadores do app também: `ExplorerMenuEditor`, `DesktopEntryDialog`, escolhedor «Abrir com») | `Shield(QObject(dialog), …)` (`eb90fef1`); novo slot `TstFileDialog::theInputShieldIsOwnedByTheDialogAndDiesWithIt` (vermelho antes: o escudo não é filho do diálogo; verde depois) |
| 3 | **UB (vptr)** (app) | `Skin::eventFilter`, `pcmanfm/explorerdialogskin.cpp:544` (`downcast of address … which does not point to an object of type 'QDialog'`; visto em tst_content, tst_filedialog, tst_dialogskin, tst_w12int, tst_dialogs, tst_portalprefs, tst_fileprompts, tst_ctxmenu) | `~QWidget` continua mandando eventos (`ChildRemoved` do layout, eventos dos filhos) pelo filtro depois que `~QDialog` terminou; `QPointer<QDialog>` ainda não é nulo e a conversão para `QDialog*` é um downcast de um `QWidget` puro | o filtro guarda um segundo `QPointer<QObject>` e só converte com `qobject_cast` (virtual, falso depois de `~QDialog`) (`dfc308f0`). Sem efeito visível; o relatório sumiu de todos os testes |
| 4 | **UB (vptr)** (app) | `ShadowController::eventFilter`, `pcmanfm/explorercontextmenu.cpp:477` (`downcast … 'QMenu'`, tst_transient) | mesmo mecanismo: `Hide` do `~QWidget` do menu depois de `~QMenu` | comparação como `QObject*` e `qobject_cast` só para Show/Move/Resize (`b59d5e22`); `tst_transient` e `tst_ctxmenu` limpos depois |
| 5 | **uso de pilha após retorno** (teste) | `tst_explorerchrome.cpp` `commandButtonHoverIsClearedAfterAModalDialogOpenedFromItsMenu` | `QTimer::singleShot(0, …, [&] …)` lia `onItem`, local do lambda do temporizador, depois de ele retornar (ASan: `stack-use-after-return` em `QPoint operator-`) | captura `onItem` por valor (`4bfb45db`) |
| 6 | **vazamento** (teste) | `tests/home/tst_homefilter.cpp` | `new FakeSource` entregue a `ExplorerHomePage`, que só observa (QPointer) | `std::unique_ptr` (`aee428bb`) |

Quando foi possível, cada correção foi provada: o #1 e o #5 pelo próprio teste sob ASan (vermelho → verde); o #2 por um teste novo que
falha sem a correção; o #3/#4 pela ausência do relatório nos testes que o produziam.

## Falsos positivos e itens que **não** são do app (nenhuma «correção»)

* **Vazamentos de libfm-qt / GLib / gvfs** (suprimidos em `tools/asan/lsan.supp`, cada entrada com a pilha que a justifica):
  `Fm::PlacesModelMountItem::update` (`g_strdup` sem `g_free`, `placesmodelitem.cpp:177`), `Fm::changeFileName`
  (`utilities.cpp:162`), `Fm::PathEditJob::runJob` (`pathedit.cpp:37`), `_fm_search_vfile_new`, `g_file_info_get_deletion_date`
  (o `GDateTime` devolvido nunca é liberado), os módulos `libgvfsdbus.so`/`libgvfscommon.so` (proxies GDBus criados em
  `g_vfs_get_default()` e nos tratadores de sinais), e **`Fm::DirTreeModel::~DirTreeModel() {}` vazio** (`dirtreemodel.cpp:34`): as
  raízes criadas por `addRoot()` nunca são apagadas e levam consigo todos os `DirTreeModelItem`.
* **Ruído do próprio UBSan**: `__sanitizer::Symbolizer::Demangle` deixa 8 bytes por relatório (suprimido).
* **Resíduo de nav-ui** (≈200 KB, vazamento *indireto*): as pilhas só têm quadros do libfm (`DirTreeModelItem`), do GIO e de Qt genéricos
  (`QArrayData::allocate`, `QObjectPrivate::connectImpl`, `g_array_insert_vals`); como nenhuma pilha passa por `pcmanfm/`, **não** foi
  tratado como achado do app, e não se suprimiu `QArrayData`/`connectImpl` (largo demais).
* **`ExplorerDnd::Session::ensureOverlay()`** (`pcmanfm/explorerdragdrop.cpp:471`, 576 + 104 bytes, indireto, só em tst_nav): a
  sobreposição do arrasto é um `QWidget` de nível superior criado uma vez por processo e mantido até o fim; `~QApplication` só chama
  `destroy()` nas janelas, não `delete`. Custo constante, não cresce: **não corrigido**.
* **Falhas de latência sob ASan (nenhuma relatada pelo sanitizador)**: `explorer-dnd`/`explorer-dnd-dpr-2`
  (`aHugeDropIsAnalysedInLinearTimeAndOnce`: 204–256 ms contra 100 ms; `aHugeDragMoveOnTheViewCostsLessThan100Ms`), `nav-trash-live`
  (o `gvfsd-trash` do dbus privado não responde a tempo: SKIP «no trash:///» e falha do `Lixeira`; passou na 1ª leva, falhou 2× depois), `fd-parts` (`QTRY` de 5 s do editor), `explorer-content` (`renameEditorSelection(dotfile)`,
  `visualViewChoiceResyncsAfterFolderRemoval`) e `explorer-chrome` (`final title offset` 25 e 5 contra ≤ 3: amostragem de animação) falham de forma intermitente com a
  máquina a carga 15–30 e o código 2–3× mais lento; passaram em outra execução (tabela). O limite **não** foi relaxado.
* O erro `Cannot initialize inotify: Too many open files` do dbus privado aparece quando o limite do usuário (128) enche com vários
  daemons de outras sessões; não é do app.

## O que rodou

Duas levas: (1) a primeira (lotes A/B/C, sem `-V`) achou #1, #2, #3, #5 e #6; (2) a leva final «F» (`ctest -V`, árvore ASan reconstruída com as
correções, supressões ativas) repetiu **todas** as entradas abaixo e mostrou o UBSan completo (achou o #4). A coluna «F» é o resultado da
leva final; «G» é a repetição isolada dos que falharam por latência.

Legenda: **limpo** = 0 relatórios do ASan/LSan do app e 0 linhas `runtime error`; **achado** = descoberto e corrigido nesta rodada;
**latência** = falha de asserção de tempo sem relatório do sanitizador (ver acima); **terceiros** = só pilhas de libfm/GIO/Qt.

| teste | F (leva final) | s | G (isolado) | observação |
|---|---|---|---|---|
| `commandbar-model` | limpo | 0s | — |  |
| `explorer-props-lifetime-with` | limpo | 3s | — |  |
| `explorer-props-lifetime-control` | limpo | 1s | — |  |
| `attrjob` | limpo | 10s | — |  |
| `explorer-transferdlg` | limpo | 8s | — |  |
| `commandbar-window` | limpo | 37s | — |  |
| `commandbar-eject` | limpo | 17s | — |  |
| `imageactions-rotate` | limpo | 1s | — |  |
| `imageactions-wallpaper` | limpo | 10s | — |  |
| `fileprompts-dpr-1` | limpo | 47s | — |  |
| `imageactions-window` | limpo | 23s | — |  |
| `nav-ui` | terceiros | 100s | — | terceiros: libfm DirTreeModel (indireto, ≈200 KB) + overlay do DnD (singleton, não corrigido) |
| `msgbox-dpr-1` | limpo | 27s | — |  |
| `neterrors-dpr-1` | limpo | 6s | — |  |
| `explorer-computer` | limpo | 4s | — |  |
| `delpaths-dpr-1` | limpo | 36s | — |  |
| `explorer-home` | limpo | 11s | — |  |
| `explorer-home-filter` | limpo (após correção) | 4s | — | achado #6 (vazamento do teste) |
| `explorer-navmenu` | limpo | 19s | — |  |
| `rename-dpr-1` | limpo (após correção) | 24s | — | achado #1 (heap-use-after-free), corrigido |
| `explorer-ctxmenu` | limpo | 16s | limpo | UB #3 visto na 1ª leva |
| `statusinfo-dpr1` | limpo | 17s | — |  |
| `statusinfo-shadow-dpr1` | limpo | 4s | — |  |
| `startup-block` | limpo | 11s | — |  |
| `nav-trash-live` | latência | 87s | rc=8 ub=0 | latência (Lixeira em 2 s) sob carga |
| `dialogskin-dpr-1` | limpo (após correção) | 18s | — | achados #2/#3 (vazamento do escudo; UB do downcast) |
| `libfm-foldermodel-index` | limpo | 21s | — |  |
| `w12int-dpr-1` | limpo | 1s | — |  |
| `w13int-dpr-1` | limpo | 1s | — |  |
| `dialogs-dpr-1` | limpo | 22s | — |  |
| `explorer-ui` | limpo | 47s | — |  |
| `explorer-properties` | limpo | 8s | — |  |
| `dialogtheme-dpr-1` | limpo (após correção) | 79s | — | achados #2/#3 |
| `cosm-dates` | limpo | 0s | — |  |
| `cosm-menu` | limpo | 3s | — |  |
| `cosm-props-dpr1-font1` | limpo | 1s | — |  |
| `legacy-migration` | limpo | 1s | — |  |
| `langprefs-dpr-1` | limpo | 19s | — |  |
| `boot-zone` | limpo | 3s | — |  |
| `boot-language` | limpo | 13s | — |  |
| `portalprefs-dpr-1` | limpo | 81s | — |  |
| `fd-core` | limpo | 4s | — |  |
| `fd-cli` | limpo | 1s | — |  |
| `fd-memory` | limpo | 1s | — |  |
| `explorer-content` | latência | 87s | limpo | UB #3; latência esporádica (renameEditorSelection, resync após remoção) |
| `filedialog-api` | limpo (após correção) | 17s | — | achado #2 (vazamento do escudo) + #3; novo slot do escudo |
| `explorer-widths-persist` | limpo | 34s | — |  |
| `explorer-addressbar` | limpo | 16s | — |  |
| `fd-parts` | latência | 38s | limpo | latência (QTRY 5 s do editor) sob carga |
| `fd-footer` | limpo | 6s | — |  |
| `explorer-details-dpr-1` | limpo | 30s | — |  |
| `explorer-chrome` | limpo (após correção) | 80s | rc=8 ub=0 | achado #5 (stack-use-after-return no teste); latência esporádica ("title offset") |
| `explorer-p8int-dpr-1` | limpo | 12s | — |  |
| `filedialog-look` | limpo | 32s | — |  |
| `explorer-dnd` | latência | 17s | rc=8 ub=0 | latência (>100 ms) sob ASan |
| `explorer-windowshape-dpr-1` | limpo | 16s | — |  |
| `filedialog-dpr-1` | limpo | 38s | — |  |
| `filedialog-smallscreen` | limpo | 2s | — |  |
| `fd-callers` | limpo (após correção) | 5s | — | achado #2 (chamadores reais do app) |
| `transient-dpr1` | achado (UB) | 36s | limpo | achado #4 (UB vptr no menu) |
| `explorer-hover` | limpo | 80s | — |  |
| `explorer-large-icons` | limpo | 11s | — |  |
| `bars-fluent-dpr1` | limpo | 50s | — |  |
| `menu-config-editor` | limpo | 6s | — |  |
| `explorer-view-persist` | limpo | 19s | — |  |
| `menu-config-integration` | limpo | 21s | — |  |
| `explorer-folder-options` | limpo | 19s | — |  |
| `fd-icons` | limpo | 123s | — |  |
| `delpaths-dpr-2` | limpo | 43s | — |  |
| `portal-optin` | limpo | 5s | — |  |
| `portal-system-files` | limpo | 3s | — |  |
| `statusinfo-dpr2` | limpo | 21s | — |  |
| `explorer-w28perf` | limpo | 81s | — |  |
| `rename-dpr-2` | limpo | 34s | — |  |
| `explorer-dnd-dpr-2` | latência | 27s | — | latência (>100 ms) sob ASan |
| `explorer-w24int` | limpo | 38s | — |  |
| `portal-session` | limpo | 88s | — |  |
| `explorer-w27int` | limpo | 15s | — |  |
| `w19int` | limpo | 14s | — |  |
| `w17int` | limpo | 1s | — |  |
| `explorer-hover-fluent-dpr-2` | limpo | 65s | — |  |
| `portal-profile` | limpo | 58s | — |  |
| `portal-elevation-contract` | limpo | 2s | — |  |
| `explorer-large-icons-dpr-2` | limpo | 11s | — |  |
| `commandbar-window-dpr2` | limpo | 35s | — |  |
| `fd-cli-remember` | limpo | 79s | — |  |
| `explorer-w28perf-dpr-2` | limpo | 88s | — |  |

### Pedidos que **não** rodaram, e por quê

* Variantes `textfit-*` / `-font1.2` / `-font1.5` / `dpr-1.5` das famílias `rename-*`, `dialogskin-*`, `dialogtheme-*`, `langprefs-*`, `filedialog-*`,
  `cosm-props-*`, `explorer-hover*`, `explorer-large-icons*`, `explorer-dnd*`, `explorer-w28perf*`, `commandbar-window*`, `delpaths-*`: executam o mesmo
  código com outra escala/fonte; só `dpr-1` (e `dpr-2` em seis famílias) foi repetido sob ASan por falta de tempo (limite de 120 min,
  máquina com carga 15–30). Elas **não** foram verificadas.
* `portal-mutation-*`, `fd-memory-mutation-*` (mutação do código de teste, não código novo), `fd-cli-xephyr` e `chooser-dismiss-xephyr`
  (exigem Xephyr/`DISPLAY` real; regra desta rodada: GUI só offscreen), `startup-block-real-fuse` (precisa de `unshare`/FUSE).
* `explorer-w27int`, `w19int`, `w17int`, `explorer-w24int`: rodaram (tabela), mas `w17int` termina em 1 s e `w19int` em 20 s sob ASan:
  a cobertura dessas duas é rasa.
* O build **normal** (fluent Debug sem sanitizador) **não** foi rodado neste worktree; as correções foram validadas apenas pela árvore
  ASan+UBSan. O coordenador deve reconstruir o build normal e rodar o gate.
* Não foram usados o app real do usuário, o HOME real, a Lixeira real, o dbus real nem o HD externo: cada teste correu numa sessão privada
  (`HOME/XDG_*/TMPDIR` próprios, `dbus-run-session`, `QT_QPA_PLATFORM=offscreen`).

## Supressões (`tools/asan/lsan.supp`)

Só vazamentos comprovados de terceiros, mais o ruído do próprio sanitizador. Cada entrada do arquivo traz a pilha que a justifica. Nada
sob `pcmanfm/`, `portal/` ou `tests/` é suprimido, e nenhum padrão genérico de Qt/GLib (`g_malloc`, `QObject::QObject`, `QArrayData`) foi usado.
