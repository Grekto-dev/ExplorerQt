# Integração da onda 19 (`phase8/w19-int`)

Base `phase8/w18-fix` (`1c45d4b`, instalado). Mesclas `--no-ff`, nesta ordem: `w19-trash` (02e672f), `w19-home` (c33ce15), `w19-chrome` (a115e70), `w19-dialogs` (fdd5b8c).

## Conflitos
**Nenhum conflito de texto** nas quatro mesclas (estratégia `ort`; `en_catalog.py`, `pcmanfm-qt_en*.ts`, `pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt`, `application.*`, `mainwindow.cpp`, `tabpage.cpp`,
`explorerstyle_nav.cpp` mesclaram sozinhos; as duas listas dos CMake ficaram). `en_catalog.py` passa em `py_compile`, os `.ts` em `xmllint`, nenhum marcador de conflito. Os conflitos eram **semânticos**:

| # | Choque | Resolução | Teste (`tests/w19int`, `tests/startup`) |
|---|---|---|---|
| a | `ExplorerHomeStore` (home) × caixas/Limpar desabilitados (dialogs) | caixas `showRecentFiles`/`showFrequentFolders` habilitadas, refletem o estado; OK/Aplicar gravam, Cancelar não, Restaurar Padrões liga as duas; `Limpar` (sempre disponível, «Pendente» até Aplicar/OK — o Windows não foi medido com confirmação extra) chama também `clearHistory()`; a página aberta segue pelo sinal `changed` da loja | `privacyBoxesAreEnabledAndReflectTheStore`, `okAndApplyWriteCancelDoesNot`, `limparClearsTheHomeHistoryWhenConfirmedNotOnCancel`, `theOpenInicioPageFollowsThePrivacyBoxesAndLimpar` |
| b | aba/ícone de casa × botão do canto | sem sobreposição a 760 e 1280 px, claro/escuro; «+» abre Início 6x; rolagem leva a aba atual à vista; menu do canto abre com Preferências | `cornerButtonTabsAndPlusLiveTogetherWithInicio` |
| c | menu «···» na Início | **corrigido**: «Fixar no Acesso rápido» aparecia na Início sem seleção (fixar `home:///`; hoje inócuo por `isNative`) e «Propriedades» ficava habilitada sem pasta; agora oculto/desabilitado (Windows: `w19-ref/3-botao-mais`) | `commandBarAndMoreButtonWorkOnTheInicioPage` |
| d | diálogos temados × Início aberta | corpo, tema vivo e «Abrir Preferências…» seguem o esquema com a página aberta | `dialogsFollowTheSchemeWithInicioOpen` |
| e | abrir < 1 s com `gvfsd-trash` preso × Início | janela com Início em 47–69 ms (xbel de 6000 entradas, leitura em thread). **Bug achado**: a aba salva `home:///` ia ao `FileInfoJob` do libfm, que abria uma caixa de erro modal (travava a partida) → `Launcher::launchPaths` abre `home:///` direto, preservando a ordem das abas | `aMainWindowWithInicioOpensWhileTheDaemonIsStuck`, `aSavedInicioTabIsRestoredWhileTheDaemonIsStuck`, `startup-block-real-fuse` |
| f | hover/pressionado escuros da barra (`#323232`/`#3a3a3a`) × Windows | os recortes da VM mostram `#272727`/`#222222` em Classificar, Visualizar, Mais e Detalhes (ver `w19-chrome.md`): aplicado a **todos** os botões | `darkCommandHoverAndPressedAreTheWindowsOnes` |

| g | `dialogtheme-dpr-{1,1.5,2}` (`keyboardFocusIsVisible`) no 1º CTest completo | as caixas de Privacidade, agora habilitadas e **marcadas** por padrão, não mostravam o foco do teclado: o anel era a borda de cor de destaque e o indicador marcado já é preenchido com ela. `ExplorerDialogSkin`: `QCheckBox::indicator:checked:focus` (e `indeterminate`) usa a cor do texto na borda | `keyboardFocusIsVisible` (claro/escuro) |
| h | (achado na validação do app instalado, Xephyr) botão do canto continuava com a cor de hover quando o menu fechava com o ponteiro longe dele | o popup prende o ponteiro e o Qt nunca manda o `Leave`: `underMouse()` ficava verdadeiro. `TabMenuButton::watchMenu`: ao fechar o menu a posição real do ponteiro decide, e qualquer evento de ponteiro no botão volta a valer | `cornerButtonLeavesHoverWhenTheMenuClosesAwayFromIt` (RED #a8c7fa/#004b74, GREEN) |
| i | (validação instalada) Opções de Pasta abria com o canto superior esquerdo no centro da janela e a borda inferior fora de uma tela de 1080 px: o `move()` do construtor usava o tamanho de antes do layout (agora `SetFixedSize`) | `setVisible`: centraliza na janela com o tamanho final (de novo após o quadro do skin) e prende dentro da tela | `folderOptionsIsCentredOnItsWindowAndInsideTheScreen` (RED: borda fora da tela) |

RED provado: com `explorerfolderoptions.cpp` do `w19-dialogs`, `explorerchrome.cpp` e tokens de antes da integração, 6 dos 14 casos de `tst_w19int` falham pelo motivo certo; GREEN 14/14.

## libfm
O patch `0004-places-trash-async.patch` (w19-trash) muda o libfm-qt: o gate usa o overlay `.state/libfm-overlay-prefix` (cópia do overlay do `p8-w19-trash`) e a instalação leva a `.so` privada patcheada.

## Gate (Fase 2)
1 sabor (Fluent), `nice -n 10 ninja -j3`, CTest completo UMA vez com `ctest-par.sh` em 3 frações (203 testes, overlay patcheado `.state/libfm-overlay-prefix`): 200 passaram, 3 falharam (item g, falha real,
corrigida); reexecutados isolados após o conserto: `explorer-folder-options`, `explorer-properties`, `msgbox-dpr-*`, `dialogskin-dpr-*`, `dialogtheme-dpr-*`, `dialogs-dpr-*`, `w19int` (15/15). `startup-block` e
`startup-block-real-fuse` (FUSE sem resposta em `unshare -Urm`) passaram.

## Lacuna conhecida (não corrigida, anterior à onda)
Os botões da barra de comandos com menu (Novo, Classificar, Visualizar, «···») ficam com a cor de hover quando o menu fecha com o ponteiro longe (o popup prende o ponteiro e o Qt não manda `Leave`); só o botão do canto foi corrigido
(`TabMenuButton::watchMenu`). Medido no app instalado: «···» `#f6f6f6` com o ponteiro a 800 px, até o ponteiro passar pelo botão de novo.

# Correções da revisão da onda 19 (`phase8/w20-fix`)

Base `d9fbc88` (instalada). H1 (privacidade ligada à `ExplorerHomeStore`) e H2 (aba `home:///` no Launcher) já estavam fechados pelo integrador e **confirmados** por teste, não refeitos: H1 = `theOpenInicioPageFollowsThePrivacyBoxesAndLimpar` / `okAndApplyWriteCancelDoesNot` (`tests/w19int`); H2 = `aSavedInicioTabIsRestoredWhileTheDaemonIsStuck` (`tests/startup`). Os dois passaram no estado final.

| Achado | Correção | Teste (RED → GREEN) |
|---|---|---|
| **P0** instalação dependia de uma worktree | a libfm-qt6 guardava no binário o caminho de INSTALAÇÃO do build (`LIBFM_QT_DATA_DIR` → `p8-w19-trash/.state/libfm-overlay-prefix/share/libfm-qt6`) e lia dele `terminals.list`, `archivers.list`, traduções. Patch `0005-runtime-data-dir.patch`: o diretório é resolvido em tempo de execução a partir da `.so` carregada (`<dir da .so>/../share/libfm-qt6`); o fallback compilado é `/usr/share/libfm-qt6`; overlay construído com `-ffile-prefix-map` (sem caminhos de fonte/build/worktree); `portable_prefix.py` copia os dados; `check-private-libfm-runtime.py` reprova caminho de host embutido fora do pacote | `private-libfm-embedded-paths` (RED: a `.so` antiga embutia 133 caminhos do host, 113 dentro de `p8-w19-trash/.state/overlay-source`), `libfm-data-dir` (uma cópia da `.so` em outro diretório lista os terminais/arquivadores da PRÓPRIA cópia) |
| **T1** aba salva lenta sumia | `StartupGuard::unresponsiveNativePaths` devolve também o handle do `stat()` ainda em curso (`LateAnswer`); `Application` guarda os caminhos como pendentes (`pendingTabPaths()`), abre a aba na janela visível mais recente quando o `stat()` volta (e descarta com `qWarning`, sem caixa de erro, se a resposta for "não existe") e `MainWindow` os grava em `TabPaths` ao fechar a última janela; sem janela ao responder, voltam a `TabPaths`. Nunca perda silenciosa. Uma aba que nunca responde (montagem morta) fica na sessão para a próxima partida | `aSlowSavedTabOpensWhenItAnswers`, `aSlowSavedTabStaysInTheSessionWhenTheWindowClosesFirst` |
| **H3** refresh da Início | só atualiza com a página ativa (e ao ativar, uma vez); 1 thread por vez (pedidos durante o trabalho viram UMA execução a mais); vigia de 8 s declara a thread presa e no máximo 3 vivem; o trabalho não faz `stat()` de recentes em montagem remota (`/proc/self/mountinfo` lido uma vez na thread) e tem orçamento de 2 s (o resto é mantido sem verificar, não descartado) | `aPageThatIsNotShownDoesNotReadTheListForEveryNavigation`, `requestsWhileAWorkerRunsAreCoalesced`, `remoteMountsAreNeverAskedAndTheStatBudgetStopsTheWork` |
| **H4** `home.conf` 0644 | arquivo criado com 0600 antes do `QSettings` (a troca atômica preserva) e conferido depois | `homeConfIsWrittenOwnerOnly` (umask 022, também arquivo antigo 0644) |
| **D1** Preferências inerte | `Application::preferences(page, owner)` com Preferências já aberta sem dono a torna filha modal de Opções de Pasta (`setParent` + `ApplicationModal`) | `preferencesOpenedFromTheMenuStaysUsableFromTheOptions` (clique e Esc respondem) |
| **C1** ordem de Tab | o botão do canto é a 1ª parada da cadeia (`setTabOrder(janela, botão)`, com política de foco temporária na janela: o Qt ignora `first` sem política de foco; reaplicado após o 1º ciclo de eventos) | `tabStartsAtTheAdvancedButton` (agora afirma a 1ª parada de verdade) |
| **H5** `file://etc/passwd` | só `file:///…` e `file://localhost/…` são locais; host estranho é descartado, sem `stat()`; `file://localhost/x` vira `/x` (o `toLocalFile()` do Qt dava `//localhost/x`) | `aFileUriWithAForeignHostIsNotAKindOfLocalFile` |
| **H6** novas abas | «Abrir novas abas em: Início \| Esta pasta» em Opções de Pasta > Geral e em Preferências > Interface (`[Behavior] NewTabOpensHome`, padrão Início como o Windows medido). Vale para `+`, Ctrl+T e duplo clique na faixa de abas. **Alt+Home continua abrindo o Início** (decisão de fidelidade) | `newTabOpensTheCurrentFolderWhenChosen`, `newTabChoiceIsInGeneralAndInPreferences` |

RED: cada teste acima foi visto falhar com a correção desligada (`.state/w20-red.log` na worktree: 11 falhas pelo motivo certo) e passar com ela ligada.

## Lacunas conhecidas (não corrigidas, registradas da revisão)
- **T2** (libfm 0004): com `gvfsd-trash` preso cada `PlacesModel` espera 300 ms e prende 1 thread do pool GIO até a janela ser destruída.
- **T3**: cancelamento da sonda `supportTrash` aos 1,5 s deixa o valor provisório `true`; só afeta a visibilidade de `actionTrash` e da caixa «usar Lixeira» (nenhum caminho de exclusão lê o valor).
- **T4**: «remota» é o tipo de FS de `/proc/self/mountinfo`; FUSE local conta como remota (lado seguro); caminho local que é link para dentro de um NFS é julgado local.
- **T5**: quando a resposta da Lixeira difere (Sim→Não) todas as janelas recebem `updateFromSettings` completo.
- **H6 (resto)**: ações que assumem pasta real na Início (colar, nova pasta, ordenar) não foram guardadas como as de Este Computador; Ctrl+V sobre `home:///` não foi testado.
- **C2**: `kCommandGlyphScale` re-renderiza a cada paint e é lida de propriedade do app (seam de teste); teste do chevron usa centroide, não pixel a pixel.
- **D2/D3**: `SH_DialogButtonLayout=WinLayout` vale para todo `QDialogButtonBox`; `followApp` reage a cada `ApplicationPaletteChange` sem coalescer.
- A instalação ainda depende de `.deps/` (Qt 6.8.3, glib do sysroot, via `RUNPATH`/`LD_LIBRARY_PATH` do `scripts/run.sh`): é o SDK compartilhado do repositório, fora de qualquer worktree; só o prefixo portátil (`make-portable-prefix.sh`) a dispensa.
- `scripts/fidelity/build-libfm-overlay.sh` termina com erro ao linkar o teste avulso `tests/transfer` (`ExplorerFilePrompts::isTooLargeForTrash` indefinido em `tst_explorertransfercontroller`): anterior à w20; o overlay já está instalado antes desse passo e o CTest não usa esse alvo.
