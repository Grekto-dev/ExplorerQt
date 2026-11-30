# Diálogo comum de arquivo: MEDIDO × IMPLEMENTADO (FD-3)

Autor: Grekto. Ramo `phase8/w31-fd`. O diálogo REAL (`explorerqt --file-dialog open|save|folder`, sem dono, `EXPLORER_DIALOG_CHROME=mask`) foi aberto num **Xephyr privado**
(1280x800, `-dpi 96`, metacity, `QT_FONT_DPI=96`, `QT_SCALE_FACTOR=1`, `LC_ALL=pt_BR.UTF-8`, `EXPLORERQT_LANG=pt_BR`, 100 % DPI), com uma pasta fixture de 30 itens (as 6 pastas e
3 arquivos da pasta `w31-fixtures` do Windows, com as mesmas datas, mais 21 `relatorio-NN.txt` e 3 `imagem-N.png`), e capturado por `import -window root`. A referência é o quadro
visível 706x473 (DWM, em (235,137)) dos PNG de `.state/p8/w31-ref/{open-light,save-light,folder-light,dark}`. Os números abaixo saem dos PIXELS das duas imagens (script
`w31-meas.py`: varredura de linhas/colunas por cor), não de constantes do código. Imagens lado a lado (esquerda Windows, direita ExplorerQt): `file-dialog-compare/*.png`.
Capturas finais completas (não commitadas): `.state/w31-shots/` do worktree.

![Abrir, claro](file-dialog-compare/open-light.png)
![Salvar como, claro](file-dialog-compare/save-light.png)
![Selecionar pasta, claro](file-dialog-compare/folder-light.png)
![Abrir, escuro](file-dialog-compare/open-dark.png)
![Salvar como, escuro](file-dialog-compare/save-dark.png)
![Selecionar pasta, escuro](file-dialog-compare/folder-dark.png)

## 1. MEDIDO × IMPLEMENTADO (números)

| Elemento | MEDIDO (Windows 11) | IMPLEMENTADO (pixels da captura) | |
|---|---|---|---|
| Quadro visível | 706x473 | 706x473 (janela X 706x473 em `mask`; com compositor há mais 24 px de sombra por lado) | igual |
| Mínimo | 611x299 | 611x299 (`tst_filedialog`: `setMinimumSize`) | igual |
| Barra de título | 31 px, Mica #F9F1F0 (claro) / #2C1B1A (escuro), ícone 16x16 do dono, só ×, título Segoe UI | 31 px, #F3F3F3 / #202020, sem ícone (o CLI não tem dono), só ×, título Noto Sans | cor e ícone diferem (Mica depende do papel de parede) |
| Barra de endereço | 341x34 em (138,41); borda 1 px #D9D9D9, cantos retos | 341x34 em (138,41) (linhas 41 e 74, colunas 138 e 478); borda #D9D9D9, cantos retos | igual |
| Pesquisa | controle 204x36 em (490,40); caixa 202x34, borda x 491 e 692 | caixa 202x34, borda x 491 e 692 (antes da correção: 490/693 = 204x36) | igual |
| Barra de comandos | 31 px (30 linhas #F5F6F7 + fio #E8E9EA na 116) | linhas 86..115 (30) + fio na 116 | igual |
| Painel de navegação | 154 px de largura | 154 px (`kNavPaneWidth`, `tst_fdparts`) | igual (conteúdo: lugares do Linux) |
| Cabeçalho | 25 px pintados + 4 px antes da 1ª linha | 29 px (teste `theListKeepsItsMeasuredGeometryInsideTheDressedDialog`); antes da correção 36 px | igual |
| 1ª linha (centro do texto) | y = 160 | y = 159,5 (antes: 166,5) | ±0,5 px |
| Passo das linhas | 28 px | 28 px | igual |
| Rodapé Abrir / Pasta | linhas #F0F0F0 391..471 = 81 px (+ a borda do quadro na 472) | 391..471 = 81 px (antes: 390..471 = 82) | igual |
| Rodapé Salvar | bloco #F9F9F9 316..415 (100 px) + faixa #F0F0F0 416..471 (56 px) = 156 px | bloco 316..415 + faixa 416..471 (antes: 314/414) | igual |
| Pergunta (pendência 3) | a lista do Salvar termina 75 px mais acima (UIA: painel 198 px contra 274 px no Abrir) | o rodapé do Salvar TEM mais que 82 px no Windows (156): não é bug do lote footer | igual |
| Botões | 88x26 (face 86x24: cols 501..686 Abrir+Cancelar; Salvar 502..585, Cancelar 602..685) | faces nas mesmas linhas 431..452 e colunas 502..585 / 602..685 | igual (±1 px no Abrir) |
| Botão Selecionar pasta | 125x26 | face 480..585 (106 px) = a mesma do Windows | igual |
| Cor do rodapé | #F0F0F0 / #383838 | #F0F0F0 / #383838 | igual |
| Cor da lista, painel, cabeçalho | #FFFFFF / #191919 | #FFFFFF / #191919 | igual |
| Faixa de endereço | #FFFFFF / #191919 | #FFFFFF / #191919 | igual |
| Barra de comandos | #F5F6F7 / #202020 | #F5F6F7 / #202020 | igual |

Tabelas brutas do script (`w31-meas.py`, uma por caso; "medido" = Windows, "implementado" = captura):


| open-light | medido (Windows) | implementado |
|---|---|---|
| borders@y57 | [16, 62, 138, 282, 456, 478, 491, 511] | [138, 478, 491, 692] |
| addr box rows (x=300) | [41, 74] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(86, 94, 9), (106, 115, 10)] |
| footer rows (x=20) | [(391, 471, 81)] | [(391, 471, 81)] |
| name text rows centres | [119.0, 129.0, 133.0, 160.0, 188.0, 219.0, 245.5, 273.5, 301.5] | [159.5, 187.5, 218.5, 245.0, 267.0, 273.5, 300.5, 328.5, 355.5] |
| row pitch | [10.0, 4.0, 27.0, 28.0, 31.0, 26.5, 28.0, 28.0] | [28.0, 31.0, 26.5, 22.0, 6.5, 27.0, 28.0, 27.0] |
| button face rows | [(420, 421), (431, 452)] | [(420, 421), (431, 452)] |
| button face cols | [(501, 686, 186)] | [(502, 685, 184)] |
| px list bg (300,200) | #ffffff | #ffffff |
| px footer bg (20,450) | #f0f0f0 | #f0f0f0 |
| px title (300,10) | #f9f1f0 | #f3f3f3 |
| px nav strip (300,45) | #ffffff | #ffffff |
| px header (300,130) | #ffffff | #ffffff |

| save-light | medido (Windows) | implementado |
|---|---|---|
| borders@y57 | [16, 62, 138, 282, 456, 478, 491, 511] | [138, 478, 491, 692] |
| addr box rows (x=300) | [41, 74] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(86, 94, 9), (106, 115, 10)] |
| footer rows (x=20) | [] | [(416, 471, 56)] |
| name text rows centres | [119.0, 129.0, 133.0, 160.0, 188.0, 219.0, 245.5, 273.5, 296.5] | [159.5, 187.5, 218.5, 245.0, 267.0, 273.5, 298.0, 337.5, 362.5] |
| row pitch | [10.0, 4.0, 27.0, 28.0, 31.0, 26.5, 28.0, 23.0] | [28.0, 31.0, 26.5, 22.0, 6.5, 24.5, 39.5, 25.0] |
| button face rows | [(431, 452)] | [(431, 452)] |
| button face cols | [(502, 585, 84), (602, 685, 84)] | [(502, 585, 84), (602, 685, 84)] |
| px list bg (300,200) | #ffffff | #ffffff |
| px footer bg (20,450) | #f0f0f0 | #f0f0f0 |
| px title (300,10) | #f9f1f0 | #f3f3f3 |
| px nav strip (300,45) | #ffffff | #ffffff |
| px header (300,130) | #ffffff | #ffffff |

| folder-light | medido (Windows) | implementado |
|---|---|---|
| borders@y57 | [16, 62, 138, 282, 456, 478, 491, 511] | [138, 478, 491, 692] |
| addr box rows (x=300) | [41, 74] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(86, 94, 9), (106, 115, 10)] |
| footer rows (x=20) | [(392, 471, 80)] | [(391, 471, 81)] |
| name text rows centres | [119.0, 129.0, 133.0, 160.0, 188.0, 219.0, 245.5, 273.5, 301.5] | [159.5, 187.5, 218.5, 245.0, 267.0, 273.5, 300.5] |
| row pitch | [10.0, 4.0, 27.0, 28.0, 31.0, 26.5, 28.0, 28.0] | [28.0, 31.0, 26.5, 22.0, 6.5, 27.0] |
| button face rows | [(431, 452)] | [(431, 452)] |
| button face cols | [(480, 585, 106), (602, 685, 84)] | [(480, 585, 106), (602, 685, 84)] |
| px list bg (300,200) | #ffffff | #ffffff |
| px footer bg (20,450) | #f0f0f0 | #f0f0f0 |
| px title (300,10) | #f9f1f0 | #f3f3f3 |
| px nav strip (300,45) | #ffffff | #ffffff |
| px header (300,130) | #ffffff | #ffffff |

| open-dark | medido (Windows) | implementado |
|---|---|---|
| borders@y57 | [115, 117, 184, 191, 195, 198, 205, 208] | [0, 80, 89, 138, 478, 491, 692, 705] |
| addr box rows (x=300) | [56, 60] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(1, 30, 30), (86, 94, 9)] |
| footer rows (x=20) | [(391, 471, 81)] | [(391, 471, 81)] |
| name text rows centres | [119.0, 130.5, 160.0, 188.0, 219.0, 245.5, 273.5, 301.5, 328.5] | [119.5, 128.0, 131.0, 134.0, 159.5, 187.5, 218.5, 245.0, 267.0] |
| row pitch | [11.5, 29.5, 28.0, 31.0, 26.5, 28.0, 28.0, 27.0] | [8.5, 3.0, 3.0, 25.5, 28.0, 31.0, 26.5, 22.0] |
| button face rows | [(420, 421), (431, 452)] | [(420, 421), (431, 452)] |
| button face cols | [(501, 686, 186)] | [(502, 685, 184)] |
| px list bg (300,200) | #191919 | #191919 |
| px footer bg (20,450) | #383838 | #383838 |
| px title (300,10) | #2c1b1a | #202020 |
| px nav strip (300,45) | #191919 | #191919 |
| px header (300,130) | #191919 | #191919 |

| save-dark | medido (Windows) | implementado |
|---|---|---|
| borders@y57 | [115, 117, 184, 191, 195, 198, 205, 208] | [0, 80, 89, 138, 478, 491, 692, 705] |
| addr box rows (x=300) | [56, 60] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(1, 30, 30), (86, 94, 9)] |
| footer rows (x=20) | [(315, 442, 128)] | [(316, 471, 156)] |
| name text rows centres | [119.0, 130.5, 160.0, 188.0, 219.0, 245.5, 273.5, 297.0, 326.0] | [119.5, 128.0, 131.0, 134.0, 159.5, 187.5, 218.5, 245.0, 267.0] |
| row pitch | [11.5, 29.5, 28.0, 31.0, 26.5, 28.0, 23.5, 29.0] | [8.5, 3.0, 3.0, 25.5, 28.0, 31.0, 26.5, 22.0] |
| button face rows | [(431, 452)] | [(431, 452), (472, 472)] |
| button face cols | [(502, 585, 84), (602, 685, 84)] | [(502, 585, 84), (602, 685, 84)] |
| px list bg (300,200) | #191919 | #191919 |
| px footer bg (20,450) | #383838 | #383838 |
| px title (300,10) | #2c1b1a | #202020 |
| px nav strip (300,45) | #191919 | #191919 |
| px header (300,130) | #191919 | #191919 |

| folder-dark | medido (Windows) | implementado |
|---|---|---|
| borders@y57 | [115, 117, 184, 191, 195, 198, 205, 208] | [0, 80, 89, 138, 478, 491, 692, 705] |
| addr box rows (x=300) | [56, 60] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(1, 30, 30), (86, 94, 9)] |
| footer rows (x=20) | [(392, 471, 80)] | [(391, 471, 81)] |
| name text rows centres | [119.0, 130.5, 160.0, 188.0, 219.0, 245.5, 273.5] | [119.5, 128.0, 131.0, 134.0, 159.5, 187.5, 218.5, 245.0, 267.0] |
| row pitch | [11.5, 29.5, 28.0, 31.0, 26.5, 28.0] | [8.5, 3.0, 3.0, 25.5, 28.0, 31.0, 26.5, 22.0] |
| button face rows | [(431, 452)] | [(431, 452), (472, 472)] |
| button face cols | [(480, 585, 106), (602, 685, 84)] | [(480, 585, 106), (602, 685, 84)] |
| px list bg (300,200) | #191919 | #191919 |
| px footer bg (20,450) | #383838 | #383838 |
| px title (300,10) | #2c1b1a | #202020 |
| px nav strip (300,45) | #191919 | #191919 |
| px header (300,130) | #191919 | #191919 |

Nota sobre as tabelas brutas do escuro: o script procura a borda #3A3A3A (INFERIDA) nas caixas; no Windows escuro a borda real tem outra cor, então "borders@y57" e
"addr box rows" do Windows escuro não são confiáveis (as linhas do claro são). As linhas de rodapé, botões, texto das linhas e cores de fundo valem nos dois temas.

## 2. Diferenças VISUAIS que restam (olhando as imagens lado a lado)

Ordem de cima para baixo. **[caro]** = não é barato (fica para um lote próprio), **[fonte]** = depende de fonte/plataforma, **[ok]** = escolha consciente.

1. **Ícone do app na barra de título** (16x16 do dono): o CLI não tem dono. [barato quando há dono: herdar `windowIcon` do pai; não feito]
2. **Cor da barra de título**: Windows Mica (#F9F1F0 claro / #2C1B1A escuro, varia com o papel de parede); aqui #F3F3F3 / #202020 neutros. [ok]
3. **Barra de endereço sem o chevron do histórico e o botão Atualizar (↻)** dentro da caixa (Windows: 68 px à direita da trilha). A trilha ocupa a caixa toda. [caro: a `Fm::PathBar` não tem esse miolo; precisa de um contêiner com a borda]
4. **Migalhas**: aqui o caminho real (do Linux) com `…`, `>`; o Windows mostra `« Público > w31-fixtures >` com o ícone de pasta antes. Sem ícone de pasta na trilha. [caro]
5. **Lupa da pesquisa**: a do Windows é pequena e cinza (ícone antigo inclinado); a nossa é maior e preta. [barato, mas é um ícone de `ExplorerIcons`: fora do lote]
6. **Barra de comandos**: faltam o botão "Painel de visualização" e o "?" (Ajuda); o ícone do modo de exibição é outro (lista com marcadores contra linhas finas). Documentado em `file-dialog-parts.md` (NÃO FEITO de propósito). [ok]
7. **Painel de navegação**: conteúdo do Linux (Início, Área de Trabalho, Lixeira, Este Computador, Rede) em vez de Vídeos/Capturas/Público/mg/Windows (C:); ícones do tema do app. Não rola até "Vídeos" porque o `PlacesModel` tem poucas linhas. [ok]
8. **Seta de ordenação** ao lado do "Nome": agora aparece (a skin deixou de tirar o estilo do cabeçalho), 1 px mais abaixo que a do Windows. [fonte/ok]
9. **Fonte**: Segoe UI no Windows; Noto Sans (ou a do tema GTK no escuro: o escuro foi capturado com `QT_QPA_PLATFORMTHEME=gtk3`, fonte mais larga) aqui: textos ~8 % mais largos, por isso "Pasta de arquivos" e "Documento de Texto" cortam um pouco mais cedo
   (a coluna Tipo, 120 px, corta "Documento de Te…" nos dois, mas o nosso corta antes). Os nomes cortados têm tooltip idêntico (regra do audit). [fonte]
10. **Salvar: falta o link "^ Ocultar pastas"** no canto inferior esquerdo do rodapé (Windows: abre/fecha a lista e o painel e encolhe a janela). [caro: muda a altura da janela]
11. **Alça de redimensionar** (pontinhos no canto inferior direito): não desenhada (a janela redimensiona pelas bordas). [barato, mas é do `ExplorerDialogChrome`: outro lote]
12. **Campo "Pasta:" do seletor de pasta**: Windows desenha um campo plano com sublinhado azul de foco; o nosso é a caixa com borda de 1 px como o campo Nome. [barato; não feito]
13. **Escuro**: a tabela de cores bate (lista #191919, rodapé #383838, botões); a borda das caixas de endereço/pesquisa no escuro é INFERIDA (#3A3A3A) e não foi comparada pixel a pixel.

## 3. O que esta rodada corrigiu (todas com teste)

| Achado na comparação | Causa | Correção | Teste |
|---|---|---|---|
| cabeçalho da lista 36 px, 1ª linha 6,5 px abaixo, linha cinza em volta da lista | a folha genérica da skin (`QAbstractItemView {border}`, `QHeaderView::section {padding}`, `QScrollBar` 12 px) vazava para a lista | `withoutViewRules` tira essas regras da folha do `ExplorerFileDialog` | `theListKeepsItsMeasuredGeometryInsideTheDressedDialog` (RED: cabeçalho 36 ≠ 29) |
| rodapé 1 px (Abrir/Pasta) e 2 px (Salvar) mais alto que o do Windows | alturas 82/158 do lote footer eram "com a borda" | 81/156; campos do Salvar em y 10/35, botões em 113 | `tst_fdfooter` (`open/folder/saveFooterHas…`), `theFooterHasTheMeasuredHeightInEveryMode` |
| caixa de pesquisa 204x36 (o Windows desenha 202x34 dentro do controle de 204x36) | geometria do `QLineEdit` = o controle | `setGeometry(+1,+1, -2,-2)` | `theSearchBoxDrawsItsMeasuredBorderInsideTheSlot` |
| cantos arredondados na barra de endereço e na pesquisa | `border-radius:4px` na folha das partes | `0` (o Windows é reto) | visto nas capturas |
| CLI em pt_BR mostrava "File folder", "Date modified", "Text Document" | o CLI não carregava o catálogo `pt*` | carrega (a fonte das strings da lista é inglês) | captura + `cli-boundary` |
| X do quadro "não fechava" nas varreduras | o escudo de 400 ms engole o clique logo após abrir | `setInputShieldMsForTesting(0)` na varredura da skin | `escapeAltF4AndTheXCloseEveryDressedDialog` |

## 4. Não verificado / incertezas

- A fonte do Windows (Segoe UI) não existe no Linux: toda comparação de largura de texto é aproximada.
- O Xephyr não tem compositor: o quadro foi capturado em `EXPLORER_DIALOG_CHROME=mask` (cantos por máscara, sem sombra). A sombra (24 px) e os cantos translúcidos são cobertos por `dialogtheme`
  (`cornersTransparent=4/4`) e não por esta comparação.
- O escuro foi capturado com o tema GTK3 escuro (`GTK_THEME=Adwaita:dark`): a fonte vem do tema, não do padrão do app.
- DPR 1,25/1,5/2 e fontes 120/150 % NÃO foram comparados com o Windows (só o 100 %): ver o item abaixo.
- **Text-fit a 120 / 150 % de fonte do diálogo novo falha** (larguras fixas medidas: botões 88 px, "Organizar" 95 px, coluna de data 144 px, combo Tipo 188 px). As varreduras `dialogskin-textfit-*` e
  `dialogtheme-textfit-*` PULAM os casos `explorerfd*` (comentário no código) até o FD-4 (`filedialog-look`) decidir como o diálogo cresce com a fonte; o que o audit achou em 120 %:
  `Organizar`/`Nova pasta` (sizeHint 105/101 > 95/89), `Cancelar` (101 > 88), rótulo `Nome:` (24,5 > 24 px), colunas de data (146 > 128 px), combo Tipo (texto de 177 px num campo de 152 px).
