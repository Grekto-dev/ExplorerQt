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
