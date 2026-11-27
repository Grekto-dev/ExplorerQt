# Integração da onda 12 (L2, L3, L4, L7, L5, L8, vmsum)

Autor: Grekto. Ramo `phase8/w12-int` (base `phase8/w11-ui`), mesclas `--no-ff` nesta ordem: L2 (de novo, `b3f4ec8`), L3, L4, L7, L5, L8, vmsum.
Índice dos documentos da onda: [message-boxes.md](message-boxes.md) §11 (L1/L2), [rename-inline.md](rename-inline.md) (L3), [net-errors.md](net-errors.md) (L4),
[transient-menus.md](transient-menus.md) (L7), [dialog-skin.md](dialog-skin.md) (L5), [dialogs-l8.md](dialogs-l8.md) (L8), [vm-w11-summary.md](vm-w11-summary.md) (medições),
[i18n-l6.md](i18n-l6.md) (catálogos).

## Conflitos de texto (todos aditivos)

* `pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt`: cada lote acrescentou fontes / `add_subdirectory`; ficaram as duas listas (`explorerfileprompts`, `explorerrenameprompts`,
  `explorerneterrors`, `explorerdialogskin`, `explorerframeddialog`, `explorerchooser`; `fileprompts`, `rename`, `neterrors`, `dialogskin`, `dialogs`).
* `tools/i18n/en_catalog.py`: blocos `add(...)` de cada lote, todos mantidos (o fim comum `])` obrigou a fechar o bloco anterior à mão a cada mescla).
* `pcmanfm/explorerstyle_nav.cpp` (`#include`), `pcmanfm/application.cpp` (`ExplorerTransient::install` do L7 e `ExplorerDialogSkin::install` do L5): ficaram os dois.
* `pcmanfm-qt_en.ts` / `_en_GB.ts`: lado `ours` a cada mescla e, no fim, regenerados (`lupdate` + `ts_merge_new.py` + `fill_en.py`): nenhuma mensagem nova ficou sem tradução.

## Convivência dos filtros (testada em `tests/w12int`, CTest `w12int-dpr-{1,2}`)

* Caixas do L2 (excluir / esvaziar Lixeira), L3 (renomear, extensão, em uso, acesso negado, mesclar) e L4 (erros de navegação / ejeção) são `ExplorerMessageBox`
  (motor L1, sem `QMessageBox`): o filtro do L5 não as veste (`isDressed` falso) e cada uma tem exatamente um `ExplorerDialogChrome`.
* `ExplorerFramedDialog` (L8) e um `QMessageBox` comum: uma só moldura (a do L8; a do filtro L1); um `QDialog` genérico continua vestido pelo L5.
* Contraste >= 4,5:1 medido em pixels, com a folha de estilo real do app (`explorerStyleSheet`), em claro e escuro, em texto, informativo, linhas de dados, título e botões das 11 caixas novas.

## Catálogos en / en_GB

Mensagens: en 1499 (481 sem tradução = texto-fonte já em inglês, herdado do upstream), en_GB 1499 (43 sem tradução); finalizadas: en 1018, en_GB 1456.
Antes da onda (4e0bcd8): en 1377 mensagens, 481 sem tradução.
