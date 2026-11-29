# Integração da onda 27 (`phase8/w27-int`)

Quatro ramos da onda 26 escritos em separado, mesclados com `--no-ff` nesta ordem sobre `phase8/int` (`33cee270`):
`w26-name` (ExplorerQt, `~/.config/explorerqt`, migração, Sobre), `w26-widths` (largura da barra lateral e colunas por pasta, `folder-views.json` v2),
`w26-dnd` (arrastar e soltar, `pcmanfm/explorerdragdrop.*`), `w26-perf` (só `tools/perf` e `docs/perf`).

## Conflitos
Só `pcmanfm/translations/pcmanfm-qt_en.ts` e `pcmanfm-qt_en_GB.ts` (mesclando `w26-dnd`): lado `ours` e regenerados com `tools/i18n` (ver `i18n-l6.md`).
`CMakeLists.txt`, `settings.cpp`, `mainwindow.cpp`, `view.cpp`, `explorercontent.cpp`, `tests/CMakeLists.txt` e `en_catalog.py` mesclaram sozinhos.

## O que os ramos não sabiam um do outro
* `tools/perf/*` e `docs/perf/baseline.md` ainda diziam o nome antigo (binário, pasta de configuração, cache de ícones sob a pasta da organização): agora `explorerqt` e
  `~/.local/share/explorerqt/icons-windows`. O teste `naming-contract` guarda a lista mínima de arquivos que ainda citam o nome antigo (a migração, o seu teste, os documentos de origem).
* Nenhum teste dos ramos citava outro gerenciador de arquivos (`no-other-fm-names` passa).

## Integração semântica (`tests/w27int/tst_w27int.cpp`, CTest `explorer-w27int`; `tests/test_w27_origin.py`, `w27-origin-unified`)
`main()` planta, num HOME privado e **antes** de o aplicativo existir, um perfil do nome antigo (settings com tema escuro, ícones Windows, modo padrão e largura 236,
`folder-views.json` com colunas de uma pasta e modo «Extra grandes» de outra, `home.conf` 0600, o arquivo de transferência da pasta da organização e o cache de ícones), de modo que a migração do novo nome roda de verdade.

| | O que é verificado |
|---|---|
| a | `settings.conf`, `folder-views.json`, `home.conf` (0600), cache de ícones e `transfer-dialog.conf` estão em `~/.config/explorerqt` / `~/.local/share/explorerqt`; `WindowsIcons::cacheRoot()` lê exatamente ali; os stores de larguras e do Início usam o diretório do perfil novo; as pastas antigas ficam byte a byte iguais (cópia, nunca mover). Tema, ícones Windows, modo padrão, modo por pasta, colunas e largura da barra voltam; a janela abre com 236 px e a coluna Nome com 310 px. |
| b | O destaque e o soltar da barra lateral acertam na borda direita da largura **restaurada** (o ponto 14 px dentro dela é a árvore, o ponto logo depois da alça é a lista); mover por padrão, Ctrl copia; Detalhes, Ícones médios e Lista com a barra restaurada; arrastar o separador e, nos 300 ms do debounce, passar o arrasto pela barra (spring-load, auto-rolagem) e pela lista (auto-rolagem) não mexe no separador nem na coluna, e a largura escrita é a que o usuário escolheu. |
| c | Com a coluna Nome estreita (restaurada de disco), a pasta recebe o soltar sobre qualquer coluna visível; mesmo volume = mover, Ctrl = copiar; arquivo não é alvo; pasta dentro dela mesma é recusada. |
| d | O Sobre diz ExplorerQt 0.1.0, mostra os números de `explorerorigindata.h` e nenhum nome antigo; `w27-origin-unified` exige que `measured_at` seja descendente das quatro pontas e contenha os arquivos de cada lote. |
| e | Trocando o tema ao vivo com um arrasto em andamento e o Sobre aberto: o contorno do cartão muda (#585858 → #2b2b2b), o rótulo mantém #f9f9f9, a linha da lista e a da barra lateral mudam para #626262 (e voltam a #cce8ff), o Sobre repinta. |

## Um teste que a renomeação tornou instável
`explorer-chrome` (`inactiveTabsHaveNoFillAndActiveTabHasMeasuredCardWidth`) falhava **também isolado** (4 de 5 rodadas), não só sob carga: a pasta do teste vinha de `QTemporaryDir()`, cujo modelo começa com o
nome do aplicativo, e o título longo da aba (`explorerqt-XXXXXX`, sufixo aleatório) chega ao meio do cartão de 240 px, onde o teste amostra a cor do cartão: a amostra caía num pixel de letra do sufixo
(`#d2e5b2`, `#804255`, `#2e2f30` …). Com o nome antigo a mesma amostra caía sempre na mesma letra fixa. Correção só no teste: modelo fixo e curto (`tc-XXXXXX`); 6 de 6 passam. Nenhum código de produção mudou.
