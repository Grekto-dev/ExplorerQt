# Diálogo comum de arquivo — partes (FD-2b): endereço, painel, lista, barra de comandos

Autor: Grekto. Arquivos: `pcmanfm/explorerfdparts.{h,cpp}`, `tests/filedialog/tst_fdparts.cpp` (CTest `fd-parts`, `fd-parts-dpr15`, `fd-parts-dpr2`).
Convenção: **MEDIDO** (número/texto da VM, citado) · **ESCOLHA** (decisão minha onde o Linux não tem equivalente) · **INFERIDO** (dedução, sem medida) · **NÃO FEITO**.
Medidas: `.state/p8/w31-ref/open-light/RESUMO.md` (rodada 1, claro) e `round2/{A,D,E,G}/RESUMO.md` (escuro).

## 1. A pergunta incerta do projeto: o breadcrumb e o painel funcionam fora da MainWindow?

**Sim, sem nenhum hunk em arquivo fora do lote** (nada de commit `shared:`; `bars` e `nav-ui` não foram tocados e não precisam ser reexecutados por causa deste lote).

- **Barra de endereço.** `Fm::PathBar` + `explorerPolishAddress(QWidget*)` (explorerchrome.h, função livre, já pública) instalam sozinhas o `BreadcrumbBehavior`/`CrumbFlyout`
  (hover, pressionado, flyout de subpastas, chevron que gira, `CrumbIO` em thread de trabalho). A função só pede um `Fm::PathBar` com `objectName == "explorerAddress"`;
  as regras de QSS dos crumbs vêm de `explorerStyleSheet(dark)` (aplicada só à faixa de endereço, não à janela). Provado por `stripAndBarsHaveTheMeasuredSizes`,
  `backForwardUp…`, `addressBarEditedByHandIsReported` (um `PathBar` solto numa `QWidget` comum, `QApplication` e não `PCManFM::Application`).
- **Painel de navegação.** `setupExplorerNav(Fm::SidePane*, nullptr)` + `explorerNavTree()` funcionam com um `Fm::SidePane` criado à mão: os dois `qobject_cast<Application*>`
  de `explorerstyle_nav.cpp` devolvem nulo e o código já trata (`terminalConfigured()`, `connectToServer`). O que o painel traz **e o diálogo desliga**: menu de contexto
  (montar/ejetar/ocultar/Excluir/Propriedades/Esvaziar Lixeira), arrastar para fora, soltar dentro e abrir em nova aba/janela (`chdirRequested(type != 0)` é ignorado).
  Provado por `navigationPaneListsThePlacesWithoutMenuOrDrops` e `navigationPaneItemNavigatesTheList`.
- **Lista.** `PCManFM::View`/`TabPage` não servem (menus, DnD, lançador, casts de `Application`): `ExplorerFdView : Fm::FolderView` reaproveita só peças livres do app:
  `ExplorerContentStyle` (cabeçalho, setas de ordenação claras/escuras, barras de rolagem), `explorerApplyContentTheme`, `explorerKeepDetailsOrder`, `ExplorerFolderProxy`
  (textos de Tipo/Tamanho/Data, ícones do conjunto do app) e `ExplorerRename::EditorFilter` (renomear em linha com balão de caractere inválido). Os `ExplorerContentStyle` embutem
  `qobject_cast<Application*>` que devolve nulo fora do app (só o `singleClick`).

Armadilhas encontradas (úteis a quem reaproveitar):
- `Fm::Folder::makeDirectory` do libfm-qt é **stub** (devolve falso): "Nova pasta" usa `mkdir(2)` (pasta local que acabou de listar, `EEXIST` → próximo número).
- `explorerKeepDetailsOrder` precisa ser chamado **com o modelo já posto** (senão marca a árvore como "mantida" sem ligar o gancho de reset): a ordem Windows das colunas só vale assim.
- `PathBar::setPath` emite `chdir` ao marcar o crumb; o editor (`PathEdit`) é criado só em `openEditor()` e ainda não está "visível" no mesmo turno (só um `hide()` explícito conta como fechado).
- `QTest::mouseMove` para o mesmo ponto global do teste anterior é descartado: mover para outro ponto antes.

## 2. Geometria (MEDIDO, 96 dpi, área cliente do quadro 706x473 → 704 px) e como o código a reproduz

| Elemento | Medido | Código |
|---|---|---|
| Faixa de navegação | 704x55 | `kAddressRowHeight = 55` |
| Voltar/Avançar/Recentes | 96x32 em (4,11) | 3 botões 32x32 |
| Subir | 36x36 em (100,11) | botão 36x36 |
| Caixa de endereço | 341x34 em (137,10), borda #D9D9D9 | `PathBar` 34 de altura; largura = `w - 363` (341 a 704 px) |
| Caixa de pesquisa | 204x36, dica `Pesquisar em <pasta>` | `kSearchWidth/Height`; fica 11 px da borda direita |
| Barra de comandos | 31 px, #F5F6F7, fio #E8E9EA (escuro #202020) | `kCommandBarHeight = 31` |
| Organizar ▾ / Nova pasta | 95x26 em x=3 / 89x26 em x=98 | idem |
| Modo de exibição | 55x26 em x=576 (704-128) | idem; **os botões Painel de visualização e Ajuda (28x26, x=631/667) não foram feitos** (NÃO FEITO: o painel só diria "Nenhuma visualização disponível."; Ajuda abriria o navegador do usuário) |
| Painel de navegação | 154x274, itens de 32 px | `kNavPaneWidth = 154` (o painel do app usa 158 na janela principal) |
| Lista | começa em x=160 e y=86, sem os 15 px de recuo da janela principal | margem do `FolderView` zerada depois de `explorerApplyContentTheme` |
| Cabeçalho | 25 px pintados + 4 px antes da 1ª linha (item a y=148 = topo+31) | `header()->height() == 29`, como na janela principal |
| Colunas | Nome 272 / Data de modificação 144 / Tipo 120 / Tamanho 80 | `setCustomColumnWidths({272,144,120,80,0,0,0,0})`; colunas Criação/Remoção/Dono/Grupo escondidas; com 544 px de lista a 4ª fica além da borda (como no Windows: rolagem horizontal) |
| Linhas | passo 28, item 24 (plaquinha com 2 px de folga) | o estilo do conteúdo responde 28; `uniformRowHeights` ligado (cuidado 45(b): cura se a 1ª linha ficar sem altura) |

Modos: padrão **Detalhes**; menu com Ícones extra grandes, grandes, médios, pequenos, Lista, Detalhes (ordem MEDIDA, round 1). **Blocos** e **Conteúdo** não existem no libfm-qt
(`explorerViewModeSpecs`: "NOT AVAILABLE"): NÃO FEITO. Sem miniaturas em nenhum modo (`setShowThumbnails(false)`): extra grandes/grandes são `IconMode` com ícones de 128/96 px, ESCOLHA.

## 3. Cores da lista (MEDIDO)

| Estado | Claro | Escuro |
|---|---|---|
| Fundo | #FFFFFF | #191919 |
| Selecionada **com** foco | #CCE8FF + contorno 1 px #0078D4 | #505050 + contorno #C3C3C3 (round2/G) |
| Selecionada **sem** foco | #CCE8FF + #0078D4 (a rodada 1 mediu uma vez só; INFERIDO igual) | #333333, **sem** contorno (round2/G) |
| Hover | #E5F3FF | #4D4D4D (INFERIDO: o hover escuro da lista não foi medido; é o da janela principal) |
| Barra de comandos / faixa | #F5F6F7 / #FFFFFF | #202020 / #191919 (INFERIDO o fio escuro #2B2B2B e a borda dos campos #3A3A3A) |

Implementação: `FdStyle` (QProxyStyle em volta de `ExplorerContentStyle`) pinta a plaquinha do diálogo antes e tira `State_Selected/MouseOver/HasFocus` do que o estilo do app
vê (o do app usa os tokens da janela principal, que diferem: borda preta no item corrente). Efeito colateral: as colunas Data/Tipo/Tamanho de uma linha selecionada ficam com a tinta
secundária (cinza), não preta/branca (INFERIDO aceitável: contraste ≥ 4,5:1 nos dois temas). Tema vivo: `PaletteChange` → uma volta do laço de eventos depois, folha primeiro e paleta depois
(`liveThemeSwitchEqualsAWindowOpenedAfterIt`). `ExplorerFd::Environment::darkTheme` **não** é lido (o estilo do app decide pela paleta; um só critério).

## 4. Painel de navegação: MEDIDO x escolha

Medido (round2/D, ordem do Windows): `Início, Galeria, OneDrive, Área de Trabalho, Downloads, Documentos, Imagens, Músicas, Vídeos` (fixado), pastas recentes,
separador, `Este Computador ▾ (unidades)`, `Rede`; **a árvore abre rolada até `Vídeos`** (os 8 itens de cima ficam acima da área visível).

Escolha (o que existe em Linux, vindo do `PlacesModel` do app, sem alteração):
- `Início` → vira a **pasta pessoal** (o Início do app é uma página `home:///`; no diálogo só há pastas). ESCOLHA.
- `Galeria`, `OneDrive`: **não existem** em Linux, não são inventados.
- `Área de Trabalho, Downloads, Documentos, Imagens, Músicas, Vídeos`: as pastas XDG que existirem (mesma lista do app). Favoritos do usuário (`gtk-3.0/bookmarks`) aparecem como no app.
- `Lixeira`: aparece (lugar do app), mas a Lixeira é `trash:///` (virtual): **clicar não navega** na fase 1. `Rede` (`network:///`): idem (sem remotos na fase 1).
- `Este Computador` → navega para **`/`** (não há página de unidades no diálogo; INFERIDO). Unidades montadas navegam normalmente; as não montadas montam (fluxo do libfm).
- Rolagem inicial até `Vídeos`: feita só quando a faixa de rolagem deixa a linha **exatamente** no topo (um valor limitado cortaria uma linha ao meio); com poucos itens a árvore fica no topo.
  Divisor arrastável e largura mínima: NÃO MEDIDOS, não feitos.

## 5. Barra de endereço e botões (MEDIDO round2/E)

Tooltips exatos: `Voltar para <pasta anterior> (Alt + Seta para a Esquerda)` (sem histórico: `Voltar (Alt + Seta para a Esquerda)`, INFERIDO),
`Avançar (Alt + Seta para a Direita)`, `Locais recentes`, `Até "<pasta pai>" (Alt + Seta para Cima)` (na raiz: `Subir (Alt + Seta para Cima)`, INFERIDO).
Voltar começa **desabilitado** (MEDIDO). Nomes de pasta passam por `explorerSafeText` e o tooltip é mostrado como **texto escapado** (`Qt::convertFromPlainText`): `<b>x&amp;` nunca vira HTML.
`Locais recentes` abre uma lista (histórico para trás e para frente, a mais recente primeiro; `&` duplicado para não virar mnemônico).
Clique na área vazia / **F4** → edição com o caminho todo selecionado (MEDIDO). **Ctrl+L e Alt+D não fazem nada** no Windows (MEDIDO) e aqui também não. Esc fecha a edição (do `PathBar`).
Alt+←/→/↑ valem em todo o conjunto (atalhos do widget); Backspace na lista = pasta pai (round 1); F2 renomeia; Delete → Lixeira (`ExplorerFilePrompts::trashFiles`, com confirmação); F5 recarrega;
Ctrl+E vai à pesquisa. O texto digitado + Enter é reportado em `currentPathEdited(text)` e a vista navega se for pasta local; o rodapé (FD-2c) decide o resto (erros, arquivo, curinga).

## 6. Pesquisa (MEDIDO parcial)

Caixa 204x36, dica `Pesquisar em <pasta>`, lupa à direita, ✕ ao digitar. **Fase 1: filtra a pasta atual por substring, sem diferenciar maiúsculas, SEM recursão** (o Windows usa o Windows Search; a busca
recursiva custa tempo e vaza para subpastas que o usuário não abriu: §6 do projeto). Digitação com *debounce* de 150 ms (um passo O(n) por pausa, nunca um por tecla). A pesquisa é
**da pasta**: navegar a limpa. Sem resultado: **"Nenhum item corresponde à pesquisa."** (MEDIDO). Pasta vazia: **"Esta pasta está vazia."** (INFERIDO: a medida se perdeu na VM, round2/E).
Sem permissão: **"Você não tem permissão para acessar esta pasta."** (INFERIDO). Caminho inexistente: **"O caminho não existe."** (MEDIDO, a mesma frase das caixas de erro).

## 7. Organizar ▾ (MEDIDO round2/A): 13 itens, ordem e estados

Ordem: Recortar, Copiar, Colar, Desfazer, Refazer, —, Selecionar tudo, —, Layout ▸, Opções, —, Excluir, Renomear, Remover propriedades, Propriedades, —, Fechar.

| Item | nada | arquivo | pasta | Observação |
|---|---|---|---|---|
| Recortar / Copiar | 0 / 0 | 1 / 1 | 1 / 1 | área de transferência do libfm (`cutFilesToClipboard`); Recortar 0 em diálogo somente leitura |
| Colar | 0 | 0 | 0 | MEDIDO sempre 0 (área de transferência vazia); aqui 1 só se houver URLs na área de transferência e o diálogo não for somente leitura |
| Desfazer / Refazer | 0 | 0 | 0 | MEDIDO, sem pilha de desfazer |
| Selecionar tudo | 0 | 0 | 0 | MEDIDO 0 (incerto); **divergência**: 1 quando o diálogo é de múltipla seleção e há itens |
| Layout ▸ | 1 | 1 | 1 | submenu só com "Painel de navegação" (liga/desliga); Painel de detalhes/visualização: NÃO FEITO |
| Opções | 0 | 0 | 0 | MEDIDO |
| Excluir / Renomear | 0 | 1 | 1 | 0 em somente leitura |
| Remover propriedades | 0 | 1 (MEDIDO) | 0 | **divergência: sempre 0** (não há gravador de propriedades) |
| Propriedades | 1 | 1 | 1 | `showExplorerProperties` (diálogo do app); sem seleção, a pasta atual |
| Fechar | 0 | 0 | 0 | MEDIDO |

Os estados são recalculados em `aboutToShow`. Teste: `organizeMenuHasTheMeasuredItemsInOrderAndStates` (linha de estados `0000010010` / `1100011110`).

## 8. Nova pasta (MEDIDO round2/G)

Cria `Nova pasta` (se existir: `Nova pasta (2)`, `(3)`… — a forma numerada é a do Windows, INFERIDA para o texto), seleciona e abre a edição em linha com **o nome todo selecionado**; Enter confirma o texto
digitado (renomeia no disco). Desabilitado e sem efeito em diálogo somente leitura, em lugar remoto e fora de pasta local. Ctrl+Shift+N **não** faz nada (MEDIDO, round2/F).

## 9. Segurança e desempenho (§6 do projeto)

| Regra | Como | Teste (RED por mutação visto) |
|---|---|---|
| Sem DnD (saída e entrada) | `dragEnabled/acceptDrops` falsos na lista e no painel, `NoDragDrop`; `childDrag*Event` ignoram | `noContextMenuNoDragNoLauncher` (muta `dnd`/`dnd2`: falha em `!dragEnabled()`) |
| Sem menu de contexto | `contextMenuEvent` aceita e não faz nada; `onFileClicked` só trata `ActivatedClick`; painel `PreventContextMenu` | `noContextMenu…` e `navigationPane…` (muta `ctxview`, `navctx`: falham) |
| Nomes hostis | `explorerSafeText` + tooltip escapado + `&` duplicado nos menus; o valor devolvido é sempre o caminho real | `tooltipsWithHostileNamesAreShownAsPlainText` (muta `tips`) |
| Remotos | `isRemote()` (`Environment::isRemoteMount`, senão `CrumbIO::isRemoteMountCached`, que nunca lê /proc nem bloqueia) recusa navegar, criar pasta e colar | `remotePlacesAreRefusedWithoutTouchingThem`, `newFolderRefuses…` (muta `remote`) |
| Pasta que trava | nenhuma E/S na thread da GUI: a listagem é do libfm em thread de trabalho; o teste define `g_file_query_info` (3,5 s de vigia) e exige 0 chamadas na GUI e 30+ batidas de 10 ms em 1 s | `aFolderThatDoesNotAnswerNeverBlocksTheGuiThread` (muta `gui`: 1 chamada na GUI) |
| 50 000 itens | sem miniaturas; `uniformRowHeights`; filtro O(n) com *debounce*; medido por **tempo de CPU da thread** (`CLOCK_THREAD_CPUTIME_ID`) | `fiftyThousandFilesDoNotFreezeTheGuiThread` (Debug -O0, máquina carregada: carga 790-1350 ms de CPU **no total**, fatia mais longa da GUI 13-43 ms, 5 teclas de filtro 42-75 ms; limites do teste: fatia < 2500 ms, filtro < 6000 ms; muta `uniform`: fatia 2933 ms, falha) |

**`mkdir(2)` na thread da GUI** (Nova pasta) é a única E/S síncrona nova: é uma pasta local que acabou de responder à listagem (a lista só mostra pastas locais e o `isRemote` já recusou as de FUSE/gvfs).
Se a pasta travar justamente nesse instante a GUI espera; deixei assim por ser ação explícita do usuário (INCERTO se vale um *pthread* com prazo).

## 10. Divergências em relação à API congelada (§3.3)

Só **adições** em `explorerfdparts.h` (nada mudou de assinatura): `ExplorerFdView::{setMode, useModel, setMultiSelection, selectionPlate, hoverPlate, dark, hoverRow, Key, keyCommand, itemActivated}`;
em `ExplorerFdParts`: constantes de medida, `canGoBack/Forward/Up`, `goBack/goForward/goUp`, `backHistory`, `createNewFolder`, `setNavigationPaneVisible`, `emptyText`, `visibleNames`, `itemCount`, `isLoading`
e os acessadores dos filhos (`pathBar`, `backButton`…, `organizeMenu`, `viewMenu`, `navTree`). `ExplorerFdParts` segue emitindo `activated/currentPathEdited/directoryChanged/selectionChanged`.
`activated(path, true)` **também** faz a lista entrar na pasta (o dono pode reagir ao sinal).
`tests/filedialog/CMakeLists.txt`: `ENABLE_EXPORTS ON` em `tst_fdparts` (o teste exporta `g_file_query_info`) e duas entradas CTest `fd-parts-dpr15` / `fd-parts-dpr2` logo abaixo de `fd-parts`.
Strings novas: `QCoreApplication::translate("ExplorerFileDialog", "...")`, fonte em pt-BR (convenção dos diálogos do app); os `.ts` serão regenerados pelo FD-6.
