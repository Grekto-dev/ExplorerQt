# Criar e renomear inline (lote L3)

Código: `pcmanfm/explorerrenameprompts.{h,cpp}` (lógica), ganchos mínimos em `mainwindow.cpp` (4 chamadas) e `view.cpp` (3 pontos), editor com o
visual medido em `explorerstyle_content.cpp` / `explorercontent.cpp`. Testes: `tests/rename/tst_rename.cpp` (`rename-dpr-1|1.5|2`,
`rename-textfit-*`). Medidas: `.state/p8/w8-ref/M-C/RESUMO.md` (VM Windows 11 pt-BR, 25–26/11/2026). As caixas usam o motor L1
(`explorermessagebox.*`, ver `message-boxes.md` §8).

## 1. O que o Windows faz e como está aqui

| Windows (MEDIDO, M-C) | Aqui |
|---|---|
| Novo > Pasta cria **na hora** `Nova pasta` e abre o nome em edição, tudo selecionado; 2ª `Nova pasta (2)`, 3ª `(3)` | `createAndEdit(Folder)`: `g_file_make_directory` (falha `EXISTS` → próximo número, atômico), depois `editWhenListed` espera a linha aparecer no modelo (sinais do modelo, 4 s) e chama `edit(index)` |
| Novo > Documento de Texto: `Novo(a) Documento de Texto.txt` (texto exato deste Windows, com “(a)”), 0 KB, só o nome selecionado sem `.txt`; 2ª `… (2).txt` | `createAndEdit(TextFile)`: `g_file_create` (O_EXCL). A seleção sem extensão é a do próprio editor da lista (arquivo) |
| Enter confirma; **Esc mantém o nome padrão** (o item já existe) | Esc é da lista (`RevertModelCache`, nada é renomeado nem apagado); Enter passa por `commitRename` |
| Caixa de edição 96×20 px, borda 1 px `#000` (claro) / `#fff` (escuro), fundo `#fff` / `#212121`, seleção `#0078D4` com texto branco a 4 px da borda | `explorerContentStyleSheet` (borda, fundo, seleção, 1 px de padding + 2 px do próprio QLineEdit) e `EditorFilter::fitWidth` (96 px mínimo, 20 px de altura, centrada na linha) |
| Caractere inválido `\ / : * ? " < > \|`: o caractere **não é inserido** (`a` `/` `b` → `ab`) e surge o balão em <0,4 s | `EditorFilter`: tecla recusada; texto colado/arrastado/IME é filtrado pela diferença (só o trecho INSERIDO: um nome que já tinha `:` no Linux o conserva) |
| Balão 417×46 px, borda 1 px preta, raio ≈5, texto preto 9 pt (linha 2 centralizada), seta de 13 px com o lado vertical em corpo.x+16, topo 18 px abaixo do editor, corpo.x = editor.x+34, sombra ≈5 px, ≈10 s, igual em claro e escuro | `NameBalloon` (janela `Qt::ToolTip` sem moldura, **nunca toma o foco**, `WA_ShowWithoutActivating`, 10 000 ms reiniciados a cada recusa). Sem espaço embaixo vai para cima com a seta para baixo (INFERIDO). Sem compositor: janela opaca com máscara |
| Mudar ou **remover** a extensão: caixa `Renomear` (Sim padrão / Não; Esc não fecha; o editor segue aberto no Não) | `extensionChangeBox` (perfil `Shell`, claro nos dois temas, Esc = nenhum). Só para arquivo que TINHA extensão e só se mudou (`.txt`→`.TXT` não pergunta; pasta nunca; dotfile não tem extensão; acrescentar extensão a quem não tinha NÃO pergunta: INFERIDO) |
| Arquivo para nome que existe: `Renomear Arquivo`, `Deseja renomear "A" como "B (N)"?` + `Já há um arquivo com o mesmo nome neste local.` Sim/Não | `renameExistsBox` (Shell + instrução azul 12 pt, quebra do texto em ≈326 px como no Windows). `B (N)`: primeiro livre a partir de 2 (um sufixo ` (k)` digitado é substituído: digitar `… (2).txt` com `(2)` ocupado sugere `(3)`, como medido). **Sim** renomeia para o sugerido com a mesma chamada sem substituição; **Não** volta ao editor |
| Pasta para pasta que existe: `Confirmar substituição de pasta` (mesclar) | `mergeFolderBox` + `startMerge`: o conteúdo da pasta é movido para a existente pelo motor de transferência (o diálogo de conflito dele pergunta antes de substituir QUALQUER coisa) e a pasta de origem só é removida se ficou vazia (`g_file_delete` recusa pasta cheia). Lacuna: o motor desenha UMA miniatura (a 2ª pasta vira texto sob «por este?») |
| Arquivo/pasta em uso: `Arquivo em Uso` / `Pasta em Uso` (482×227, Tentar novamente padrão / Cancelar = Esc; no Cancelar o editor segue aberto) | `inUseBox` (perfil `Confirm`). `processHolding` procura em `/proc` (processos do próprio usuário: cwd, exe, fds) o nome do programa para «aberto em X»; sem achar, usa o texto de «outro programa» |

## 2. Falhas do sistema de arquivos → caixas (mapeamento)

`renameEntry` / `createEntry` devolvem `Outcome` (`outcomeForErrno` e `outcomeForGError`, testados um a um):

| errno / GIO | Outcome | Caixa | Estado |
|---|---|---|---|
| `EEXIST`, `ENOTEMPTY`; `G_IO_ERROR_EXISTS/WOULD_MERGE/WOULD_RECURSE/NOT_EMPTY` | Exists | `Renomear Arquivo` (sugestão) ou mescla de pastas | MEDIDO |
| `EBUSY`, `ETXTBSY`, `EXDEV`; `G_IO_ERROR_BUSY` | InUse | `Arquivo em Uso` / `Pasta em Uso` | MEDIDO (o equivalente Linux do «aberto em outro programa»: pasta como cwd, ponto de montagem, mudança entre sistemas de arquivos) |
| `EACCES`, `EPERM`, `EROFS`; `G_IO_ERROR_PERMISSION_DENIED/READ_ONLY` | AccessDenied | criar: `Acesso Negado à Pasta de Destino` (MEDIDO em M-D, `Você precisa de permissão para executar esta ação`, Tentar novamente / Cancelar); renomear: `Acesso ao Arquivo Negado` / `Acesso à Pasta Negado` com o mesmo texto | texto MEDIDO, título do renomear INFERIDO. Cancelar encerra a edição (o nome volta) |
| `ENAMETOOLONG`, nome > 255 bytes; `G_IO_ERROR_FILENAME_TOO_LONG` | NameTooLong | `Renomear`: `O nome do arquivo é muito longo.` (OK; o editor segue aberto) | INFERIDO |
| `ENOENT`, `ENOTDIR`; `G_IO_ERROR_NOT_FOUND` | NotFound | `O item não foi encontrado. Verifique o local do item e tente novamente.` | INFERIDO (texto do Windows de memória) |
| `ENOSPC`, `EDQUOT`; `G_IO_ERROR_NO_SPACE` | NoSpace | `Não há espaço suficiente no disco para concluir esta operação.` | INFERIDO |
| `EINVAL`, nome vazio/`.`/`..`/com `/` ou NUL | InvalidName | o balão (o editor segue aberto); nome vazio cancela a edição | INFERIDO (o Windows não foi medido com nome vazio) |
| qualquer outra | Other | `Renomear` / `Novo` com a mensagem do sistema, OK | INFERIDO |

## 3. Segurança

- **Nunca sobrescreve.** Criar: `mkdir`, `O_EXCL` (`g_file_create`), cópia de modelo sem `G_FILE_COPY_OVERWRITE`. Renomear:
  `renameat2(RENAME_NOREPLACE)` em arquivo local; em sistema de arquivos sem a flag (`EINVAL`) um `lstat` recusa o destino (janela de corrida
  estreita, aceita e declarada) e o mesmo arquivo com outra caixa (`a`→`A`, sistema sem distinção) é permitido; fora do disco local
  `g_file_set_display_name` (falha com `EXISTS`). Um link simbólico pendente conta como nome ocupado (`NOFOLLOW`).
- Nomes `""`, `.`, `..`, com `/` ou NUL e com mais de 255 bytes são recusados antes de qualquer chamada (`../escape` não sai da pasta).
- **Nomes são bytes.** Um nome não UTF-8 que o usuário não alterou nunca é reescrito (Enter sem editar = nada acontece, comparado com o
  «edit name» da lista); ao alterar, o novo nome é UTF-8.
- Uma caixa nossa aberta (modal aninhado) não deixa a lista confirmar por trás (`busy_`); fechar o editor não confirma de novo (`closing_`).

## 4. Pontos de entrada

Barra de comandos «Novo» (`actionNewFolder`/`actionNewBlankFile`, Ctrl+Shift+N / Ctrl+Alt+N), menu de contexto da pasta «Novo» (pasta, arquivo em
branco e modelos: o submenu do libfm é religado, modelos criam `Novo(a) <tipo>.<ext>` — INFERIDO), «Renomear» de F2, da barra de ações e do menu de
contexto do arquivo (religado para o editor da lista), clique lento, perda de foco (confirma pelos mesmos testes). Painel lateral «Nova pasta»: cria
com o nome padrão; só abre o editor quando a pasta é a exibida (LACUNA: o editor da árvore lateral não existe).

## 5. Lacunas declaradas

- ~~Renomear vários itens segue o diálogo do libfm~~ — feito no w17 (§8). Renomear pelo painel lateral segue o diálogo do libfm.
- Balão para nome vazio/só espaços, nome reservado e tempo com digitação contínua: NÃO medidos.
- Caixa de extensão: 554×169 px contra 544×148 medidos (o perfil `Shell` do motor L1 tem 21 px a mais de enchimento; o motor não é editável neste
  lote). `Renomear Arquivo`: 339×195 contra 352×191 (a fonte Selawik é mais larga que a Segoe UI e o texto quebra em 3 linhas como no Windows).
- Mesclar pastas: só uma miniatura (ver §1).
- O editor da lista em modo ícones (`QTextEdit`) mantém a geometria da lista (a largura do texto só vale para os modos de linha).
- O anel de foco do 1º botão aparece sempre (lacuna do L1).

## 6. Verificação

`tst_rename` (62 casos, DPR 1 / 1,5 / 2; `RENAME_SHOTS=<pasta>` grava as capturas): regras de nome, mapeamento de erros, nunca sobrescrever
(arquivo, pasta, link pendente), criação numerada, editor aberto com o nome selecionado nos modos detalhes e ícones, Esc/Enter, balão
com cada um dos 9 caracteres (posição 34/18/13/16 px, 417×46, 10 000 ms, reinício, some pelo temporizador), colar, extensão (mudar/remover/Não/Sim),
nome existente (Sim/Não, nada sobrescrito, mescla), nomes não UTF-8, uso/permissão/outros por injeção de falha, menus de contexto reais, perda de foco,
claro = escuro (balão pixel a pixel; cores do editor), textfit (balão e 7 caixas em claro/escuro, fontes 120/150 %), inglês sem português.
`tst_content` (`renameEditorSelectsOnlyTheBaseNameAndHasAFocusBorder`, `renameEditorInIconModeKeepsExtensionAndHasBorder`) passou a esperar a borda
MEDIDA (`#000000` no claro); antes pinava o acento `#0078d4`, que era NÃO MEDIDO.

## 7. Onda 13 (`phase8/w13-ren`): achados da revisão da onda 12

- **A1 — link simbólico nunca mescla.** A mesclagem de pastas só vale para pasta REAL nos dois lados (`isRealDirectory`: `G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS`
  diz diretório). Um link (para pasta, para arquivo, pendente ou não) sobre um nome existente, ou uma pasta sobre um nome que é link, recebe a caixa
  «Renomear Arquivo» / «Renomear Pasta» (nome em uso, sugestão «nome (2)»), sem mesclar e sem substituir. `startMerge` repete a recusa. Antes, `info->isDir()`
  e `factsOf` (que seguem o link) chamavam a caixa de mesclar e `g_file_enumerate_children` enumerava o ALVO do link.
- **M3 — nomes são texto.** As caixas de renomear são `Qt::PlainText`; nome, holder (`/proc/<pid>/comm`), datas, tipo e mensagem GIO passam por
  `ExplorerSafeText::safeName` (`explorersafetext.h`, o mesmo do diálogo de cópia: controles, quebras e bidi viram U+FFFD). Propriedades (rótulos de
  título, local, objeto e valores) também são `PlainText`; `explorerneterrors` neutraliza o texto digitado, o local, o nome e a mensagem.
  Fica de fora (arquivo de outro lote): `explorerfileprompts.*` (M4, caixa de exclusão).
- **B3/B4.** `createEntry` recusa o nome que sairia da pasta («a/b», «..», NUL, > 255 bytes); um nome com mais de 255 bytes digitado no editor abre
  «O nome do arquivo é muito longo.» em vez do balão dos caracteres proibidos. Um item de modelo que não é achado no menu continua desligado (lacuna).

## 8. Renomear VÁRIOS itens (w17, `phase8/w17-boxes`)

Medição: `.state/p8/w17-ref/1-rename-multi/RESUMO.md` (Windows 11 pt-BR escuro, 15 cenários, a prova de qual original virou qual nome está nos `*-result.txt`). Código: `ExplorerRename::planBatchRename / batchBaseOf / commitRenameMany / editFocusedOfSelection` e o gancho em `EditorFilter::commit` (`explorerrenameprompts.*`); `MainWindow::on_actionRename_triggered`: hunk de 2 linhas (F2, a barra e o menu de contexto passam por ele). Testes: `tests/rename` (`batchNamesFollowTheMeasuredWindowsScenarios` = a tabela medida, `f2OnSeveralItems*`, `enterRenamesAll*`, `aNumberTakenOutside*`, `foldersOnlyTakeTheFirstFreeName*`, `anExtensionTyped*`, `aNameTooLong*`, `theMenuRename*`); RED: com o gancho desligado só o item em foco é renomeado.

**MEDIDO.** F2 abre o editor **só no item com o foco** (o último clicado; sem foco selecionado, o primeiro da lista), com o nome sem a extensão selecionado; os outros continuam selecionados e sem editor. Enter renomeia **todos** de uma vez, sem caixa nem progresso, e a seleção continua. Esc não renomeia nada. O nome digitado vira o nome-base de cada item (a extensão de cada um fica), na **ordem da lista, circular a partir do item em foco**. Se a seleção tem **2 ou mais ARQUIVOS com a mesma extensão**, **todos** os itens recebem « (n)», com um contador por extensão (as pastas contam à parte), a partir de 1; senão cada item toma o primeiro nome livre dele (`novo`, `novo (2)`, …). Um nome que existe **fora** da seleção é pulado, sem caixa («Arquivo já existe» nunca aparece nesses fluxos).

**INFERIDO (não medido; marcado como tal).** (1) Uma extensão digitada: o item em foco mantém a própria extensão; se o texto digitado a troca, a tira ou a acrescenta, **só esse item** é renomeado, pelo caminho de um item (com a pergunta «Renomear» da extensão) e os outros não são tocados. (2) Nome inválido: os caracteres `\ / : * ? " < > |` não entram no editor (o balão de sempre); um nome longo demais (> 255 bytes com o « (n)») recusa o lote INTEIRO antes de renomear qualquer coisa, com a caixa de nome longo, e o editor continua aberto. (3) Um nome ocupado por OUTRO item da própria seleção também é pulado (todo nome que existe conta como ocupado): nada é substituído e nenhum item precisa de nome temporário. (4) Uma falha de um item (em uso, acesso negado…): a caixa dele, como no renomear de um item; o lote **para** aí e o que já foi renomeado fica. (5) A seleção depois: os itens renomeados são selecionados de novo, com o foco no primeiro (o Windows mantém a seleção). (6) Seleções com itens em pastas diferentes (resultado de busca) ou fora do sistema de arquivos local: o caminho de um item, só o item em foco. (7) Digitar o mesmo nome que já tinha não renomeia nada.

**Segurança.** Nunca substitui: cada item passa por `commitRename` → `renameat2(RENAME_NOREPLACE)` (o plano evita os nomes existentes e a corrida que sobrar cai na caixa «Renomear Arquivo», que nunca substitui). **Desfazer não existe** neste app e não é prometido; o Windows também não pergunta antes (nada na medição), então **não há caixa de pré-visualização** — decisão: o que o usuário digita no editor é a pré-visualização e o resultado é determinístico (a tabela acima).

**Lacunas.** Nomes inválidos no meio do lote, extensões ocultas, desfazer e 30+ itens não foram medidos no Windows. Na captura offscreen as linhas selecionadas fora do foco saem no tom «inativo» porque a janela de teste não está ativa (o delegado da lista pinta o tom ativo numa janela ativa; não é desta mudança).
