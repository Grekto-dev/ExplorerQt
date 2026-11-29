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

## Correções da revisão independente da onda 26 (`phase8/w28-fix`)
Achados de `.state/p8/reviews/w26-review.md`, já integrados em `phase8/int`, corrigidos com teste (RED comportamental, depois GREEN). Arrastar e soltar: `docs/fidelity/drag-drop.md`, seção «Revisão independente da onda 26».

| Achado | Correção | Teste |
|---|---|---|
| DND-1 alta | análise linear dos URLs + cache por `QMimeData` + plano por pasta | `explorer-dnd`: 50 000 URLs, cada evento < 100 ms (CPU), análise feita uma vez |
| DND-2 alta | Lixeira / rede / celular voltam a ser aceitos (lista de esquemas); Lixeira move, o resto copia; `recent:` e desconhecidos recusados | `explorer-dnd`, `nav-ui`, `explorer-ui` (contrato do `eventFilter` restaurado) |
| DND-3 média | tabela de montagens com menos de 2 s e caminho real (links) antes de comparar; senão copia | `explorer-dnd`: dois `st_dev` reais (`/dev/shm` × disco), destino que é link para outra unidade, tabela velha |
| DND-4 média | «dentro dela mesma» também por caminho real (link para a origem / para algo dentro dela) | `explorer-dnd`: links para a origem, para uma subpasta, para o pai |
| DND-5 média | o Windows não confirma soltar na barra lateral: mantido; teste que de fato move, copia e cria link (trabalhos reais do libfm) | `nav-ui` |
| NAME-1 média | pasta temporária por `mkdtemp` ao lado do destino (nome imprevisível, 0700); remoção sem seguir links, só do que a própria chamada criou | `legacy-migration`: link plantado no nome antigo `<destino>.migrating-<pid>` |
| NAME-2 média | origem raiz que é link simbólico para uma pasta do próprio usuário é seguida UMA vez; links dentro da árvore não; o `Report` vai para o log (`qInfo`/`qWarning`: copiados, pulados, falhas, links seguidos, nomes não UTF-8) | `legacy-migration` |
| NAME-3 média | `launcher.{h,cpp}`: o texto é LGPL-2.1+ do upstream, o id passou a `LGPL-2.1-or-later`; `test_licenses.py` compara id e texto de cada arquivo (e `debian-copyright` cita os dois arquivos) | `license-headers` |
| NAME-5 média | o `.deb` declara `Replaces:` e `Conflicts:` com o pacote do nome anterior (sem `Provides:`: não é substituto direto, outros ids e binário); `Launcher::openFolder` reconhece o id novo **e** o antigo (`ExplorerLegacyMigration::isOwnDesktopId`) | `user-packaging-contract`, `legacy-migration` |

Baixas (NAME-6 e outras):
* **setuid/setgid/sticky** na migração: implementado (só os bits `0777` são copiados), teste `specialModeBitsAreNotCarriedOver`.
* **Nome não UTF-8** na migração: em vez de omitir, é copiado byte a byte (a enumeração agora é por `readdir`, nomes como bytes) e dito no log.
* **Teto de 256 MiB**: o comentário do `.h` dizia «a árvore maior fica onde está»; o teto é o **total de bytes copiados numa chamada** (configuração e dados juntos); o arquivo que passaria dele é pulado e listado em `skipped`, o resto é copiado. Comentário corrigido.
* **Não implementado, só documentado** (todas BAIXA): sem `fsync` antes do `rename` (queda de energia logo depois pode deixar arquivos vazios e a migração não repete); cópia síncrona no construtor do `Application` (sem teto de tempo nem de número de entradas, só profundidade 16); pastas `<destino>.migrating-XXXXXX` de execuções mortas não são limpas; DND-6 (pasta somente leitura aceita o soltar, o erro vem do libfm depois); DND-7 (rótulo sem elisão para nomes longos); WID-1/WID-2/WID-3 (larguras).
* **Não mexido de propósito**: a «Página do projeto» do Sobre (`https://github.com/Grekto-dev/ExplorerQt`) dá 404 até o repositório ser criado; o coordenador cria o repositório.
* **Limites conhecidos do DND-3**: a decisão olha a pasta onde cada origem está, não o próprio item (um item que é ponto de montagem é decidido pela pasta que o contém); com mais de 64 pastas de origem diferentes nada é resolvido no disco e a ação padrão é copiar.

