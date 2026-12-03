<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Depuração 6 — achados do QA 2 (w41): o que foi corrigido, o que é desenho, o que fica para decisão

Fonte: `.state/p8/w41-qa2/INDEX.md` (app instalado 0.2.0-a261550). Cada item foi confirmado no código do ramo `phase8/w42-qa` antes de mexer.

## Corrigido (com teste que falha sem a correção)

| Item | Causa | Correção | Teste |
|---|---|---|---|
| F1 Ordenar por Tipo | o libfm compara a descrição do mime; a coluna mostra `explorerTypeText` | `ExplorerFolderProxy::lessThan` compara o texto da coluna (cache por sufixo, limpo a cada `sort()`), mesmas regras do libfm para pastas primeiro / ocultos por último / desempate por nome | `explorer-sort-type` (equivalência nos dois sentidos, 4 combinações; 20 000 linhas: 317 ms → 332 ms de CPU da thread, limite 2x) |
| F2 Abrir no Terminal | o padrão `xterm` não existe na maioria dos desktops; sem fallback | `explorerChooseTerminal`: o configurado, se existir no PATH (entradas absolutas); senão o primeiro instalado de x-terminal-emulator, gnome-terminal, konsole, xfce4-terminal, mate-terminal, lxterminal, qterminal, alacritty, kitty, xterm; nada instalado: caixa legível. A configuração do usuário nunca é reescrita | `explorer-terminal` (PATH controlado, programas falsos, `XDG_DATA_DIRS` isolado: nenhum terminal real roda) |
| V1 Crescente/Decrescente | as ações eram checkable em grupo mas tinham ícone, e o estilo do menu desenha o ícone no lugar da marca | ícones tirados do `.ui`; a direção ativa usa a mesma marca da coluna ativa | `explorer-sort-menu` (pixels do popup: claro/escuro, LTR/RTL, DPR 1/1,5/2) |
| V4 mnemônicos sem Alt | só os menus "clássicos" tinham `MnemonicStyle`; os demais sublinhavam sempre | `ProxyStyle` devolve `SH_UnderlineShortcut = 0` para `QMenu` sem a propriedade `explorerShowMnemonics`; um filtro do aplicativo liga a propriedade no primeiro `KeyPress` do popup e desliga ao fechar | `explorer-sort-menu` (`menusShowNoMnemonicUnderlineUntilAKeyIsPressed`) |
| T1/T3 erros do GLib | "Error opening directory '…': Permissão negada" (texto do GLib sem tradução no catálogo do sistema) e "Erro ao unir o arquivo" ("Error splicing file" do GLib, sem o arquivo) | `ExplorerTransferFormat::glibError` reconhece os textos em inglês e na língua do GLib (pergunta ao catálogo do próprio GLib) e os reescreve: "Não foi possível abrir a pasta “x”: …" / "Não foi possível copiar o arquivo “y”: …" | `explorer-transferdlg` (3 slots) |
| T2 restaurar da Lixeira | o resumo e a lista Comparar usavam o nome do "diretório" de `trash:///x` (`trash:` e `/`) | "Lixeira" nos dois (`ExplorerTransferDialog::conflictFolderName`) | `explorer-transferdlg` |
| T5 de/ja | de: "Smooth Scrolling deaktivieren"; ja: a linha Downloads do painel lateral não tinha mensagem no contexto `ExplorerNav` (literal sem `QT_TRANSLATE_NOOP`) | tradução alemã corrigida; `Downloads` do painel lateral entra no catálogo (a tradução de cada idioma é a do tile do Início) | `i18n-catalogues` |
| V3 árabe "x 48 48" | o "x" é uma corrida LTR forte entre dígitos fracos | em RTL o tamanho vira um isolado LTR (U+2066 … U+2069) | `explorer-sort-menu` |

## Não é defeito (desenho medido na VM)

* **F3, botões Restaurar/Esvaziar da Lixeira**: existem, mas a barra só os mostra em largura ≥ 1372 px com um item selecionado (medido: 129 + 190 + 217 px dos três botões + os demais); abaixo disso a regra de recuo do Windows os leva para o menu `···` (`trashButtonsGoToTheMenuInTheirOwnOrderWhenNarrow`). A janela do QA tinha ~1120 px. Com a Lixeira vazia os botões não existem (medido).
* **T4, Esvaziar Lixeira com um item**: a caixa "Excluir Arquivo / este arquivo" com "Local original" é a caixa medida do Windows para uma Lixeira de um item (`message-boxes.md`, "item da Lixeira (Delete / Esvaziar com 1)"). Com 2 ou mais itens o texto é "todos os itens" / "estes N itens".
* **T6, nome com 256 caracteres no diálogo de arquivo**: o nome já é encurtado com reticências (64 caracteres + "…"); o texto "A sintaxe do nome do arquivo, do nome do diretório ou do rótulo do volume está incorreta." é o MEDIDO e não nomeia produto nenhum (`tst_fdcore`/`tst_fdfooter` o fixam). Trocar a frase é decisão do dono.
* **T7, Salvar sem nome**: o Windows mantém **Salvar habilitado** com o campo vazio (`.state/p8/w31-ref/save-light/02-sem-nome.png`); o app faz o mesmo e não avisa. Não medido: se o Windows avisa. Não foi desabilitado.
* **V5, ícone de relógio** no diálogo de conflito/permissão: é o ícone de título do diálogo de operação de arquivos do Windows ("Substituir ou Ignorar Arquivos", `transfer-dialog.md`), desenhado pelo app.

## Para decisão do dono — colunas da Lixeira (Local original, Data de exclusão)

**Decidido e feito na onda 45** (opção (b) abaixo, sem tocar o libfm): ver `trash-columns.md`. O texto a seguir é o estudo original.

O Windows mostra Nome, Local original, Data de exclusão, Tamanho, Tipo, Data de modificação. No app:

* **Data de exclusão**: o libfm já lê `trash::deletion-date` (`FileInfo::dtime()`, `ColumnFileDTime`, escondida por padrão e com o cabeçalho "Deleted" do libfm). Dá para mostrá-la só na Lixeira sem tocar o libfm: exibir a coluna por padrão em `trash:///`, formatar com `explorerDateText`, cabeçalho "Data de exclusão" (texto que já existe no menu Classificar). Custo: zero fora da Lixeira.
* **Local original**: `trash::orig-path` NÃO é lido pelo libfm (`defaultGFileInfoQueryAttribs` só pede `trash::deletion-date`; `FileInfo` não guarda o atributo). Duas saídas: (a) patch do libfm (atributo na consulta + campo + coluna) — descartado por regra; (b) leitura no app, uma única enumeração assíncrona de `trash:///` com `standard::name,trash::orig-path` guardada num mapa nome → caminho e consultada pelo `ExplorerFolderProxy::data` (a coluna `ColumnFileOwner` serviria de portadora, com cabeçalho e ordenação próprios só na Lixeira). Custo: O(itens) uma vez por carga da Lixeira, nada em pasta comum.
* A ordem de colunas da Lixeira (Nome, Local original, Data de exclusão, Tamanho, Tipo, Data de modificação) e a persistência por pasta (w26) precisam de uma regra própria de `trash:///`. Não aplicado nesta rodada: exige teste com a Lixeira privada ao vivo (`tests/nav/run-trashlive.sh`).
