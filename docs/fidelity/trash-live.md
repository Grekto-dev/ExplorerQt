# Lixeira: ícone vivo no painel + endereço (onda 33)

Pedido do usuário: «o ícone da lixeira na barra lateral esquerda precisa ser dinâmico (cheio ou vazio)» e «há um problema na visualização de endereço da lixeira»
(nosso: `monitor trash:///`; Windows: `monitor › Lixeira`).

## 1. Ícone cheio/vazio no painel de navegação

**Causa.** O nó da Lixeira do painel (`NavTree`) guardava só o PAPEL `trash` e o delegate desenhava `ExplorerIcons::icon("trash")` em todo repaint: um ícone fixo.
O libfm já fazia o trabalho de saber: `PlacesModel` observa `trash:///` (GFileMonitor, debounce de 250 ms), pergunta `trash::item-count` e troca o ícone do item entre
`user-trash` e `user-trash-full`; só que a árvore ignorava essa troca (o único leitor era `trashIsEmpty()`, que alimenta o item «Esvaziar Lixeira» do menu).

**Correção** (`pcmanfm/explorerstyle_nav.cpp`, `explorericons.*`):
* o nó da Lixeira ganha `kTrashFullKey`; `rebuild()` (disparado pelo `dataChanged` do modelo quando o libfm troca o ícone) lê `!trashIsEmpty(item)` e chama
  `applyTrashState()`, que só repinta quando o estado vira (sem reconstruir a árvore: rolagem, cursor e expansões ficam);
* o delegate pede `ExplorerIcons::trashIcon(cheio)` = papéis `recycle-bin-full` / `recycle-bin-empty`, decidido a cada pintura (acompanha tema e esquema).
  A lista do libfm (modo «árvore de diretórios») pergunta direto ao item.
* Vale para mudanças feitas por outro programa (o teste grava as pastas `Trash/files` e `Trash/info` direto): enviar, restaurar, esvaziar.

**Fonte por camada** (papéis `recycle-bin-empty` / `recycle-bin-full`):

| Tema | Vazia | Cheia |
|---|---|---|
| Windows, camada 1 (Hayden, cache do usuário) | `Icons/objects/recyclebinempty.ico` | `Icons/objects/recyclebinfull.ico` |
| Windows, camada 2 (nosso redesenho, `icons/clean`) | `recycle-bin-empty.svg` | `recycle-bin-full.svg` (já existiam, claro e escuro) |
| Fluent | `Delete` contorno (`ic_fluent_delete_24_regular`) | `Delete` preenchido (`ic_fluent_delete_24_filled`) |

**Fluent: o glifo mais próximo.** O conjunto Fluent vendorizado (`icons/fluent`, tag 1.1.346, só os arquivos de `mapping.json`) tem apenas `Delete` (contorno e
preenchido); não há lixeira «cheia» vendorizada e nada é baixado. Usamos a convenção do próprio Fluent (contorno = sem conteúdo, preenchido = com conteúdo). Antes,
o Fluent mostrava o glifo preenchido também para a lixeira vazia (`trash` = `Delete` preenchido, alias `user-trash-full` igual): a lixeira vazia agora é o contorno.
Nenhum SVG novo foi desenhado (os dois do redesenho já existiam).

**Onde a Lixeira aparece com ícone próprio** (levantado no código, nada inventado): (a) painel de navegação (dinâmico, esta onda); (b) painel de detalhes
sem seleção dentro da Lixeira (`explorerdetailspane.cpp`: cheio se há itens); (c) item «Esvaziar Lixeira» do menu do painel (`explorernavmenu.cpp`, ação: glifo
`trash`, fica como estava; o item só fica habilitado com a lixeira cheia). NÃO existem: ícone próprio na aba (a aba da Lixeira usa o glifo de pasta, como as demais
pastas), nem Lixeira nas páginas Início / Este Computador. O ícone da barra de endereço da Lixeira NÃO é o da lixeira: ver abaixo.

## 2. Barra de endereço da Lixeira

**Medido no Windows** (`.state/p8/ref/REPORT.md` §7, tabela do endereço; confirmado pela captura do usuário): o glifo do começo da barra é o **monitor** para a Lixeira (e
para toda pasta, unidade, biblioteca), nunca a lixeira. Esta onda NÃO troca o monitor pelo ícone da lixeira (o pedido dizia «ícone da lixeira», mas a imagem do Windows
anexada e a medição mostram o monitor). A diferença real era o TEXTO e a estrutura: `trash:///` (o `displayName` cru do libfm) e o `›` depois do nome, em vez de
`monitor › Lixeira`.

**Correção** (`exploreraddressicon.{h,cpp}`, `explorerbreadcrumb.cpp`): o libfm nomeia a raiz de um lugar virtual pelo URI (`displayName` de `trash:///`). O primeiro crumb
agora lê `glifo › nome` na mesma forma de `Este Computador` (`explorerLead`: ícone 16 px em +13, chevron próprio em +38, nome em +64), para os quatro lugares que o app abre sem pasta
do sistema de arquivos: `home:///` Início, `computer:///` Este Computador, `trash:///` **Lixeira**, `network:///` **Rede** (mesmos textos do painel de navegação, contexto
`PCManFM::ExplorerNav`: nenhuma cadeia nova). Dentro da Lixeira (`trash:///pasta`) a barra lê `glifo › Lixeira › pasta`.
**Correção da onda 32 (chevron final):** o `›` DEPOIS do nome (`glifo › Lixeira ›`) não existe no Windows: a tabela medida (`address-bar-by-folder.md`) o dá como AUSENTE em Lixeira, Início, Galeria e
Rede e presente em Este Computador e nas pastas. O app o mantinha após `Lixeira` e `Rede` (copiado de Este Computador); agora a Lixeira e a Rede terminam em `glifo › Lixeira` / `glifo › Rede` (como o Início),
e dentro da Lixeira o nome segue com chevron (há uma pasta depois). **Subir** na raiz da Lixeira (e de Início, Este Computador, Rede) leva à Área de Trabalho (UIA: `Até "Área de Trabalho"`), antes ficava
desabilitado; detalhes, medidas das placas de hover e testes em `address-hover.md`. Glifo: o monitor (silhueta no tema Windows, `computer`
colorido no Fluent) para a Lixeira; globo+monitor para a Rede (inalterado, medido). Hosts remotos (`sftp://`, `smb://`...) e `search://`/`menu://` não mudam (sem nome medido).

**Modo de edição (INFERIDO, não medido):** o campo da raiz de um lugar (Lixeira, Rede) mostra o NOME, selecionado, como Início e Este Computador (estes foram medidos na VM,
`address-bar-start.md`); uma pasta dentro da Lixeira mostra o URI (`trash:///pasta`). Enter no nome intacto volta ao lugar. **Digitar** o nome (qualquer caixa, espaços ao redor)
ou o URI (`trash:///`) e Enter leva ao lugar (`uriForTypedName`): nunca a uma pasta de mesmo nome no diretório de trabalho. Trocar para o URI cru no editor = uma linha em `polishEditor`.

**Testes:** `tst_addressstart` (`explorer-addressstart`, `-dpr-1.5`, `-dpr-2`): nome/estrutura/pixels (ícone, chevron 5 px em +51, nome em +74) para Lixeira, Rede, Este Computador, claro e
escuro; nenhum crumb com `:///`; `Lixeira › pasta`; campo de edição; digitar `Lixeira`, `  lixeira `, `trash:///`, `Rede`, `este computador`, `Início`; mapeamento puro. RED (mapeamento da Lixeira e
da Rede desligado = comportamento antigo): 10 falhas; GREEN depois. `tst_trashlive` (`nav-trash-live`): painel, três camadas, claro/escuro (RED: papel fixo = 6 falhas; sem atualização ao
vivo = 6 falhas). Latência medida: ~0,3 s (debounce de 250 ms do libfm), até ~1,5 s com a máquina carregada; o orçamento por transição no teste é 6 s e avisa acima de 2 s.
