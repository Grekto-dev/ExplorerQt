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
