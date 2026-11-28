# Hover e estados do item — onda 7

Pedido do usuário: *"replicar o comportamento no windows explorer quando passamos o mouse sobre um item em cada um dos modos de visualização"*.
Referência: só capturas (clean room) da VM Windows 11 pt-BR, 1440×900, **100 %**, `virsh screenshot` + entrada via QEMU (sem faixa do Windows-MCP),
medidas com Python/PIL nos PNGs originais. Evidência: `.state/p8/w7h-ref/` (`vm/`, `app/`, `sheets/`, `tools/`, `MANIFEST.md`, `MANIFEST.sha256`,
`measurements-{light,dark}.json`, `measurements-tooltip-dark.json`). Fixture da VM: 12 itens (`Alfa`, `Beta`, `arquivo.zip`, `codigo.py`, `documento.pdf`,
`foto-azul.png`, `foto-verde.png`, `musica.mp3`, `notas.txt`, `planilha.csv`, `relatorio.txt`, nome longo), criada e apagada nesta rodada.
Sequência de estados por modo (`tools/pass.py`): repouso → hover (item 5) → selecionado → selecionado+hover → hover em outro item com um selecionado → Ctrl+clique
(2 selecionados) → hover no selecionado / no não selecionado → janela inativa (clique na barra de tarefas) → hover no selecionado / no não selecionado inativo.
Tema claro **e** escuro, cada modo (xl, l, m, s, lista, detalhes, blocos, conteúdo).

## O que o Windows faz (medido)

| Estado | Claro | Escuro |
|---|---|---|
| Hover em item **não selecionado** | placa `#e5f3ff`, **sem borda**, canto suave (1 pixel mesclado, raio ajustado = 2) | `#4d4d4d`, sem borda |
| Selecionado, **atual** (último clicado, janela ativa) | `#cce8ff` + borda 1 px `#000000` | `#505050` + `#c3c3c3` |
| Selecionado, **não atual** (outro item selecionado é o atual) | `#cce8ff` + borda 1 px `#0078d4` | **`#626262` + `#60cdff`** |
| Selecionado + **hover** (também o não atual) | olhar do atual: `#cce8ff` + `#000000` | `#505050` + `#c3c3c3` |
| Janela **inativa**, selecionado (atual ou não) | `#d9d9d9` + `#949494` | `#333333` + `#2a2a2a` |
| Janela inativa, hover em selecionado | olhar **ativo** (`#cce8ff` + `#000000`): o hover acorda a seleção | `#505050` + `#c3c3c3` |
| Janela inativa, hover em não selecionado | `#e5f3ff` (igual ao ativo) | `#4d4d4d` |
| Hover em área vazia / fora do item | nada | nada |
| Hover com vários selecionados | só o item sob o ponteiro muda (os outros mantêm o próprio olhar) | idem |
| Foco de teclado em item não selecionado | retângulo 1 px preto (visto depois de Ctrl+clique) | retângulo claro |

Extensão da placa (hover, mesmo em claro e escuro; `measurements-*.json`):

| Modo | Placa medida | Observação |
|---|---|---|
| Ícones extra grandes | 271×276 px (passo 308×277) | ícone **e** rótulo dentro da placa |
| Ícones grandes | 105×116 (passo 113×132) | idem |
| Ícones médios | 74 px de largura; altura **68 px com rótulo de 1 linha, 83 com 2** (+15 px por linha; re-medido na onda 17, `.state/p8/w11-ref/4-hover-placa`) | idem; ver «Onda 17» |
| Ícones pequenos | 207×28 (largura da coluna, passo vertical 31) | Windows flui da esquerda para a direita |
| Lista | 328×32 (largura da coluna, passo 33) | |
| Detalhes | **linha inteira**, todas as colunas (598×24 numa linha de 28; 2 px de folga em cima/embaixo; termina 4 px antes do último divisor) | o hover sobre Data/Tipo/Tamanho ou além do texto acende a mesma linha; sobre a área vazia da lista, nada |
| Blocos | 186×52 (passo 56) | |
| Conteúdo | 818×40 (linha de 48) | |

Outros fatos medidos:
* **Caixas de seleção:** `AutoCheckSelect=0` na VM (padrão do Windows 11): o hover **não** mostra caixa nenhuma em nenhum modo. Com a opção «Itens com caixas de seleção» ligada elas foram medidas na onda 17 (ver «Onda 17»); o app **não tem essa opção**.
* **Cursor:** seta normal sobre o item, em todos os modos (o `virsh screenshot` desenha o cursor).
* **Dica de item (tooltip), escuro, Detalhes:** só aparece depois de um pequeno movimento dentro do item (um único salto absoluto do ponteiro não a abre). Aparece entre ~1,0 e 1,4 s depois (capturas a ~3 quadros/s: resolução de ~0,3 s) e entra com *fade* (um quadro intermediário). Caixa `#2b2b2b`, borda 1 px `#767676`, **cantos retos**, texto branco, canto superior esquerdo 1 px à direita e 19 px abaixo do ponteiro. Conteúdo, uma linha por propriedade:
  * documento: `Tipo: Arquivo PY` / `Tamanho: 10 bytes` / `Data de modificação: 25/11/2026 21:26` (`Documento de Texto`, `Pasta compactada`, `Arquivo CSV`, `Microsoft Edge PDF Document`);
  * imagem: `Tipo de item: Arquivo PNG` / `Dimensões: 256 x 180` / `Tamanho: 13,1 KB` (sem data); áudio: `Tipo de item: Arquivo MP3` / `Tamanho: 4,00 KB`;
  * pasta vazia: `Data da criação: 25/11/2026 21:26` / `Pasta vazia`;
  * tamanho: «N bytes» abaixo de 1 KB, depois 3 algarismos significativos **truncados** (`4,885` → `4,88 KB`), vírgula decimal;
  * nome longo: a primeira linha repete o nome inteiro.

## O que o app faz agora (implementado)

| Modo | Hover | Selecionado / atual / hover / inativo | Dica | Testes |
|---|---|---|---|---|
| Ícones extra grandes, grandes, médios | placa do **item inteiro** (ícone + rótulo), sob o delegate; todo o retângulo da placa acende (não só o rótulo) | todos os estados da tabela acima | sim | `hoverPlateInEveryMode`, `iconModePlateCoversIconAndLabel`, `selectedStates` |
| Ícones pequenos / Lista | linha do item (`CE_ItemViewItem`) | idem | sim | idem |
| Detalhes | linha inteira (já era assim; agora com as cores medidas) | idem | sim | idem + `detailsHoverIsTheWholeRow` |
| Blocos, Conteúdo | **não existem** no app (a libfm-qt não tem esses layouts; o menu os mostra desabilitados) | — | — | `viewModeTableMatchesTheMeasuredWindowsModes` |

Mudanças de código (`pcmanfm/explorercontent.cpp|h`, gancho mínimo em `view.cpp`, `explorertokens.h`/`explorerchrome.cpp` para o tooltip):
* tokens: hover `#e5f3ff` / `#4d4d4d` (antes `#d9eeff` / `#2e3a48`, que não se reproduziram), `selectedNonCurrent` (escuro `#626262`), bordas escuras `#60cdff` / `#2a2a2a`, inativo escuro `#333333`; raio do hover 2;
* `paintRowPill`: regra única «atual **ou** sob o ponteiro ⇒ olhar enfatizado; senão janela inativa ⇒ cinza; senão não atual»; o hover vem **só** de `explorerHoverRow` (o `State_MouseOver` do Qt ficava velho: uma janela aberta sob o cursor antigo acendia um item que ninguém apontava);
* modos de ícones: a libfm só pede ao estilo o retângulo do rótulo. `explorerPaintCellPlates` pinta, antes do delegate, as placas dos itens selecionados/sob o ponteiro/atual (`View::eventFilter`, `QEvent::Paint` da viewport); `explorerHoverRowAt` acende pela placa inteira (o `indexAt` da libfm só responde sobre ícone e rótulo);
* `Leave` limpa o hover mesmo antes da primeira propriedade;
* **o hover acompanha o item, não só o ponteiro (F-04):** a linha sob o cursor REAL é recalculada em todo `Paint` da viewport (`syncHoverRow` em `view.cpp`), só quando o cursor está de fato sobre ela (não sob um menu): rolagem com a roda, refluxo da grade ao redimensionar e troca de modo com o mouse parado deixavam a placa no item que ocupou a linha velha;
* **repintura proporcional ao visível (F-01):** `explorerPaintCellPlates` percorre os intervalos da seleção e testa `visualRect` contra o clip antes de calcular o rótulo (50 000 itens selecionados: 1011 ms → 9 ms por repintura, medido offscreen);
* dica: `ExplorerFolderProxy::data(ToolTipRole)` → `explorerInfoTipText` → caixa própria `explorerShowItemTip` (onda 17; pt-BR, mesmo texto/ordem da VM; as palavras e «bytes» passam por `tr()` no contexto `ExplorerContent`, fonte em português, inglês em `en`/`en_GB` via `tools/i18n/en_catalog.py`; o separador decimal segue o `QLocale` do usuário, pt-BR sob o locale C). **Nunca bloqueia a GUI (F-02):** só lê o cabeçalho de arquivo REGULAR (`stat` + `open(O_NONBLOCK)` + `fstat`, até 256 MiB) e só pergunta a uma pasta se tem uma primeira entrada (`readdir` para na primeira), num trabalhador que a GUI espera por no máximo 100 ms (no máximo 8 presos); um FIFO/dispositivo/socket com nome `.png`, uma montagem travada ou uma pasta de 100 000 entradas ficam sem a linha «Dimensões»/«Pasta vazia» em vez de travar a janela; caixa/cores/tinta por tema na onda 17 (abaixo).

## NÃO MEDIDO / inferido / diferenças conhecidas (honestamente)

* **Animação/fade do hover:** a placa já está na cor final no primeiro quadro (< 0,2–0,3 s depois do ponteiro); o `virsh screenshot` (~3 quadros/s) não resolve um fade curto. O app pinta sem fade. Não gravei com o gravador do guest (exigiria a faixa do Windows-MCP).
* **DPR 150 %/200 %:** a VM só tem 100 %; os testes comparam as mesmas cores em px lógicos e leem o pixel do dispositivo (DPR 1, 1,5 e 2, ver abaixo).
* Dica em Blocos/Conteúdo (modos inexistentes); atraso da dica: o Windows mostra entre 0,80 e 1,05 s, o Qt usa 700 ms (**não alterado**: o atraso é decidido pelo `style()` do viewport, fora do estilo local do conteúdo).
* **Hover sobre cabeçalho de coluna** já estava medido (`#d9ebf9`) e não mudou.
* **Retângulo de foco** em item não selecionado depois de um clique/Ctrl+clique: o Windows mostra, o app só depois de usar o teclado (decisão A07 anterior, não alterada).
* **Ícones pequenos** fluem de cima para baixo na libfm (Windows: da esquerda para a direita); a placa tem a largura da coluna da libfm, não os 207 px do Windows.
* **Placas vizinhas** dos modos de ícones encostam (a grade da libfm não tem o vão de 37 px do Windows); clicar na folga da placa (fora do ícone e do rótulo) ainda inicia o retângulo de seleção (comportamento da libfm), embora a placa acenda.
* **Cantos:** selecionado mantém o raio 1 (já medido); só o hover passou a raio 2.
* Durante a 1ª passada da VM o foco de teclado do Explorer ficou num item de teste e contaminou o hover (retângulo preto num item): essa passada foi descartada e preservada em `vm/v1-contaminated-focus/`; todas as medidas acima vêm da 2ª passada (foco no item 3 não selecionado, mapeado em `tools/pass.py`).

## Leitura a olho das folhas de contato (retomada da onda 7)

Folhas `sheets/cmp-{claro,escuro}-{xl,l,m,s,list,details}-{clean,fluent}.png` (VM à esquerda, app à direita), conferidas por inspeção visual e por recorte ampliado
(xl claro/clean, selecionado). Cor, borda, raio e estados batem com a VM em todos os modos e nos dois temas; sem texto cortado pela placa. Diferenças **reais** que restam:

| Diferença | Onde | Motivo / decisão |
|---|---|---|
| Placa dos modos de ícones 264×277 px (VM 270×275 no xl); vizinhas encostadas | xl, l, m | a grade da libfm-qt fixa a célula (já listado acima); **DIVERGÊNCIA**, fora de `explorercontent*` |
| Ícones pequenos em coluna única, de cima para baixo, placa na largura da coluna da libfm | s | idem; Windows flui da esquerda para a direita |
| Rótulo de «médios» quebra em outro ponto (`foto-azul.p/ng` na VM, uma linha no app) | m | largura da célula da libfm; **DIVERGÊNCIA** |
| Miniatura da imagem diferente (sem sombra de 1 px da VM; fixture da VM tinha gradiente, a do app é azul liso) | xl, l, m | conteúdo do arquivo de teste e miniatura, não é hover; fora de escopo |
| Retângulo de foco branco/preto num item não selecionado (VM, `arquivo.zip`, após clique) | todos | decisão A07 anterior mantida (já listado) |
| Dica: «PNG File», «Compressed folder», «909 bytes» nas folhas | todos | as capturas do app rodam em `LC_ALL=C` (sem tradução pt-BR carregada) e com fixture de outro tamanho; o texto vem de `ctr()` e do mesmo formatador (`infoTipSizeText`, testado) |
| Blocos e Conteúdo ausentes das folhas | — | o app não tem esses layouts (libfm-qt); nada a comparar |

Nenhuma diferença de cor/geometria dentro de `explorercontent*` foi encontrada, então não houve correção de cor nesta retomada.

### Próxima sessão de VM (ações exatas, **NÃO MEDIDO**)
1. Dica de pasta: o que o Windows faz com **mais de 3 nomes de pasta** (o app põe «...» também ali: inferido do arquivo), a ordem dos nomes (o app usa a ordem natural) e se o «Tamanho» é a árvore inteira.
2. Caixa de seleção: estado pressionado, foco por teclado, indeterminado, caixa «selecionar tudo» marcada.
3. Blocos e Conteúdo: medir e só então decidir se vale um layout próprio (requer trabalho na libfm-qt).
4. DPR 150 %/200 %: repetir hover/selecionado com a escala da VM em 150 %.

### Gate
O único vermelho do último gate fluent foi `explorer-about` por **timeout de 30 s sob carga** (3 frações em paralelo, `gvfsd` lento na ativação); isolado, com ambiente privado, passa em 1,7 s. Não tem relação com o hover.

## Onda 17: medidas de `.state/p8/w11-ref` aplicadas, e o que não
Fonte: `2-tooltips`, `3-caixas-selecao`, `4-hover-placa` (VM Windows 11 pt-BR, DPI 96, claro e escuro). F-01..F-04 da revisão da onda 7 já estavam fechados (commits `9ae0602`, `b638732`, `03c2ca6`, `8af05b1`); aqui só se acrescentou ordenar/teclado ao teste da F-04.

| Medida | Windows | App agora | Teste |
|---|---|---|---|
| Placa de Ícones médios, largura | 74 px | **74 px**, centrada no ícone (a célula da libfm tem 88 px; antes a placa era a célula inteira) | `mediumPlateIsTheMeasuredSize` (largura, pixels da borda da placa, nenhuma tinta de rótulo abaixo dela) |
| Placa de Ícones médios, altura | 68 (1 linha) / 83 (2 linhas), +15 px por linha | **71 / 87: DIVERGÊNCIA aceita.** A `FolderItemDelegate` da libfm põe o rótulo 3–4 px mais abaixo (tinta da 1ª linha de +57 a +68; no Windows de +53 a +64) e 68 px cortariam os descendentes. Só um patch na libfm ou um delegate próprio alinha | idem (fixa 71/87) |
| Placa sem fade | sem degrau intermediário (< 30 ms) | sem fade | — |
| Dica: linhas e ordem | pasta cheia: Data da criação / Tamanho / Pastas / Arquivos; pasta vazia: Data da criação / Pasta vazia; arquivo: Tipo / Tamanho / Data de modificação; imagem: Tipo de item / Dimensões / Tamanho | iguais (a pasta cheia é nova) | `infoTipListsTheFolderContents`, `infoTipTextMatchesTheVm`, `infoTipIsTranslated` |
| Dica de pasta cheia | até 3 pastas e até 3 arquivos, a lista de arquivos termina em «...» | até 3 nomes de cada tipo em ordem natural (`arquivo2` antes de `arquivo10`), «...» quando há mais (nas duas listas: **inferido**); ocultos não são listados; «Tamanho» = soma da árvore inteira sem seguir links, com orçamento de 70 ms (estourou: a linha some); tudo no trabalhador limitado da F-02 | idem |
| Dica: caixa | altura 15·N+5, largura = texto + 14, tinta a 6–7 px da borda | idem. O app usa Selawik 9 pt (linha natural de 16 px): o espaçamento é imposto com `line-height` percentual e a altura fixada em 15·N+5; a largura é a do texto do app + 14, não os 216 px do Segoe | `itemTipBoxIsTheMeasuredOne` (claro/escuro, DPR 1/1,5/2: altura, borda, cor da tinta, recuo, posição) |
| Dica: cores | claro `#f9f9f9` / borda `#e5e5e5` / tinta `#575757`; escuro `#2b2b2b` / `#767676` / `#ffffff` | iguais (a tinta clara era `#1b1b1b`; as outras dicas do app seguem `#1b1b1b`) | idem |
| Dica: cantos e sombra | claro ≈ 3 px, escuro retos; sombra à direita/embaixo (5/4 px) | cantos iguais **onde o servidor de janelas compõe** (sem composição ficam retos); a sombra **não** é desenhada | — (sem composição offscreen) |
| Dica: posição | canto superior esquerdo = ponteiro + (0, 18) | idem (o Qt soma (2, 16): compensado) | idem |
| Dica: atraso | 0,80–1,05 s | 700 ms do Qt, **não alterado** (decidido pelo `style()` do viewport, fora do estilo local do conteúdo) | — |
| Preferências «sem dica de item» | — | continua valendo | `noItemTooltipSettingSuppressesTheTip` |
| **Caixas de seleção** | 13×13, borda `#626262`, raio 3, preenchimento `#F3F3F3` (hover `#EAEAEA`), marcada `#005FB8` (hover `#196EBF`) com visto branco; Detalhes: (+4, +6) da placa, ícone em +19; Ícones médios: (+4, +2) da placa; só em hover ou marcada; caixa «selecionar tudo» 13×13 sempre visível no cabeçalho | **NÃO IMPLEMENTADO.** O app não tem a opção «Itens com caixas de seleção» (nem em Exibir > Mostrar, nem em Opções de Pasta). Sem a opção o hover sem caixas, padrão do Windows, já bate. Implementar exige decidir oferecer a opção e ligá-la em `mainwindow.cpp` / Opções de Pasta (fora desta onda) | — |

### Hover/seleção conferidos a olho (capturas offscreen, claro/escuro, DPR 1 e 2)
`W17H_CAPTURE_DIR=<dir> tst_hover captureStates` salva, por modo e tema, «hover em item não selecionado com dois selecionados» e «hover em selecionado» (e as dicas em Detalhes). Conferidas a olho: Ícones extra grandes, grandes, médios, pequenos, Lista e Detalhes, claro e escuro, DPR 1 e 2: placa sobre ícone + rótulo (linha inteira em Detalhes), os três olhares de seleção (atual, não atual, sob o ponteiro) com borda e cor medidas, nenhum rótulo cortado, sem placa fantasma. DPR 1,5 só pelos testes de pixel. **Blocos e Conteúdo não existem no app** (libfm-qt sem esses layouts): não cobertos.

## Testes

`tests/content/tst_hover.cpp` (CTest `explorer-hover`, `explorer-hover-clean`, `explorer-hover-fluent-dpr-{1.5,2}`, `explorer-hover-clean-dpr-{1.5,2}`): 62 casos em DPR 1 (54 em 1,5×/2×, onde os de ponteiro real pulam) + `captureStates`, que só roda com `W17H_CAPTURE_DIR`.
* `hoverPlateInEveryMode` (claro/escuro × xl, l, m, s, lista, detalhes): repouso sem placa, hover = token medido, vizinho e área vazia sem placa, canto mesclado (sem borda no hover), cursor em seta;
* `iconModePlateCoversIconAndLabel`: a placa cobre o ícone **e** o rótulo e para abaixo dele;
* `selectedStates`: não atual, atual, hover em selecionado, hover em não selecionado com dois selecionados, janela inativa (outra janela ativa), hover em janela inativa — cor de preenchimento **e** borda;
* `detailsHoverIsTheWholeRow`: o hover em qualquer coluna acende as outras; nada além da última coluna;
* `infoTipSizeText`, `infoTipTextMatchesTheVm`, `modelServesTheInfoTip`: textos da dica iguais aos da VM;
* `infoTipIgnoresSpecialFilesAndHugeFolders`, `helpEventOverAFifoReturnsAtOnce` (F-02): FIFO `.png`/`.txt`, link para FIFO, `/dev/zero`, arquivo de 300 MiB e pasta de 100 000 entradas voltam em < 200 ms (um escritor-vigia solta o leitor após 1,5 s: o código antigo media 1,5 s em vez de travar o teste); o evento de ajuda real sobre o item também;
* `selectAllRepaintCostsTheVisibleItems` (F-01): 50 000 itens selecionados, repintura < 120 ms;
* `hoverFollowsAWheelScroll` (Detalhes, Médios, Grandes), `hoverFollowsAResize`, `hoverFollowsAModeChange`, `hoverFollowsASortAndAKeyScroll` (F-04; cursor parado, só DPR 1: pulam em 1,5×/2×); a troca de modo já acompanhava antes da correção; ordenar e rolar pelo teclado falham (RED medido) sem a releitura a cada `Paint`;
* `infoTipIsTranslated` (F-03): as palavras da dica em inglês com o catálogo `en`.
Em DPR 1 o ponteiro é real (`QTest::mouseMove` → `QCursor::pos` → filtro da view). A tela do plugin `offscreen` tem 800×600 pixels de **dispositivo**: em 1,5×/2× a maior parte da janela fica fora dela e a plataforma não entrega eventos de ponteiro, então nessas execuções o teste fixa o mesmo estado (`explorerHoverRow`) e exercita a parte que depende do DPR, a pintura.
O contrato de contraste 3:1 do projeto (texto sobre a placa) e o `textfit` seguem verdes (`textfit-*`, `explorer-content*`); testes antigos que liam `#d9eeff` ou fixavam estados sintéticos com o ponteiro parado numa linha foram atualizados para a regra medida.

## Onda 9, D3: fundo cinza preso em «Visualizar» e «···» depois de menu/diálogo (não reproduzido offscreen)
Captura do app instalado (`light-pt-16-toolbar-estado-pos-opcoes.png`): depois de abrir um menu da barra de comandos e/ou o diálogo «Opções» e tirar o ponteiro dos botões, a placa de hover (`QToolButton:hover`, `cmdHover` #f6f6f6 / #323232) ficou nos dois botões de menu.
**Tentativas (offscreen, `tests/chrome/tst_explorerchrome.cpp`):**
1. `commandButtonHoverIsClearedWhenItsMenuClosesElsewhere` (claro/escuro × Visualizar/Mais × fechar por Escape/`close()`): ponteiro sobre o botão (placa acende, comprovado por pixel), clique abre o menu, o ponteiro sai (`QCursor::setPos` para fora da barra) com o popup aberto, o popup fecha. Resultado: a placa **volta ao repouso** em todos os 8 casos (o `closePopup()` do Qt reentrega Enter/Leave a partir de `QCursor::pos()`).
2. `commandButtonHoverIsClearedAfterAModalDialogOpenedFromItsMenu`: o mesmo, com um item do popup abrindo um diálogo **modal** debaixo do ponteiro, o ponteiro indo embora com o diálogo aberto (a janela bloqueada não recebe Leave) e o diálogo fechando. Também limpa nos 4 casos.
(Uma primeira versão do teste movia o ponteiro com `QTest::mouseMove(menu, …)`: não move `QCursor::pos()` no popup, o botão continuava legitimamente «sob o mouse»; descartada.)
**Conclusão:** não reproduz sem servidor X real; o mais provável é o artefato do XTest da captura (o ponteiro injetado sai pela borda sem o `LeaveNotify` de ungrab do popup que um mouse físico gera). **Nenhuma correção feita** (limpar hover em `hide` do menu/`WindowDeactivate` seria remendo sem causa provada). Os dois testes ficam como guarda de não regressão. Se o usuário reproduzir com mouse físico, o caminho é um filtro de eventos no `QMenu` do botão que reenvia `Leave` ao botão no `hide` quando o ponteiro não está sobre ele.
