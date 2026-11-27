# Menus e popups transitórios (lote L7)

Medidas do Windows 11 pt-BR (1440x900, 96 DPI, claro e escuro): `.state/p8/w8-ref/M-F/RESUMO.md` (menu da aba, menu de soltar com o
botão direito, tooltip do botão, sugestões da barra de endereço, «abrir muitos itens») e `.state/p8/w11-ref/2-tooltips/RESUMO.md`
(tooltip do item da lista, de outro agente: aqui só se mantém a coerência). Código: `pcmanfm/explorertransient.{h,cpp}` (módulo novo, todo
o texto e estilo dos quatro itens), com ganchos pequenos em `application.cpp`, `explorerchrome.cpp`, `explorercontextmenu.{h,cpp}`,
`explorerstyle_nav.cpp` e `mainwindow.cpp`. Testes: `tests/transient/tst_transient.cpp` (25 casos).

## 1. Menu de soltar com o botão direito

| medido | no app |
|---|---|
| `Copiar aqui`, **`Mover para cá`**, `Criar atalhos aqui`, separador, `Cancelar` (texto exato; o enunciado dizia «Mover aqui», a captura diz «Mover para cá» e vale a captura) | os mesmos textos (`tr()`, contexto `PCManFM::ExplorerTransient`; en: Copy here / Move here / Create shortcuts here / Cancel) |
| menu clássico (cantos pequenos, linha de 22 px, texto a 39 px da borda, bordas `#3E3E3E`/`#E5E5E5`, fundo `#2B2B2B`/`#F9F9F9`) em qualquer configuração | `ExplorerContextMenu::applyClassicStyle` (as MESMAS constantes do menu clássico e do menu do painel de navegação: nenhum estilo paralelo) |
| `Cancelar` e Esc fecham sem copiar | idem (teste com o menu real do libfm: Esc não copia nem move nada) |

Onde aparece: (a) o menu do painel de navegação (`askDropAction`, `explorerstyle_nav.cpp`: o corpo virou uma chamada a
`ExplorerTransient::askDropAction`); (b) o menu do libfm (`Fm::DndActionMenu`, usado pela vista de pastas e pelas árvores num arraste com
o botão direito e num arraste entre sistemas de arquivos): a classe não é exportada nem alterável sem tocar o overlay, então um filtro de
eventos do aplicativo (`ExplorerTransient::install`, no `Polish` do menu) reconhece as linhas pelas palavras do libfm (fonte e traduzida),
troca o texto, tira o ícone de «Copy here» e aplica o estilo clássico. O arraste com o botão esquerdo na mesma unidade continua a mover
sem menu (`View::eventFilter`, já era assim).

**Divergências deliberadas / inferidas**
* **Nenhuma linha em negrito.** O Windows põe em negrito a ação padrão (Mover na mesma unidade; «Copiar para cá» entre unidades, NÃO
  MEDIDO). Aqui o menu nunca sabe qual é o padrão (o libfm não o diz) e um «padrão» em negrito sobre uma ação destrutiva (Mover) é
  enganoso: nada vem armado ao abrir (`activeAction() == nullptr`); a primeira tecla Enter só arma a primeira linha (Copiar — o QMenu faz
  isso), a segunda executa.
* Linha de 24 px (constante do menu clássico, `kItemHeight`) em vez de 22 px; largura = texto + 36 + 76 (regra do menu clássico): 204x113
  px com a fonte do app contra 190x103 na VM (fonte Segoe UI). Aceito para não criar um segundo estilo.
* Aceleradores **inferidos** (a captura não mostra os sublinhados): `C`opiar, `M`over, `a`talhos, `n` de Cancelar (en: C, M, S, A); únicos
  no menu, sublinhados só depois de Alt (o `MnemonicStyle` do menu clássico).
* «Copiar para cá» entre unidades e o texto sem ações possíveis («Cannot drop here» do libfm, que continua com o texto do libfm): NÃO MEDIDOS.

## 2. Menu de contexto da aba

Medido: `Fechar guia` (`Ctrl+W` à direita, ícone X), `Fechar outras guias` e `Fechar guias à direita` (sem ícone, **desabilitados com 1 aba**),
`Duplicar guia` (ícone de duas folhas), sem separadores; menu moderno (cantos 8 px, borda 1 px) no ponto do clique.

No app: `ExplorerTransient::buildTabMenu` (4 linhas na mesma ordem; o atalho vai no texto, depois de um TAB, para não registrar um segundo
`Ctrl+W`), estilo `ExplorerAnimation::styleMenu` (`menuStyleSheet`: as constantes dos menus modernos do app; passo 32 px) mais a janela
translúcida quando há compositor (os cantos de 8 px aparecem; sem compositor fica quadrado, como os outros menus). Ícones: `close` e `copy`
do conjunto de ícones (o desenho de «duplicar» da Microsoft não é copiado: **inferido** com a folha dupla). Textos pt/en com `tr()`;
sem aceleradores (o menu do Windows não tem; os do menu clássico são só do clássico).

Habilitação: `Fechar outras guias` com mais de 1 aba; `Fechar guias à direita` só se há aba à direita (**inferido**: só com 1 aba foi medido).
`Duplicar guia` abre uma aba nova com o mesmo caminho (`addTab(page->path(), viewFrame)`; o Windows não foi medido depois do clique).

Hunk em `mainwindow.cpp` (`MainWindow::tabContextMenu`, ~35 linhas trocadas por ~12): sai o menu antigo (`Fechar guias anteriores/seguintes/
outras` condicionais + «Configurações de visualização personalizadas»). Efeitos declarados: (i) `Fechar guias anteriores`
(`actionCloseLeft`) deixa de ter entrada na interface (o Windows não tem; o slot continua, `closeOtherTabs` o usa); (ii) as ações de
visão personalizada continuam no submenu «Configurações de visualização personalizadas» do menu Exibir do menu avançado.

## 3. Tooltips

| medido | no app |
|---|---|
| atraso ≈ 0,9–1,0 s (botão), 0,8–1,05 s (item) | `SH_ToolTip_WakeUpDelay` = 1000 ms (`application.cpp`, antes 500 ms «partB») |
| botão da barra de comandos: 64x29, **centrado no botão e 3 px acima** dele, texto a 10 px da borda; escuro `#2C2C2C`, texto `#FFFFFF`, SEM borda visível, cantos ≈4 px; claro `#F9F9F9`, borda `#E5E5E5`, texto `#1B1B1B`, cantos ≈4 px | `ExplorerTransient` trata o `QEvent::ToolTip` dos botões da barra (`explorerCommands`): `QToolTip::showText` + posição (centro − metade da largura, base 3 px acima), folha própria do rótulo (`commandTipStyleSheet`, acolchoamento `kCommandTipPadX/Y`), re-posiciona a cada `Resize`. Medido no app: 64x30 para «Recortar» |
| item da lista (outro agente): escuro `#2B2B2B`/`#767676`, cantos retos; claro `#F9F9F9`/`#E5E5E5`, ≈3 px; altura 15·N+5, tinta a 6–7 px | `QToolTip` global em `explorerStyleSheet` → `ExplorerTransient::tooltipStyleSheet` (cor/borda/raio por tema; acolchoamento `0 2px`, a tinta fica a ≈7 px) |

* O token claro de borda (`#e9e9e9`) foi substituído pelo medido `#e5e5e5` (valor local, o token em `explorertokens.h` ficou como estava).
* Janela translúcida (cantos arredondados) só com compositor; sem ele, o tooltip fica quadrado (folha `border-radius:0`).
* **Não feito / inferido**: sombra do tooltip (direita/baixo, 4–5 px na VM; o app não desenha, o compositor do sistema pode dar a dele);
  texto claro do item `#575757` (a VM) contra `#1b1b1b` do app (um só tom; contraste ≥ 4,5:1 nos dois); tooltips dos botões da barra de
  endereço e das abas ficam com a posição padrão do Qt (NÃO MEDIDO).
* Descoberta técnica: um seletor de propriedade dinâmica (`QToolTip[x="y"]`) não é reavaliado para o rótulo da dica (e a propriedade só vale
  após `unpolish/polish`); por isso o tipo «comando» usa a folha do próprio rótulo.

## 4. Popup de sugestões da barra de endereço

Medido (`C:\Us`): encaixado sob o campo, largura do campo (852 px), 124 px de altura com 3 linhas (3·40 + 4), texto a 16 px da borda, sem
ícone, sem linha destacada, cantos inferiores ≈8 px; escuro fundo `#2C2C2C`, borda `#121212`, texto `#E0E0E0`; claro `#F9F9F9`, `#D2D2D2`.

No app: `ExplorerTransient::dressCompleter` (chamado pelo filtro no `Polish` de todo `Fm::PathEdit`: a barra e o editor embutido do
breadcrumb) veste o popup do `QCompleter` (um `QListView`): folha `suggestStyleSheet` (linha 40 px, texto a 16 px, destaque = cor de hover do
menu clássico), superfície pintada pelo próprio popup (cantos inferiores de 8 px, superiores retos; janela translúcida só com compositor,
senão moldura quadrada), geometria própria: `x` e largura da barra de endereço (`QWidget#explorerAddress` ancestral, senão o campo),
logo abaixo (ou acima se não cabe), altura `min(linhas, 7)·40 + 4`, refeita quando o popup abre, a janela é redimensionada/movida e o
`QCompleter` redimensiona o popup depois de abri-lo. O popup não pega o foco (o `QCompleter` o põe como proxy do campo; testado: o foco
continua no campo e a digitação chega nele).

**Inferido**: altura máxima 7 linhas (o Windows mostrou 3), barra de rolagem fina, cor da linha em destaque (hover do menu clássico),
ausência de sombra própria, sem efeito de entrada.

## 5. Selecionar 25/100 arquivos e Enter

O Windows 11 abre **15** itens, sem aviso (25 `.txt` → 15 abas do Bloco de notas; 100 → f001…f014 + f100). O app **pergunta antes** quando há
mais de 20 itens (`View::onFileClicked` e `Fm::FileMenu::onOpenTriggered`): caixa «Muitos arquivos» / «Deseja abrir esses N arquivos?»,
Sim/Não, **foco e Esc em «Não»**. **Divergência deliberada, mais segura**: não se muda o comportamento (abrir dezenas de janelas por um
Enter involuntário é o risco que a pergunta evita); o limite silencioso de 15 do Windows NÃO é copiado. Validado em
`tests/transient` (pt_BR e en, 25 arquivos selecionados na vista real, Enter): título e texto da caixa, botão padrão = botão que
responde «Não», nada é aberto ao fechar com Esc. A caixa já está vestida (L1: `ExplorerMessageBoxFilter`, `Yes/No` com Esc = Não).

## 6. Testes (`tst_transient`, ctest `transient-dpr1/15/2`, `-font12/15`, `-clean`)

Textos exatos pt/en e ordem dos três menus (incl. o menu REAL do libfm acionado por um drop sobre uma pasta); só as ações possíveis;
Esc fecha; setas/Enter/Esc/aceleradores (únicos; a letra aciona); nada armado nem em negrito ao abrir; a aba pela janela real (Esc não muda
nada, Duplicar, Fechar, Fechar à direita, 1 aba: linhas desabilitadas); contraste ≥ 4,5:1 medido em pixels com a folha de estilo REAL do
app (janela dona com `QWidget { color: … }`) em claro e escuro: linhas dos menus (normal e sob o cursor), tooltip, popup; tooltip centrado
e 3 px acima, 64x30, cores e borda medidas, cantos; popup com 0 (não abre), 1, 3, 15 e 500 linhas (largura da barra, 124 px, máximo de 7
linhas, rolagem), acompanha o redimensionamento e o movimento da janela, não rouba o foco, cores/borda/destaque/cantos; ajuste do
texto (menus, tooltip, popup) em pt/en e com fonte 120 %/150 %; DPR 1/1,5/2.

## 7. Lacunas

Capturas só offscreen (sem compositor real; os cantos translúcidos foram vistos no offscreen e checados por alfa, não em um X com
compositor); sem VM para uma nova comparação lado a lado; sombras dos popups, animações, o Enter sobre o menu da aba no Windows e o
menu de soltar entre unidades não foram medidos.
