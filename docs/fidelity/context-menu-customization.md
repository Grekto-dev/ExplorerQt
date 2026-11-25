# Personalização do menu de contexto

Pedido (Onda 5, item C): nas Opções de Pasta ▸ Geral, uma configuração para personalizar o menu de contexto (botão direito): janela
dedicada, reordenar, entradas e subentradas com comandos próprios, em quais tipos de arquivo aparecem, exportar/importar JSON. Os itens
padrão que o menu já tinha **não podem ser apagados, só reorganizados**.

Acesso: **Opções de Pasta ▸ Geral ▸ `Personalizar…`** (tooltip e nome acessível: «Personalizar menu de contexto…»). Vale tanto para o menu
clássico quanto para o moderno e para o fundo da pasta, os arquivos, as pastas e as unidades de «Este Computador».

## Módulos

| Arquivo | Papel | Depende de widgets? |
|---|---|---|
| `pcmanfm/explorermenuconfig.{h,cpp}` | **Modelo**: árvore de entradas, catálogo dos itens padrão, JSON versionado (`schemaVersion`), validação estrita, migração, normalização (reinsere os padrão), importação (mesclar/substituir), filtros (`matches`), expansão de comandos (`buildInvocation`), plano de ordem (`plan`) | não (só QtCore) |
| `pcmanfm/explorermenustore.{h,cpp}` | **Persistência**: `context-menu.json` na pasta do perfil, escrita atômica (`QSaveFile`), backup `.bak`, leitura tolerante, cache que enxerga mudanças do arquivo | não |
| `pcmanfm/explorermenuengine.{h,cpp}` | **Motor**: aplica o plano num `QMenu` (mesmas `QAction` dos itens padrão, só reordenadas), cria ações/submenus customizados, executa comandos | `QMenu`/`QAction` |
| `pcmanfm/explorermenueditor.{h,cpp}` | **Janela do editor** + diálogo de confirmação da importação | sim |
| `pcmanfm/explorercontextmenu.cpp` | ganchos pequenos: monta o mapa «id → QAction» e o contexto (seleção) e chama o motor | — |

Ganchos nos arquivos compartilhados (diffs mínimos): `View::prepareFileMenu/prepareFolderMenu` (menu moderno), `styleClassicFileMenu` /
`styleClassicFolderMenu` (menu clássico, **antes** do estilo, para que os submenus customizados recebam o mesmo estilo clássico),
`ExplorerComputerPage::buildContextMenu` (unidades e fundo de «Este Computador») e o botão em `explorerfolderoptions.cpp`.

## Modelo

Duas **superfícies**, cada uma com a sua árvore: `item` (arquivos, pastas e unidades selecionados) e `background` (área vazia da pasta e
de «Este Computador»). Cada nó é um `Entry`:

* `builtin` — item padrão (`id` do catálogo: `open`, `openWith`, `copyPath`, `sendTo`, `cut`, `copy`, `paste`, `delete`, `rename`,
  `properties`, `eject`, …, `extras` = «outros itens do sistema» como os do arquivador). Só `id`; **sem rótulo, sem comando**: não se
  renomeia nem se altera. Só existe na **raiz** (dentro de um submenu poderia sumir quando o submenu fosse filtrado).
* `custom` — comando: rótulo, ícone do tema, programa + argumentos (lista), pasta de trabalho, terminal, esperar, shell (desligado).
* `submenu` — rótulo, ícone, filtro e filhos (até **3 níveis**).
* `separator` — linha. Os separadores de fábrica (`sep.f1…`) podem ser movidos ou removidos; **os identificadores `sep.f<N>` são reservados**: uma entrada personalizada ou submenu que use um deles é renovada ao ler/normalizar (e a importação a recusa com a mensagem de id reservado), nunca remove o separador de fábrica (`aCustomEntryCalledLikeAFactoryDividerDoesNotRemoveIt`, `normalizingACustomEntryCalledLikeAFactoryDividerKeepsTheDivider`); separadores repetidos/nas pontas são
  colapsados na hora de montar.

Filtros (`custom` e `submenu`): `types` (`file`, `folder`, `drive`, `background`; vazio = todos os da superfície), `include`/`exclude`
(globs de nome `*.png` e de MIME `image/*`; o MIME vale também para os «ancestrais» do tipo), `minSelected`/`maxSelected` (0 = sem limite),
`contexts` (`classic`, `modern`). Semântica com vários itens: **todos** os itens precisam ter um tipo aceito e combinar com `include`;
**qualquer** item que combine com `exclude` esconde a entrada. No fundo da pasta «o item» é a própria pasta (a contagem de selecionados é 0).

Limites: arquivo ≤ 1 MiB, ≤ 500 nós, rótulo ≤ 128, ≤ 64 argumentos de ≤ 4096 caracteres, ≤ 64 padrões por lista (cada padrão ≤ 256 caracteres, ≤ 4 `*`, ≤ 16 `?`,
≤ 8 classes `[...]`), id `[A-Za-z0-9._:-]{1,64}` (âncoras `\A…\z`: um `\n` final não passa).

### Ordem: como os itens padrão ficam seguros

`plan()` recebe o arranjo que o menu **já tem** (ids dos itens padrão presentes, separadores, `extras`) e decide a ordem final:

1. **Ordem de fábrica** (a sequência de itens padrão e separadores de fábrica da raiz é a original): o arranjo existente é mantido
   (inclusive os ajustes por tipo, como «Abrir com» ao lado de «Extrair Tudo…» nos arquivos compactados) e as entradas customizadas são
   inseridas depois do item padrão que as precede na configuração (ou do mais próximo que existir naquele menu).
2. **Ordem do usuário**: a configuração manda; itens padrão que não se aplicam àquele menu (ex.: «Ejetar» num arquivo) simplesmente não aparecem.

Garantias, em camadas (qualquer uma sozinha já basta; a última é rede de segurança):

* `normalize()` — chamada ao carregar, ao importar, ao gravar e dentro de `plan()`: reinsere cada item padrão que falte (na posição de
  fábrica: logo depois do anterior da ordem de fábrica que exista), descarta duplicatas, ids desconhecidos e padrões aninhados em submenu,
  renova ids repetidos.
* `plan()` — nunca emite um item padrão da base duas vezes nem deixa de emitir um (acrescenta ao fim e registra aviso).
* motor — as `QAction` são **as mesmas** (nunca recriadas, renomeadas ou apagadas); uma ação que o plano não colocou volta ao fim do menu.
  Uma ação que não está na lista (a barra de ações do menu moderno desenha Recortar/Copiar/Renomear/Excluir) é deixada como está.

Com a configuração de fábrica o menu fica **bit a bit** como antes (o motor retorna sem tocar nele). No menu moderno a barra de ações
(Recortar/Copiar/Renomear/Excluir) continua onde estava; a ordem vale para os itens da lista.

## JSON

```json
{
  "schema": "win11-explorer-qt.context-menu",
  "schemaVersion": 1,
  "menus": {
    "item": [
      {"id": "open", "type": "builtin"},
      {"id": "sep.f1", "type": "separator"},
      {"id": "custom.1a2b3c4d5e6f", "type": "custom", "label": "Converter para &PNG", "icon": "image-x-generic", "enabled": true,
       "command": {"program": "/usr/bin/convert", "args": ["%f", "%d/%n.png"], "workDir": "", "terminal": false, "wait": false, "shell": false},
       "filter": {"types": ["file"], "include": ["*.jpg", "image/*"], "exclude": ["*.png"], "minSelected": 1, "maxSelected": 0,
                  "contexts": ["classic", "modern"]}},
      {"id": "custom.2b…", "type": "submenu", "label": "Mais ações", "filter": {}, "children": [ … ]}
    ],
    "background": [ … ]
  }
}
```

* **Validação estrita**: chave desconhecida, tipo errado, limite estourado, id repetido/reservado, item padrão desconhecido/repetido/aninhado,
  profundidade, placeholders inválidos… cada erro vem com o **ponteiro JSON** (`/menus/item/3/command/args/1`). Qualquer erro = nada é usado.
* **Versão**: `schemaVersion` maior que a atual é recusado («versão futura»). Versão 0 ou ausente (rascunho da pré-estreia: `menu` em vez de
  `menus`, `filter.selection{min,max}`) é **migrado** (aviso). Fica um encadeamento `migrate*` para as próximas versões.
* **Nada é executado ao importar ou carregar** (o teste `importNeverExecutesAnything` e a captura de importação conferem o arquivo-prova).
* Exportar: «Tudo» ou «só entradas personalizadas» (sem itens padrão e sem separadores de fábrica).

## Persistência

`<config>/win11-explorer-qt/<perfil>/context-menu.json`. Escrita atômica (`QSaveFile`: temporário + rename), o arquivo anterior **que ainda é válido** vira
`context-menu.json.bak` (um arquivo corrompido nunca substitui um backup bom: ele é guardado como `context-menu.json.corrupt`), validação antes de gravar (uma
configuração inválida não chega ao disco). Arquivo, `.bak` e `.corrupt` em **0600** e as pastas criadas em **0700**, qualquer que seja o umask. **Leitura tolerante**: arquivo ausente,
grande demais, malformado, inválido ou de versão futura ⇒ menu de fábrica + aviso (`qWarning` e faixa no topo do editor); o arquivo ruim
**não é apagado nem sobrescrito** até o usuário aplicar outra configuração (então ele é guardado como `.corrupt` e o `.bak` bom continua). Um arquivo válido ao qual faltem
itens padrão é reparado ao carregar. O cache (`ExplorerMenuStore::current()`) compara tamanho/horário do arquivo: «Aplicar» vale para o
próximo menu de **todas** as janelas, sem reiniciar. A geometria do editor fica em `context-menu-editor.conf` na mesma pasta.

## Execução e segurança dos comandos

* **Nada executa enquanto o menu é construído** nem ao abrir o menu: só a ação `triggered` chama `ExplorerMenuEngine::run`. Tudo de que o
  comando precisa (seleção, pasta) é copiado para a ação na construção.
* **Programa + lista de argumentos, sem shell.** `QProcess::startDetached` (ou `QProcess::start` com «esperar») recebe `argv` pronto: um
  nome de arquivo com espaço, `;`, `$(…)`, crases, aspas, quebra de linha, `-rf`, `*` chega **como um único argumento literal**
  (teste com arquivo-prova e armadilha `PWNED` que nunca aparece).
* **Marcadores**: `%f` caminho do primeiro item · `%F` caminhos de todos · `%n` nome · `%N` nomes · `%d` pasta exibida · `%p` pasta do
  primeiro item · `%u` URL · `%U` URLs · `%%` um `%`. `%F/%N/%U` exigem ser um argumento sozinho (viram vários argumentos); os outros
  podem estar dentro de um argumento (`--out=%d/x`), mas continuam um `argv` só. **O programa nunca pode ter marcador** (um caminho nunca vira
  o executável). Pasta de trabalho: caminho absoluto, `%d` ou `%p`; vazia = a pasta exibida.
* **Nomes que não são UTF-8**: o Qt não consegue repassar bytes arbitrários num `QString`; a conversão perderia o nome. O motor **recusa**
  (mensagem visível) em vez de agir sobre outro arquivo (`lossy`/`U+FFFD`).
* **Shell** (`shell: true`, desligado por padrão, marcado «perigoso» no editor com aviso em vermelho e `[SHELL]` na importação): o texto do
  campo «Programa» vira um script de `/bin/sh -c '<script>' sh <args…>`; os arquivos chegam em `$1`, `$@`… como **parâmetros posicionais**,
  nunca dentro do texto. O texto do script **não** recebe marcadores.
* **Terminal**: usa o emulador configurado (Preferências ▸ Avançado), `-e` (ou `--` para gnome-terminal/tilix/kgx/ptyxis; `-x` para xfce4-terminal/mate-terminal/terminator, cujo `-e` aceita um único texto; o lxterminal só tem essa forma e é **recusado** com mensagem) e um **script fixo**
  sem texto do usuário (`"$0" "$@"; … read`) para a janela esperar Enter; o comando segue como argumentos.
* **Erros**: programa não encontrado/sem permissão, pasta de trabalho inexistente, marcador sem item, terminal não configurado, falha de
  início, e (com «esperar») código de saída ≠ 0 com a saída do comando ⇒ caixa **não bloqueante** (`show()`, nunca `exec()`).
* **Importação**: o arquivo é validado primeiro; se for válido abre o diálogo de confirmação com o resumo, o **AVISO**, a lista de **todos os
  comandos** (local, rótulo, linha de comando; os de shell em vermelho) e a caixa «Entendo que estes comandos poderão ser executados…», sem a
  qual o botão **Importar** fica desligado. Modos **Mesclar** (acrescenta; ordem dos padrão fica; ids renovados em colisão) e **Substituir**
  (usa o arquivo; os padrão continuam). A importação só altera a cópia de trabalho do editor (desfazível) — nada vai ao disco antes de Aplicar.

## Janela do editor

* Janela de **nível superior independente e não modal** (como Propriedades): o diálogo de Opções continua utilizável, dá para aplicar e testar o
  menu numa janela do gerenciador sem fechar o editor; uma só instância (`showFor` reergue a aberta). Sem pai ⇒ aparece na lista de janelas.
* Sem moldura do WM; cantos arredondados pelo **helper existente** `explorerwindowshape` (compositor provado ⇒ translúcida com cantos
  suavizados; senão máscara; `EXPLORER_MENUEDITOR_CHROME=plain|mask|translucent` para diagnóstico). Redimensionável (bordas via
  `startSystemResize`, mínimo 760×520 que cresce com a fonte), arrastar pela barra de título, duplo clique maximiza, geometria lembrada.
* Claro/escuro (`ExplorerAnimation::darkMode`), nomes de objeto estáveis, nomes acessíveis, tooltips, mnemônicos, ordem de Tab.
* Árvore com **cadeado** nos itens padrão; arrastar e soltar (o Qt **não** move: a árvore só informa o destino e o editor aplica a regra do
  modelo, então mouse e botões obedecem as mesmas regras); **Subir/Descer/Recuar/Avançar**, **Adicionar entrada/submenu/subentrada/
  separador**, **Duplicar**, **Remover** (desligado e sem efeito para padrão), **Desfazer/Refazer** (até 200 passos, cada edição de campo é
  um passo), **Restaurar padrão…** (confirma), **Importar…**, **Exportar…**, **OK/Cancelar/Aplicar** (Cancelar pergunta se há alterações).
* Painel de propriedades: rótulo, ícone, ativada, programa, argumentos (um por linha; `\n` e `\\` escapam), pasta de trabalho, terminal,
  esperar, shell, tipos, «somente para», «nunca para», mínimo/máximo, clássico/moderno; **validação ao vivo** (linha da árvore em vermelho
  com ⚠, mensagem no painel; **Aplicar/OK ficam desligados** enquanto houver problema).
* Aba **Pré-visualização**: Arquivo/Pasta/Unidade/Fundo × um/vários × clássico/moderno × nome de exemplo (o MIME vem da extensão),
  calculada pelo **mesmo `plan()`** do menu real.
* Teclado: Alt+↑/↓ mover, Alt+←/→ nível, Ctrl+Z/Y desfazer/refazer, Ctrl+N nova entrada, Ctrl+D duplicar, Delete remover, Ctrl+S aplicar, Esc cancelar.

Teclas e botões são as mesmas operações públicas (`moveEntry`, `addEntry`, `removeSelected`, …) que os testes chamam.

## Segurança: modelo de ameaça e mitigações

**Modelo.** O arquivo `context-menu.json` e os arquivos importados são **código em potencial**: uma entrada é um programa que roda com as permissões do usuário
quando ele a aciona. Adversários considerados: (a) quem entrega um JSON «de presente» (importação); (b) um nome de arquivo hostil na pasta exibida ou na seleção
(`-rf`, `--help`, `;`, `$(…)`); (c) um arquivo plantado na pasta exibida (o diretório de trabalho padrão); (d) texto que mente sobre o que faz (rótulo que imita um item
padrão, caracteres de direção de texto, miolo escondido por elisão); (e) outro processo/janela que reescreve o arquivo; (f) leitura do arquivo por outros usuários.
Fora do modelo: quem já escreve na conta do usuário (ele edita o arquivo, o `PATH` ou o programa-alvo diretamente) e o conteúdo do programa chamado.

| # | Ameaça | Mitigação | Teste que a prova |
|---|---|---|---|
| 1 | `%n`/`%N` entregam `-rf`, `--help`, `-write` como **opção**, `+!cmd` como comando do vim/ex, `@arq` como arquivo de opções do gcc/javac/ld | **Todo** nome (`%N`, e `%n` quando começa o argumento) sem `/` recebe `./` na frente (`./-rf`, `./+!cmd`, `./@arq`: o mesmo arquivo, nunca opção/comando); a opção do próprio usuário (`--out=%n`) não é tocada e os caminhos (`%f`, `%F`) já começam por `/`. Vale no modo shell (parâmetros posicionais) e em argumento composto que **começa** pelo marcador (`%n.bak` → `./-x.bak`). Consequência assumida: o programa vê `./nome` e não `nome`; quem quer o caminho completo usa `%f`. Decisão: prefixar, e não recusar, porque o arquivo continua utilizável. (`buildInvocation`) | `dashNamesAreSafeInTheArgumentList`, `aRealProcessNeverSeesAFileNameAsAnOption` (executável-prova que classifica cada argumento: `-…` = `OPT:`, `+…` = `CMD:`, `@…` = `RSP:`; nomes `-rf`, `+!cmd`, `@opts`) |
| 2 | Programa **relativo** com `/` (`./x.sh`, `bin/x`): validado contra a pasta do aplicativo, executado depois do `chdir(pasta exibida)` | Só **caminho absoluto** ou **nome simples** (procurado no `PATH`). `checkCommand` recusa o relativo na validação, na importação e no editor (ponteiro `/command`); o motor procura o nome só nas entradas **absolutas** do `PATH` (uma entrada `.` ou vazia é **ignorada**: nomearia a pasta exibida) e resolve para caminho **absoluto** antes de iniciar; recusa de novo o que ainda for relativo. **Com «executar em terminal»** o programa do usuário vai dentro do script fixo do emulador (`"$0" "$@"`), onde o shell o procuraria no `PATH` a partir da pasta exibida: ele é resolvido para caminho absoluto **antes** de ser embrulhado (`run`) e `wrapInTerminal` recusa um programa que não seja absoluto. O texto do modo shell é script, não caminho. | `relativeProgramsWithASlashAreRefused`, `aScriptPlantedInTheShownFolderIsNeverExecuted` (planta `./x.sh` e `bin/x` na pasta exibida **e** na do aplicativo: nenhum roda), `aRelativePathEntryCannotSmuggleInThePlantedScript`, `wrapInTerminalRefusesAProgramThatIsNotAbsolute`, `aTerminalCommandCannotRunAScriptPlantedInTheShownFolder` (emulador-prova + script plantado; `PATH` com `.`, entrada vazia no começo e no meio; controle: o programa legítimo ainda roda) |
| 3 | Rótulo/comando que mente: U+200E/F, U+202A–202E, U+2066–2069, U+061C, U+2028/9, U+200B–D, U+FEFF… | Rótulo, programa, argumentos, pasta de trabalho, ícone e padrões **recusam** controles C0/C1, DEL, caracteres de **formato** (Cf), separadores de linha/parágrafo, substitutos soltos e alguns «brancos» (U+115F/1160/3164/FFA0/2800…). Quebra de linha e tab só em argumento e em texto de shell (script multilinha). ZWJ/ZWNJ em rótulo (emoji composto) é recusado: custo aceito. | `invisibleAndBidiCharactersAreRefusedEverywhere` (26 pontos de código × 7 campos), `ordinaryLayoutWhitespaceAndUnicodeTextStaysAllowed`, `importOfAFileWithABidiLabelIsRefusedWithItsPointer` |
| 3b | A confirmação da importação esconde o miolo (elisão) | A lista continua resumida (elide **à direita**, dica curta) e abaixo há um **painel com cada comando por inteiro**: quebra de linha em qualquer ponto, rolagem, programa, **um argumento por linha**, pasta, terminal/esperar, tipos, «só para»/«nunca para», seleção mín–máx e a linha de comando equivalente. **Destaques**: caracteres fora do ASCII (amarelo), quebras de linha/tabs/controles como escapes visíveis (`\n`, `\x1b`, `\u{202e}`; vermelho) e linhas longas (> 200 caracteres) com aviso. `[SHELL]` aparece também para interpretador com código embutido (`sh/bash/zsh/dash -c`, `su -c`, `python -c`, `perl -e`, `ruby -e`, `node -e/-p/-pe/--eval[=]/--print[=]`, `php -r`, `awk` com `system(`/`getline`/pipe, `find -exec/-execdir/-ok/-okdir`, `ssh host comando`, atrás de `env` (inclusive `env -S "sh -c …"`), `sudo`, `nohup`, `timeout`…). **É mitigação por heurística, não garantia**: não cobre tudo (o comando `e` do `sed`, `make`, qualquer script do usuário); o painel mostra o comando inteiro e a caixa «Entendo…» é o que protege. A linha de uma coluna escapa controles (`$'…\n…'`). | `importReviewShowsTheWholeCommandNotJustItsEnds`, `interpretersRunningInlineCodeAreMarkedAsShell`, `theDisplayedCommandLineEscapesWhatCouldForgeIt` |
| 4 | Rótulo igual ao de item padrão (Excluir, Colar…) para enganar | **Recusa** pelo **esqueleto de confusáveis** (UTS #39 simplificado, `labelKey`): caixa, espaços, pontuação, acentos, `&`, largura total e formas de compatibilidade são ignorados; `I`, `i`, `1`, `|` e `l` são a mesma letra (em caixa alta o `i` é um `I` maiúsculo, que não se distingue do `l`), `O` e `0` também; `rn` lê-se `m` e `vv` lê-se `w`; letras cirílicas, gregas e armênias que parecem latinas viram a latina. O resultado não pode ser igual ao de um item do catálogo (pt-BR, traduções e os nomes em inglês): `CoIar`, `Co1ar`, `C0lar`, `Renornear`, `Excluir` com U+057D… são recusados. Escolhido recusar em vez de marcar a entrada no menu real: a marca teria de existir nos dois estilos de menu (e mudaria o desenho de todo menu com entradas personalizadas); a linha de comando completa já aparece na dica da entrada. **Resíduo assumido**: é uma lista de semelhanças desenhadas, não uma prova; um alfabeto raro ou uma fonte específica ainda pode produzir um sósia que o esqueleto não cobre. «Excluir tudo» continua permitido. | `labelsThatImpersonateAStandardItemAreRefused` (recusados: os literais, `CoIar`, `Co1ar`, `Co|ar`, `C0lar`, `COIAR`, `Renornear`, `Exc1uir`, `ExcIuir`, `Pr0priedades`, cirílico `г`, armênios U+057D/U+0578; aceitos: 6) |
| 5 | ReDoS / congelamento por glob (`*a*a*a*…*z`) | Matcher **próprio** (`*`, `?`, `[abc]`, `[a-z]`, `[!x]`, `\x`; sem regex): percurso de dois ponteiros que lembra só a última `*`, O(nome × padrão). Validação: ≤ 4 `*`, ≤ 16 `?`, ≤ 8 classes, ≤ **64** caracteres (≤ 128 para tipo MIME, que chega a ~75). O pior caso que sobra é polinomial, então há um **orçamento por menu**: cada passo do matcher e cada caractere dobrado gasta de um saldo de 2 000 000 + 8 000 por item selecionado, repartido entre todas as entradas daquele menu; o nome (e os MIME) de cada item é dobrado **uma vez** por entrada, não uma vez por padrão. Estourado o saldo, a entrada é **ocultada** (falha fechada) e o `plan()` avisa; **depois do estouro as demais entradas com filtro são ocultadas na hora**, sem compilar, percorrer a seleção nem dobrar nomes (custo constante: o laço de `exclude` também sai no ato). Padrões compilados uma vez e guardados (cache por thread). Os filtros aparecem na confirmação. | `aCatastrophicGlobFinishesInMilliseconds` (nomes de 24 a 60 000 caracteres), `globLimitsAreEnforced`, `globSemanticsAreUnchanged`, `manyItemsTimesManyPatternsStaysFast` (20 000 itens × 65 padrões), `hostileGlobFiltersAgainstManyLongNamesFinishInMilliseconds` (64+64 padrões × 5000 itens de 255 caracteres), `afterTheBudgetIsSpentTheExcludeLoopsLeaveImmediately` (400 filtros só-`exclude` depois do estouro, 5000 nomes de 255 caracteres: < 100 ms; antes 33 s), `aPatternOverTheNewLimitIsRefusedButMimeTypesStillFit` |
| 6 | Cada clique direito montava contexto (MIME) para **todos** os arquivos | `changesMenu()`: com a configuração de fábrica nada é construído; o MIME só é consultado se algum filtro pede (`filtersByMime`) e cada tipo é expandido **uma vez por menu**; acima de **5000** itens as entradas personalizadas (que dependem de cada arquivo) ficam de fora naquela seleção e os itens padrão seguem a ordem configurada. | `theFactoryConfigurationBuildsNoContextAtAll` (clique direito real), `aHugeSelectionDoesNotFreezeTheMenu` (50 000 arquivos) |
| 7 | `context-menu.json` legível/gravável por outros | 0600 (arquivo, `.bak`, `.corrupt`), pastas criadas em 0700. Um arquivo antigo mais aberto (0664) é apertado para **0600 na leitura** (`load`), e a pasta para **0700** quando é gravável por grupo/outros (sem o bit sticky; uma pasta 0755 não é mexida: ninguém além do dono grava nela). Arquivo de outro usuário (**também para o administrador**: dono ≠ uid efetivo), **link simbólico** (também o pendente), pipe/dispositivo/pasta no lugar do arquivo, ou que não deu para apertar e é gravável por outros, é **recusado** com aviso e o menu padrão fica em uso. O arquivo é aberto **uma só vez** com `O_NOFOLLOW|O_NONBLOCK` e dono, tipo, tamanho, `fchmod` e a leitura usam esse mesmo descritor (sem janela entre verificar e ler; um pipe não trava a interface). Aplicar também recusa gravar «através» de um link e não espera um pipe; a cópia de segurança e a impressão digital do editor leem pelo mesmo caminho seguro. Resíduos: o conteúdo de um 0664 gravado pelo grupo *antes* do aperto é apertado e **aceito** (só vale daqui para a frente); a pasta é conferida por caminho e só a imediata; a gravação (`QSaveFile`) é por caminho, então quem escreve na pasta (já 0700/recusada) ainda pode trocar o arquivo entre o `lstat` e a gravação. | `theFileIsPrivateWhateverTheUmask` (umask 022, 002, 000), `aWiderExistingFileIsTightenedOnTheNextSave`, `aWideExistingFileAndFolderAreTightenedWhenLoaded` (0664 + pasta 0775), `aLinkAsTheStoredFileIsRefusedAndItsTargetIsLeftAlone`, `aPipeAsTheStoredFileDoesNotBlockTheGui`, `aFileOfAnotherOwnerIsRefusedEvenForRoot` (como root de um espaço de usuário) |
| 8 | «Só personalizadas» + **Substituir** perdia as divisórias; entrada depois de divisória aparecia antes | `importInto(Replace)` de um documento **sem layout** (nenhum item padrão nem divisória de fábrica) parte da disposição de fábrica; um documento completo em que o usuário **removeu** divisórias continua sem elas. `plan()`: no modo ordem de fábrica a divisória de fábrica avança o cursor, então a entrada que o usuário pôs **depois** dela aparece depois. Prévia e menu real usam o mesmo `plan()`. | `onlyCustomExportThenReplaceKeepsEveryFactoryDivider` (as 7 divisórias do menu de itens e as 5 do fundo), `aDividerTheUserRemovedStaysRemovedOnAFullImport`, `aCustomEntryAfterADividerShowsUpAfterIt` (inclui o `QMenu` real) |
| 9 | `$` casa antes de `\n` final | `\A…\z` em id, separador de fábrica, ícone, MIME e exibição. | `idsAndIconsWithATrailingNewlineAreRefused` |
| 10 | Editor aberto antes do diálogo modal ficava bloqueado ao reabrir as Opções | `showFor` reparenta (janela transiente) o editor existente ao diálogo modal atual (esconde, troca o pai transiente, mostra) e o devolve à frente quando o diálogo fecha. | `anEditorOpenedBeforeTheModalDialogIsReparentedWhenTheDialogReopens` (cliques reais), `openedFromAModalDialogItIsNotBlockedAndOutlivesIt` |
| 11 | Backup ruim e edição concorrente | Só um arquivo válido vira `.bak`; o inválido vai para `.corrupt`; falha ao copiar **falha o Aplicar** (nada é gravado). O editor guarda a **impressão digital** (SHA-256 do conteúdo) do arquivo ao abrir/aplicar e, se mudou no Aplicar, pergunta: **Recarregar** (descarta as edições), **Sobrescrever** ou **Cancelar**. A configuração mostrada e a impressão digital vêm da **mesma leitura** (`ExplorerMenuStore::snapshot()`), e depois de gravar vale a impressão digital dos bytes gravados: uma escrita externa entre duas leituras não é mais registrada como já vista. | `aCorruptFileNeverReplacesAGoodBackup`, `aFailedBackupFailsTheSaveAndLeavesTheFileAlone`, `theFingerprintSeesAnotherWriter`, `aFileChangedBehindTheEditorIsNotOverwrittenSilently`, `theEditorShowsTheFileItFingerprinted` (conteúdo trocado com mesmo tamanho e mesmo mtime: o cache não percebe, a impressão digital sim) |
| 12 | `xfce4-terminal`/`mate-terminal`/`terminator`/`lxterminal` e `-e` com texto | `-x` + argv para os três primeiros; lxterminal recusado com mensagem. | `everyKnownEmulatorReceivesAFormItUnderstands` (emuladores-prova que imitam o `-e`/`-x` reais) |
| 13 | «Esperar»: stdin aberto, saída sem limite, `QProcess` vazado | stdin = `/dev/null`; só a **cauda** (16 KiB) da saída é guardada; o processo é apagado ao terminar ou ao falhar ao iniciar. | `aWaitingCommandSeesEndOfInputAndIsReported`, `aNoisyWaitingCommandDoesNotGrowTheMemoryOfTheApplication` (64 MB de saída, RSS) |
| 14 | Um erro de validação descartava o arquivo **inteiro** (programa relativo de versão antiga, rótulo igual a item padrão, glob grande demais…) | A leitura do arquivo do próprio aplicativo é **tolerante por entrada** (`parseJson(json, lenient=true)`): a entrada inválida (ou o submenu, ou só o filho) fica **desativada** (continua na lista para o usuário corrigir no editor) e a faixa do editor diz qual entrada e por quê; o resto do arquivo e os itens padrão ficam. Continuam recusando o arquivo todo: JSON inválido, estrutura errada, versão futura, entradas demais. A **importação** continua tudo-ou-nada (o usuário está olhando o resultado). Aplicar com uma entrada inválida ainda é recusado até corrigi-la ou removê-la. | `oneInvalidEntryDoesNotDiscardTheWholeFile` (`./x.sh`, rótulo «Abrir», filho inválido de submenu), `aFileThatIsNotStructurallyValidIsStillRefusedWhole` |

**Resíduos conhecidos.** Espaços não-ASCII comuns (NBSP, U+3000) e letras de outros alfabetos continuam permitidos e são só **destacados** na confirmação. A heurística
de interpretadores é mitigação e não cobre tudo (o `e` do `sed`, `make`, scripts do usuário…): por isso a confirmação mostra o comando inteiro e exige a caixa «Entendo…». O
aplicativo nunca executa nada ao carregar/importar; quem aciona uma entrada importada continua responsável por ela.

## Decisões e limites conhecidos

* Itens padrão só na raiz e sem «esconder»: foi a leitura do pedido («não podem ser apagados, apenas reorganizados»). Esconder um item
  padrão exigiria uma decisão do usuário e fica de fora.
* Dois menus por superfície compartilham **uma** árvore (clássico e moderno); `contexts` filtra só as entradas customizadas. No moderno a
  barra de ações não é reordenável.
* O menu da barra lateral (árvore de pastas) e o da área de trabalho (inexistente neste build) não são personalizáveis.
* A exportação «só custom» não guarda **onde** cada entrada ficava em relação aos padrão: ao mesclar, entram no fim da raiz. Com **Substituir**, um arquivo sem nenhum
  item padrão nem divisória de fábrica (a exportação «só personalizadas») parte da disposição de fábrica (com as suas divisórias) e põe as entradas depois dela.
* Nomes de arquivo não UTF-8 são recusados pelos comandos (limite do Qt, ver acima).
* Sem tradução: os textos novos estão em pt-BR (idioma-fonte do aplicativo), como os demais diálogos de Opções.
* Ajuste colateral em `explorerfolderoptions.cpp` (a aba Geral tem altura fixa): o rótulo «Limpar arquivos e buscas recentes do
  aplicativo» perdeu «do aplicativo» (agora no tooltip do botão) para liberar uma linha ao botão `Personalizar…`, empilhado sobre
  `Restaurar Padrões`. O ramo w5-small também mexe nessa aba: resolver o espaço junto na integração.

## Testes

`tests/ctxmenucfg/` (CTest `menu-config-model`, `menu-config-security`, `menu-config-engine`, `menu-config-editor`, `menu-config-editor-dpr15/dpr2`) e o caso
`menuEditor` de `tests/textfit` (matriz DPR 1/1,5/2 × fonte 100/120/150 %, claro/escuro, 7 idiomas; inclui o editor com comando/shell/fundo
e o diálogo de importação).

## Evidência

Verificação (build duplo, ambiente privado `HOME/XDG/TMPDIR`, offscreen, barramento DBus inválido, overlay libfm do p6-integration):

* CTest nos dois conjuntos de ícones (`EXPLORER_ICON_THEME=clean` e só-Fluent): `menu-config-model` (50), `menu-config-engine` (18),
  `menu-config-editor` (28, + variantes DPR 1,5 e 2), `menu-config-integration` (9, MainWindow + menus reais do libfm),
  `explorer-ctxmenu*`, `explorer-folder-options`, `textfit-dpr{1,1.5,2}-font{1,1.2,1.5}` (inclui `menuEditor`), `explorer-computer*`,
  `explorer-props*`, `explorer-windowshape*`, `explorer-navmenu*`, `explorer-p8int*`, `bars-*`.
* Mutação: retirar a linha que reinsere um padrão em `normalize()` faz 5 testes de `tst_menuconfig` falharem.
* Capturas no aplicativo real (Xephyr próprio, HOME/XDG/DBus privados, fixture e configuração semeada, claro e escuro): menu clássico do arquivo
  com «Registrar nome (imagens)» e o submenu «Ferramentas» aberto no mesmo estilo; Opções de Pasta ▸ Geral com «Personalizar…»; janela do editor
  (propriedades de um comando, pré-visualização, escuro); diálogo de importação com o aviso, a lista de comandos (o de shell em vermelho) e
  «Importar» desligado até marcar a caixa. Achado na captura: o editor, aberto de dentro das Opções (modal), ficava bloqueado atrás delas;
  agora é janela filha do diálogo enquanto ele existir e vira independente quando ele fecha (teste
  `openedFromAModalDialogItIsNotBlockedAndOutlivesIt`).
* **Integração (onda 5, `phase8/w5-int`)**: a «janela filha» era um filho QObject do diálogo e **derrubava o aplicativo ao fechar as Opções com
  o editor aberto** (o editor herdava o proxy de folha de estilo do diálogo, cujo estilo-base o diálogo apagava; SIGSEGV em
  `QWidget::isActiveWindow` no primeiro evento depois do OK; reproduzido no aplicativo real em Xephyr). Agora o editor é uma janela de nível superior
  **transiente** das Opções (`QWindow::setTransientParent`: isenta do bloqueio da janela modal, sem herdar estilo/folha de estilo nem depender do
  ciclo de vida do diálogo) e volta para a frente quando o diálogo fecha. Testes: `generalPageKeepsEveryControlWhole_andCustomizeOpensTheMenuEditor`
  (botão real das Opções ▸ editor, clique real, OK, o editor sobrevive) e `openedFromAModalDialogItIsNotBlockedAndOutlivesIt`.
