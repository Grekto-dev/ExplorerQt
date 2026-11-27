# Integração da onda 13 (w13-del, w13-ren)

Autor: Grekto. Ramo `phase8/w13-int` (base `phase8/w12-int` `9088c58`), mesclas `--no-ff` nesta ordem: `phase8/w13-del` (`e2a356a`), `phase8/w13-ren` (`b4234ea`).
Documentos de cada lado: [message-boxes.md](message-boxes.md) §M4 (w13-del), [rename-inline.md](rename-inline.md) e [dialogs-l8.md](dialogs-l8.md) (w13-ren).

## Conflitos e como foram resolvidos

* `pcmanfm/explorersafetext.h` (adicionar/adicionar): `w13-del` criou `explorersafetext.{h,cpp}` com `PCManFM::explorerSafeText()`; `w13-ren` criou um
  `explorersafetext.h` só de cabeçalho com `ExplorerSafeText::safeName()` (inline). Resultado: UM `explorersafetext.h` com as duas APIs e UMA implementação
  (`explorersafetext.cpp`, a de `w13-del`); `ExplorerSafeText::safeName` é um inline que chama `PCManFM::explorerSafeText`. Os chamadores dos dois lados
  ficaram como estavam (`explorerfileprompts.cpp`, `explorertransferdialog.cpp` usam `explorerSafeText`; `explorerrenameprompts.cpp`, `explorerchooser.cpp`,
  `explorerneterrors.cpp` usam `safeName`). Regra única: controles, quebras de linha e formatação bidi viram U+FFFD; ZWJ/ZWNJ ficam.
* `pcmanfm/explorertransferdialog.cpp` (conteúdo): os dois lados trocaram o `safeName` local por um delegado e incluíram o cabeçalho; ficou o de `w13-del`
  (`return PCManFM::explorerSafeText(name)`) e um único `#include "explorersafetext.h"`.
* `pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt`, `docs/fidelity/message-boxes.md`, `pcmanfm-qt_en.ts`, `pcmanfm-qt_en_GB.ts`, `tools/i18n/en_catalog.py`: o git
  mesclou sem conflito (cada lado mexeu em um trecho: `w13-del` em `explorersafetext.cpp` e `tests/delpaths`; `w13-ren` nos catálogos). Ficaram `explorersafetext.cpp`
  na lista do CMake e os dois conjuntos de testes (`delpaths`, `fileprompts`, `nav`; `rename`, `dialogs`, `neterrors`, `transient`). Os `.ts` foram conferidos
  contra `lupdate` + `ts_merge_new.py`: +0 mensagens, 1502 em cada (ver [i18n-l6.md](i18n-l6.md)).

## Teste de integração (`tests/w13int`, CTest `w13int-dpr-{1,2}`)

* `bothApisAreTheSameFunction`: `ExplorerSafeText::safeName` e `explorerSafeText` dão o mesmo resultado em nomes hostis; ZWJ fica, RLO vira U+FFFD, `<b>` passa como texto.
* `theRuleIsDefinedOnce`: só `explorersafetext.cpp` contém o teste de categorias (sem segunda cópia).
* `aLinkOverAFolderAsksTheTakenNameBoxWithTheUnifiedSafeName`: link para pasta renomeado sobre uma pasta (nome com RLO) NÃO mescla (caixa «Renomear Arquivo»,
  não «Confirmar substituição de pasta»), a caixa mostra o nome já limpo e nada muda no disco.
* `theDeleteBoxNamesAnItemThroughTheSameFunction`: as linhas da caixa de excluir/Lixeira não carregam bidi nem controles.
