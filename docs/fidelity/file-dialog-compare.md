# Diálogo comum de arquivo: MEDIDO × IMPLEMENTADO (FD-3, atualizado no FD-4)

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

### 1.1 Tamanho padrão 981x690 (pedido do usuário, 2026-12-01, medido numa captura dele)

O Windows mede **706x473** (mínimo 611x299). O usuário pediu primeiro uma janela 15 % maior (812x544) e depois mandou uma captura do diálogo que o portal abriu para o
Chrome dizendo "é esse o tamanho de tela que quero". O tamanho PADRÃO de abertura (quando não há tamanho lembrado para a chave) passou a ser o dessa captura:
**981x690** em TODOS os modos, idiomas e temas (Abrir, Salvar, Pasta; `ExplorerFileDialogSize` em `explorerfiledialog.h`, com `static_assert`).

**Como a medida foi tirada** (captura `dashboard_..._image_9a1184.png`, 982x692 px, escuro, perfil visual-preview, ícones Hayden): a imagem NÃO é só a moldura. Ela traz
3 px de sombra à esquerda (colunas 0..2 em #0C0C0C/#0B0B0B/#0D0D0D) e 2 px embaixo (linhas 690..691 em #0E0E0E), nenhuma em cima (a borda #3D3D3D de 1 px está na linha 0)
e o recorte cortou a borda direita. A borda esquerda está na coluna 3 e a de baixo na linha 689; a direita fica fora da imagem, mas o arco do canto superior direito
(colunas 976..981, linhas 0..3) é o espelho exato do canto esquerdo (colunas 3..10), o que a põe na coluna 983. Moldura = colunas 3..983 = **981** de largura,
linhas 0..689 = **690** de altura (a moldura conta de borda a borda, como os 706x473 do Windows e como `visibleSize()`). A mesma contagem em 982x692 daria 1 px e 2 px de
sombra a mais: foi descartada porque os pixels de sombra estão na imagem.

Regras:

* **Só a janela cresce.** As demais medidas NÃO escalam: linhas 28 px, cabeçalho 25 px (29 com os 4 px antes da 1ª linha), botões 88x26, rodapé 81/156 px, painel de
  navegação 154 px (+ o extra dos rótulos longos, `navExtraWidth`), barra de comandos 31 px, e o **mínimo 611x299 continua o medido** (o extra do painel só sobe o mínimo).
* **A largura de abertura é o total, em qualquer idioma**: o painel de rótulos longos (pt-BR, +20..47 px) toma o espaço da lista, a janela não cresce com ele (antes crescia, porque
  a base era o 706 medido). Assim o usuário vê o que mandou na captura. Na captura o painel tem ~201 px e uma barra de rolagem: não há prova de que seja o padrão
  (154 + extra) ou uma largura que ele arrastou, então o padrão do painel NÃO mudou.
* **O espaço a mais vai para a lista** (544 -> 819 px de largura em inglês): a barra de endereço estica, a pesquisa mantém 202x34;
  Data 144 / Tipo 120 / Tamanho 80 mantêm as larguras medidas e só **Nome** cresce (`ExplorerFdView::fitColumns`: Nome = max(272, viewport - Data - Tipo - Tamanho); no
  Windows redimensionado, round2/H, "Nome é a que cresce"). Na largura medida (ou menos) Nome fica 272 e o Tamanho é alcançado rolando, como no Windows.
* **"Ocultar pastas"** (Salvar): a janela encolhida é a medida (linha do endereço + rodapé) vezes o fator da ALTURA de abertura (690/473 = 1,459), nunca abaixo do mínimo;
  mostrar as pastas volta ao tamanho de antes.
* **Tamanho lembrado por chave** (`file-dialog-windows.json`) vence o padrão: o padrão vale na primeira abertura de cada chave (§1.2: o CLI também lembra, por aplicativo).
* **Tela pequena**: o tamanho é limitado pela área disponível (como antes), nunca abaixo do mínimo (CTest `filedialog-smallscreen`, tela de 700x500).
* O `QFileDialog` do caminho de volta (`EXPLORER_FILE_DIALOG=qt`) e a skin usam o mesmo tamanho.
* Testes: `tst_fdlook` (`theDialogOpensAtTheSizeOfTheUsersCapture`: en/pt_BR x claro/escuro x Abrir/Salvar/Pasta, em DPR 1/1,5/2;
  `theWindowOpensAtTheUsersSizeInEveryLanguage`; `theExtraRoomGoesToTheNameColumnAndNothingElseScales`; `hidingTheFolders...`; `aSmallScreenLimitsTheOpeningSize`),
  `tst_filedialog` (tamanho lembrado vence; bordas da moldura), `tst_dialogskin`, `tests/test_fd_xephyr.py` (janela real). Mutação: voltar a 812x544 derruba.

### 1.2 O que o diálogo lembra (pedido do usuário: "o tamanho das colunas e da barra lateral esquerda deve ser persistente")

* **Chave.** `file-dialog-windows.json` guarda uma entrada por chave (como o Windows, que lembra por GUID do cliente): no CLI a chave é `--remember-key K`; o **backend do portal**
  passa o `app_id` que o portal manda em `OpenFile`/`SaveFile` (ex. `com.google.Chrome`), só se for nome simples (`[A-Za-z0-9][A-Za-z0-9._-]{0,79}`); vazio (aplicativo fora de sandbox) ou
  qualquer outra coisa (`../x`, espaço, quebra de linha, mais de 80) vira `portal`. Cada aplicativo acha o diálogo como o deixou; o padrão 981x690 vale na primeira abertura de cada chave.
* **O que é gravado:** `x,y,w,h` da moldura, `nav` (largura do painel, só se o usuário arrastou) e `cols` (4 inteiros: Nome, Data, Tipo, Tamanho; 0 = automática). **Só entra larguras que o USUÁRIO
  mudou** (arrastar o divisor, ou duplo clique no divisor para ajustar ao conteúdo: o libfm avisa `columnResizedByUser`, nunca o layout próprio): uma coluna que ele nunca tocou fica automática e segue o
  tamanho da janela e o idioma (a largura calculada nunca é gravada). Nome só é absoluta depois que o usuário a arrasta. Nada de pasta, nome de arquivo, histórico: o JSON só tem números e a chave.
* **Quando:** ao fechar o diálogo (OK, Cancelar ou ×; Cancelar também grava tamanho, painel e colunas, nunca a pasta), ao mexer em tamanho/posição/painel (como antes) e ~400 ms depois de a última
  coluna mudar. Restaura **antes** do primeiro layout; `fitColumns()` usa a largura do usuário e só calcula o que está automático (Nome = o que sobra), então abrir outra pasta, mudar o modo ou a
  largura da janela não desfaz o arrasto. Salvar e Pasta usam as mesmas chaves e dados (Pasta só lista a coluna se mostrar detalhes).
* **Onde/como grava (`ExplorerFdMemory`):** só na pasta do perfil que **já existe**, do usuário e sem escrita para grupo/outros (senão não grava; o CLI não cria perfil); pelo descritor da pasta
  (`openat`/`renameat`, `O_NOFOLLOW`: link, FIFO ou diretório no lugar do arquivo não são lidos nem trocados; arquivo somente leitura fica como está); temporário `O_EXCL` 0600 + `fsync` + `rename`
  (ninguém lê meio arquivo); `flock` na pasta (espera até ~1 s, nunca trava) em volta de **ler, mesclar SÓ a chave própria, gravar**: dois diálogos ao mesmo tempo (dois aplicativos, ou o
  aplicativo e o CLI) não perdem a entrada um do outro. Validação ao carregar por entrada e por campo (tipos errados, negativos, gigantes, `cols` com mais de 8 itens, chave com `/`), no máximo
  64 chaves (a mais antiga sai), 64 KiB; entrada inválida é ignorada sem derrubar o resto. Arquivo/pasta que não gravam: o diálogo funciona do mesmo jeito.
* **Limites medidos de coluna:** 40..4000 px (fora disso a coluna volta a ser automática).
* **Incerteza:** os chamadores internos do aplicativo (editor de menu, "Abrir com"...) não passam chave hoje (só os testes passam), então só o CLI/portal lembra na prática; não há prova de que o painel
  de ~201 px da captura seja o padrão (154 + extra pt-BR) ou um arrasto do usuário: o padrão não mudou.
* Testes: `tst_fdmemory` (+ mutações `fd-memory-mutation-*`), `tst_fdparts` (arrastar divisor/duplo clique/restaurar), `tst_filedialog` (fecha e reabre, chave igual/outra/sem chave), `tst_fdcli`
  (parser), `tests/test_fd_remember.py` (`fd-cli-remember`: CLI como processo real, dois lançamentos), `portal/tests` (`RememberKeyTests`, `RememberedWidthsTests`, mutação `nokey`).

| Elemento | MEDIDO (Windows 11) | IMPLEMENTADO (pixels da captura) | |
|---|---|---|---|
| Quadro visível | 706x473 | **981x690** (janela X 981x690 em `mask`; com compositor há mais 24 px de sombra por lado): o tamanho PADRÃO de abertura é o **da captura do usuário, POR PEDIDO DELE** (§1.1) | maior de propósito |
| Mínimo | 611x299 | 611x299 (`tst_filedialog`: `setMinimumSize`) | igual |
| Barra de título | 31 px, Mica #F9F1F0 (claro) / #2C1B1A (escuro), ícone 16x16 do dono, só ×, título Segoe UI | 31 px, #F3F3F3 / #202020, ícone 16x16 do app (FD-4), só ×, título Noto Sans | só a cor difere (Mica depende do papel de parede) |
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

## 2. Diferenças VISUAIS que restam (olhando as imagens lado a lado, depois do FD-4)

Ordem de cima para baixo. **[caro]** = não é barato (fica para um lote próprio), **[fonte]** = depende de fonte/plataforma, **[ok]** = escolha consciente, **[feito FD-4]** = fechado neste lote (com teste em `tests/filedialog/tst_fdlook.cpp`).

1. **Ícone do app na barra de título** [feito FD-4]: 16x16 em x=9, título em x=31 (`ExplorerDialogChrome::setTitleIcon`; o ícone é o do dono/app, a pasta do tema do app quando não há). Teste `titleHasTheAppIcon`.
2. **Cor da barra de título**: Windows Mica (#F9F1F0 claro / #2C1B1A escuro, varia com o papel de parede); aqui #F3F3F3 / #202020 neutros. [ok]
3. **Barra de endereço**: [feito FD-4] chevron do histórico (parada de Tab medida: Subir → trilha → chevron → pesquisa) e Atualizar (↻) DENTRO da caixa, centrados a 51 e 17 px da borda direita (como o Windows),
   com a trilha entre o ícone e os botões (margens 28 / 68). Os botões usam o tema de ícones ativo (`ExplorerIcons`: Hayden/redesenhado/Fluent) pintados em cinza (#6D6D6D claro / #C8C8C8 escuro).
   Teste `theAddressBoxHasTheFolderIconTheHistoryChevronAndRefresh` (inclui "desenham pixels").
4. **Migalhas**: [feito FD-4 o ícone de pasta antes da trilha (16 px, x=9)]. Resta: o caminho real do Linux com `…` e `>`, não `« Público > w31-fixtures >` (o conteúdo é outro). [ok]
5. **Lupa da pesquisa** [feito FD-4]: 12 px cinza (#6D6D6D / #C8C8C8) em vez de 16 px preta (Windows: 11x11, ~#787878). O deslocamento horizontal ainda difere ~6 px (a ação do `QLineEdit` fica à direita da caixa).
6. **Barra de comandos**: [feito FD-4] o botão "Modo de exibição" mostra o glifo de linhas finas (Detalhes) ou 2x2 (Ícones) + a seta; **NÃO feitos de propósito**: "Painel de visualização" (o diálogo não tem painel de visualização: o botão faria nada)
   e "?" (Ajuda): o que o Windows faz ao clicar NÃO foi medido (só o retângulo 28x26 em UIA: `HelpButton`/`PreviewButton`). O app não tem ajuda do diálogo; omitido em vez de um botão que não faz nada. [ok]
7. **Painel de navegação**: conteúdo do Linux (Início, Área de Trabalho, Lixeira, Este Computador, Rede) em vez de Vídeos/Capturas/Público/mg/Windows (C:); ícones do tema do app. Não rola até "Vídeos" porque o `PlacesModel` tem poucas linhas. [ok]
8. **Seta de ordenação** ao lado do "Nome": agora aparece (a skin deixou de tirar o estilo do cabeçalho), 1 px mais abaixo que a do Windows. [fonte/ok]
9. **Fonte**: Segoe UI no Windows; Noto Sans (ou a do tema GTK no escuro: o escuro foi capturado com `QT_QPA_PLATFORMTHEME=gtk3`, fonte mais larga) aqui: textos ~8 % mais largos, por isso "Pasta de arquivos" e "Documento de Texto" cortam um pouco mais cedo.
   A elisão agora é DECLARADA **no meio** (`Pasta com nome m…logo de arquivos`, tooltip = o texto exato quando cortado; o Windows corta no fim: "Pasta com nome muito longo para testar…"): escolha do FD-4 (regra de text-fit do app, item 25 da skill). [fonte/ok]
10. **Salvar: link "^ Ocultar pastas"** [feito FD-4]: canto inferior esquerdo (x 10, 99x22, 5 px abaixo do topo dos botões), parada de Tab entre Tipo e Salvar; ao usar vira "v Procurar Pasta", o painel, a barra de comandos e a lista somem e a janela ENCOLHE
    (linha do endereço + rodapé = 243 px visíveis de altura a 100 %); outro uso restaura o tamanho de antes. Divergência: no Windows a janela encolhida tem 173 px visíveis e o campo Nome some atrás do "Tipo"
    (captura `hide-folders-clicked.png`): não foi possível medir por que, e o Nome é necessário para salvar, então ele FICA aqui. A janela encolhida não é gravada na memória de tamanho. Teste `saveHasTheHideFoldersLinkWhichShrinksTheWindowAndComesBack`.
11. **Alça de redimensionar** [feito FD-4]: 3 fileiras de pontos (1+2+3) no canto inferior direito do rodapé, cursor ↘ e `startSystemResize` ao arrastar. Teste `theFooterHasTheSizeGrip`.
12. **Campo "Pasta:" do seletor de pasta** [feito FD-4]: plano, sem borda lateral, sublinhado de 2 px #0067C0 (medido: linhas 422/423 do quadro) quando focado. Teste `theSelectFolderFieldIsFlatWithABlueUnderline`. O escuro usa a cor de foco branca do campo Nome (não medida).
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

| A 120 % e 150 % de fonte o diálogo falhava no text-fit (larguras fixas) | botões 88 px, "Organizar" 95, coluna de data 144, combo Tipo 188, painel 154, alturas dos campos | as medidas do Windows viram o MÍNIMO: o que o texto precisa vence (sizeHint do botão, combo Tipo cresce até 45 % do rodapé e elide no MEIO com tooltip = texto exato, colunas Data/Tamanho, painel de navegação, alturas pela fonte); a janela só cresce (`minimumVisible`); a 100 % nada muda | `textFitMatrix` (pt-BR, +40 %, alemão+40 %, finlandês+40 %, claro/escuro, sem sobreposição), `measuredSizeAtTheMeasuredFont` |
| RTL (ar/he) | posições manuais sem espelho | `put()`/`mirrored()` espelham rodapé, endereço, comandos e painel; o texto do combo/link vai para o outro lado | `rightToLeftDoesNotBreakTheDialog` |
| Nome / Tipo da lista cortados sem declarar | elisão do delegate não era declarada | `FdProxy`: `kTextFitElidableRole` + tooltip = texto exato quando cortado, `ElideMiddle` | `textFitMatrix` (nomes longos na pasta de teste) |

## 4. Não verificado / incertezas

- A fonte do Windows (Segoe UI) não existe no Linux: toda comparação de largura de texto é aproximada.
- O Xephyr não tem compositor: o quadro foi capturado em `EXPLORER_DIALOG_CHROME=mask` (cantos por máscara, sem sombra). A sombra (24 px) e os cantos translúcidos são cobertos por `dialogtheme`
  (`cornersTransparent=4/4`) e não por esta comparação.
- O escuro foi capturado com o tema GTK3 escuro (`GTK_THEME=Adwaita:dark`): a fonte vem do tema, não do padrão do app.
- DPR 1,5/2 e fontes 120/150 % NÃO foram comparados com o Windows (só o 100 %): o FD-4 testa que NADA corta, sobrepõe ou foge do quadro nessas escalas (CTest `filedialog-dpr-*` e `filedialog-textfit-dpr*-font*`), não que se pareça com o Windows ali.
- As traduções "longas" são SIMULAÇÃO (alemão e finlandês: as legendas visíveis traduzidas à mão + 40 % de letras; pt-BR + 40 %). Não são catálogos entregues (FD-6 ainda não fez os `.ts`).
- `Painel de visualização` e `?`: ver o item 6. O "Ocultar pastas": ver o item 10 (a altura da janela encolhida difere da do Windows).
- RTL: verificado por geometria (espelhado, sem sobreposição, cabe) e pelo teste; não foi capturado em tela e comparado com o Windows em árabe/hebraico.
