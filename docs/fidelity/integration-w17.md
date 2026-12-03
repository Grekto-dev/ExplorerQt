# Integração da onda 17 (`phase8/w17-int`)

Base `phase8/w16-icons` (`3bbcbbb`). Mesclas `--no-ff`, nesta ordem: `w17-robust`, `w17-attrs`, `w17-hover`, `w17-cosm`, `w17-boxes`.

## Conflitos e resolução
| Mescla | Arquivo | Resolução |
|---|---|---|
| robust, attrs, hover | nenhum | automática |
| cosm | `tools/i18n/en_catalog.py` | os dois lados acrescentaram blocos `add(...)` no mesmo ponto: mantidos os dois (o bloco `AttrJob` do hover/attrs fechado com `])` antes do bloco do cosm); `python3 -m py_compile` ok |
| cosm, boxes | `pcmanfm/translations/pcmanfm-qt_en.ts`, `_en_GB.ts` | lado `ours` e REGENERADOS (`lupdate -no-obsolete -locations none` → `ts_merge_new.py` → `fill_en.py`), sem edição manual |
| boxes | `tools/i18n/en_catalog.py` | automática (sem marcadores; `py_compile` ok) |

`pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt`, `explorerproperties.cpp`, `view.cpp`, `explorercontent.cpp` e `tst_hover.cpp` mesclaram sem conflito de texto; as duas listas de fontes/testes foram mantidas.

## Compatibilidade semântica conferida
- **Data da dica × coluna:** a dica do hover (`explorerInfoTipText`) usa `explorerDateText`, que o cosm fez chamar `explorerShortDateTime`: dica, coluna Data de modificação, painel de detalhes e diálogos mostram o mesmo texto (pt-BR `26/11/2026 19:45`, en-US `11/26/2026 7:45 PM`). `tests/w17int` fixa isso, e que a dica de pasta continua listando Pastas/Arquivos.
- **Menu de fundo da Lixeira:** só há UM rótulo de «Esvaziar Lixeira»: `interceptFolderMenu` (w14) acha a entrada do libfm pelo ponteiro e a renomeia; `relabelFolderMenu` (cosm) só mexe nas entradas tipadas (Novo, Colar, Selecionar tudo, Classificar por…, Ocultos, Propriedades), nunca na que o intercept já tratou. «Selecionar tudo» com a Lixeira vazia segue com o seu handler.
- **Páginas de erro:** o erro do trabalho de atributos recursivo usa o relatório do `explorerattrdialog`; as falhas por item de exclusão/cópia continuam na página de erro do `explorertransferdialog` (boxes). São fluxos distintos, sem página duplicada.

## Incompatibilidade encontrada no gate
`tst_hover::infoTipIsTranslated` (hover) tinha uma expectativa nova da dica de pasta cheia com a data pt-BR (`25/11/2026 21:26`) numa sessão em en-US; o cosm trocou as outras duas expectativas do mesmo teste para o formato do idioma (`11/25/2026 9:26 PM`). Não era regressão de código: a expectativa do hover fixava o comportamento que o cosm removeu de propósito; ajustada para `Date created: 11/25/2026 9:26 PM\nSize: 20 bytes\nFolders: sub\nFiles: f.txt`.

## Correções da revisão (onda 18, `phase8/w18-fix`)
Corrigidos: **B1** (a exclusão anotada de «muito grande para a Lixeira» só roda se a operação terminou sem cancelamento; a lista é um estado explícito `DeferredDeletes` e `reject()`, ABORT da página de erro, erro crítico e `op->isCancelled()` a descartam), **B2** (o item é guardado como (dispositivo, inode, mtime em ns, tipo) por `statx` sem seguir links antes da pergunta e só é excluído se ainda for o mesmo arquivo; senão o app avisa), **A1** (a dica da linha de caminho do relatório de atributos mostra o nome como texto), **H1** (nomes da dica de pasta cheia passam por `explorerSafeText`), **X1** (`hide()`+`show()` dentro do atraso reinicia o temporizador da janela de exclusão), **X2** (renomear vários em falha parcial mostra uma caixa do app com o item que falhou e os não tentados; nada é desfeito).

Limites conhecidos das correções: a conferência de identidade (B2) é feita antes de chamar a exclusão, não atomicamente com ela (sobra uma janela de microssegundos entre o `statx` e o `unlink`; excluir não segue links); um item sem caminho local só pode ser comparado pelo caminho. O `statx` da identidade roda na thread da interface (o item acabou de ser tocado pelo trabalho da Lixeira, então o sistema de arquivos respondeu). O caso «o 1º item falha e o 2º é muito grande» só é exercitado com a lista de uma fonte (o item da pergunta vem de `currentFile()` ou da fonte única).

## Lacunas conhecidas (BAIXAS da revisão, não implementadas)
| id | lacuna |
|---|---|
| H2 | hover: a soma recursiva reconverte `decodeName`→`encodeName` para montar o caminho dos subdiretórios; nome que não é UTF-8 vira U+FFFD, `opendir` falha e a pasta fica sem «Tamanho» (falha segura). |
| H3 | hover: em pasta com mais de 5000 entradas (ou lenta) os «primeiros 3 nomes» são os 3 menores entre os já lidos, não da pasta; a GUI espera até 100 ms por dica; a soma atravessa pontos de montagem (só o orçamento de tempo limita). |
| H4 | hover: `setFixedHeight`/`setStyleSheet` no `QTipLabel` global: se outra dica reaproveitar o rótulo (reuseTip) enquanto esta está visível, herdaria altura fixa/QSS. Não verificado em execução. |
| K1 | cosm: os itens do submenu de classificação do libfm são identificados pelo RÓTULO (inglês exato ou tradução do catálogo do libfm); duas fontes com a mesma tradução num idioma: ganha a primeira da tabela, e um rótulo que não bate fica sem relabel. Testado só em en/pt. |
| K2 | ~~cosm: `cosm-desktopwindow-syntax` roda `cmake --build` aninhado de dentro do ctest; pode colidir com um build/gate concorrente ou `ctest -j`.~~ Fechado no lote D (fase 8): o teste saiu junto com o código desktop que ele só verificava. |
| A2 | attrs: o modo novo é calculado do modo lido no `statx` e aplicado como valor absoluto (uma mudança de outro processo entre os dois é sobrescrita); um ARQUIVO com bind mount de outro ponto de montagem dentro da árvore não é checado por mount-id (só pastas são). |
| R1 | robust: `runningDir` é chaveado pelo TEXTO do caminho (`/a/b` e `/a/b/` são pastas distintas e furam o «uma por vez»); o limite por montagem depende da tabela estar lida. |
