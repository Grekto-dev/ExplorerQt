# Caixas de mensagem do Windows 11 — motor `ExplorerMessageBox` (Onda 8, lote L1)

Autor: Grekto. Código: `pcmanfm/explorermessagebox.{h,cpp}` (motor, painel, filtro), `pcmanfm/explorerdialogchrome.{h,cpp}` (moldura: faixa de título, X, borda, sombra, botões).
Testes: `tests/msgbox/` (`tst_msgbox`, 12 entradas CTest `msgbox-dpr-*` (3) e `msgbox-textfit-*` (9) + 3 opcionais `msgbox-x11-*` em Xephyr PRIVADO).
Medições da VM (Windows 11 pt-BR, 100 %, DPI 96), fora do Git em `.state/p8/w8-ref/`:
- **M-A** — `MessageBox()` 4 ícones × 4 conjuntos de botões × claro/escuro, comportamento de teclado (`light/_behavior/behavior.tsv`).
- **M-B** — confirmações de exclusão «Excluir Arquivo / Pasta / Vários Arquivos».
- refs antigas (`.state/p7/ref`, copydlg) para «Renomear» / «Renomear Arquivo» (perfil `Shell`).

Convenção da coluna **status**: **MEDIDO** (capturado na VM: M-A, M-B ou ref antiga) · **INFERIDO** (derivado de uma medida vizinha, ou escolha de projeto) · **NÃO MEDIDO** (sem dado; o valor usado é suposição declarada).
Todas as coordenadas em px lógicos a 100 %, relativas ao canto superior esquerdo do **quadro visível** (sem a margem de sombra); «cliente» = abaixo da faixa de título (cliente = quadro − 31 px em y, −2 em x).

## 1. Perfis

| perfil | o que é | botões | cor | posição | Esc / X | botão padrão sem declaração |
|---|---|---|---|---|---|---|
| `Win32` | `MessageBox()` — erros, avisos, informações, perguntas Sim/Não. É o que o **filtro** aplica a todo `QMessageBox` existente | 75×23 (desenho 73×21) | **igual claro e escuro** (a MessageBox do Windows não escurece; MEDIDO) | centrada no **monitor**, não no dono (MEDIDO: o dono se moveu, a caixa não) | OK sozinho: fecha como OK · OK/Cancelar, Sim/Não/Cancelar: Cancelar · **Sim/Não sem Cancelar: nada fecha, X desabilitado** | **primeiro botão** (Sim), qualquer ícone |
| `Confirm` | «Excluir Arquivo / Pasta / Vários Arquivos» | 89×26 (desenho 87×24), 12 px entre eles | corpo e rodapé iguais: `#F0F0F0` / `#2C2C2C`; segue o tema do app | centrada sobre a janela dona (MEDIDO) | **Esc e X = Não** (MEDIDO, `*.answer.txt`) | o declarado; **Sim** em «Excluir Arquivo» (MEDIDO) |
| `Shell` | «Renomear» / «Renomear Arquivo» (TaskDialog) | 66×21 | segue o tema; rodapé com linha `#DFDFDF` | sobre o dono | Esc / X = Não (X funciona; ref antiga) | o seguro: Não em Warning/Critical com Sim |

## 2. Regra de Esc / X — diagnóstico do teste `escapeButtonRules`

O teste falhava com `resolvedEscapeId() == 65536` (Não) onde esperava −1 para `Question` Sim/Não. Duas causas distintas, as duas corrigidas:

1. **O teste estava errado quanto ao perfil.** `baseSpec()` devolve o `Spec` com o perfil *padrão* (`Shell`), e a regra «Sim/Não não fecha» é só do **Win32**: o código já distinguia (`profile == Win32 → -1`), mas o `Shell` fecha com o único botão negativo (Renomear Arquivo tem X funcional; M-B mede Esc = Não em Excluir Arquivo). O teste agora pede o perfil explicitamente (`Win32` → −1, `Shell` → Não) — a asserção do Win32 **não foi relaxada**.
2. **Bug real, escondido atrás do teste: o `QMessageBox` do Qt fecha Sim/Não com Não.** Medido aqui (Qt 6.8.3, sonda isolada): `QMessageBox(Yes|No)` + Esc → fecha, `result()==65536`. O Windows (M-A, `behavior.tsv`: `b-YesNo-Esc`, `b-YesNo-AltF4` → «janela ainda aberta», X desabilitado) **não** fecha. O painel já desabilitava o X, mas a tecla Esc e o `close()` chegavam ao `QMessageBox` real, que fechava. O filtro agora intercepta `KeyPress(Esc)` e o `Close` **espontâneo** (pedido do gerenciador de janelas: Alt+F4) da caixa vestida e aplica `Spec::resolvedEscapeId()`: −1 → consome (nada acontece); id → clica o botão correspondente. Um `close()`/`reject()` vindo de código **não** é bloqueado (a primeira versão bloqueava e travou 12 testes `textfit-*` e alguns `*-ui` do gate, cujo `withModal` dispensa o `QMessageBox` Sim/Não com `reject()`; teste `codeCanAlwaysDismissABoxWithoutAnEscapeButton`). Teste: `yesNoHasNoEscapeInTheWin32BoxButAShellBoxClosesWithNo` (caixa Qt real) e `msgbox-x11-*` (Esc **e Alt+F4** numa caixa Sim/Não em janela X11 real: continua aberta; Enter → Sim).

Esc nas demais combinações (MEDIDO, M-A): OK → OK; OK/Cancelar, Sim/Não/Cancelar → Cancelar; Alt+F4 idem. Enter → botão padrão; Espaço → botão com foco; **tecla de uma letra = acelerador** («N» → Não, «S» → Sim, sem Alt; `pressMnemonic`); Tab move o foco (e o «padrão» na Win32).

## 2b. Política do app para as perguntas Sim/Não já existentes (integração w9) — auditoria de Esc

A regra do Win32 («Esc ignorado, X desabilitado» em Sim/Não sem Cancelar) é a medida do `MessageBox()` do Windows. Aplicada às caixas que o app
já tinha, ela tirava o Esc de perguntas que sempre fecharam com **Não** (o `QMessageBox` do Qt faz isso). Nenhuma delas fazia algo destrutivo no
Esc — o efeito seria só «Esc não fecha» —, mas o Esc deve continuar sendo a saída segura. Por isso o `Application` liga
`ExplorerMessageBoxFilter::setYesNoEscapeIsNo(true)`: uma caixa **de dois botões Sim (YesRole) / Não (NoRole), sem Cancelar e sem escape
declarado**, fecha com **Não** no Esc e no X (e o X fica habilitado). O padrão do filtro (e de qualquer `ExplorerMessageBox` Win32 construído por
código) continua sendo a regra medida; `setEscapeButton()` do chamador sempre vence; caixas de dois botões comuns (A/B) e as com Cancelar não mudam.

Auditoria (todas as caixas Sim/Não sem Cancelar do app e do overlay libfm; nenhuma delas confirma nada no Esc):

| caixa | onde | antes | agora |
|---|---|---|---|
| «Excluir permanentemente?» (itens sem Lixeira) | libfm `fileoperation.cpp` | `setEscapeButton(No)` declarado | igual (declarado) |
| «Confirm»: excluir / mover para a Lixeira os arquivos selecionados | libfm `FileOperation::deleteFiles/trashFiles` (`warning`, padrão Não) | Esc = Não (Qt) | Esc = Não (política) |
| «Many files» (abrir mais de 20) | `view.cpp`, libfm `filemenu.cpp` (`question`, padrão Não) | Esc = Não | Esc = Não (política) |
| «Cleaning Folder Settings» | `mainwindow.cpp` (`question`, padrão Não) | Esc = Não | Esc = Não (política; sem alterar o arquivo) |
| «Apply changes» (recursivo) | libfm `filepropsdialog.cpp` (`question`, sem padrão) | Esc = Não | Esc = Não (política) |
| diálogo de arquivo, sobrescrever | libfm `filedialog.cpp` (`warning`, padrão Não) | Esc = Não | Esc = Não (política) |
| confirmação de Propriedades (Sim/Não nomeados) | `explorerproperties.cpp` | Esc = Não (Qt) | `setEscapeButton(Não)` declarado |
| confirmação do editor de menu (Sim/Não, padrão Não) | `explorermenueditor.cpp` | Esc = Não | Esc = Não (política; arquivo não tocado) |

As demais caixas do app têm um botão (OK), OK/Cancelar (`Hide menu bar`), Cancelar nomeado (Propriedades, editor de menu, exportar) ou
OK/Ignorar: o Esc não muda. Testes: `escOnAYesNoDeleteQuestionClosesWithNoAndDeletesNothing` (uma `QMessageBox::warning(Yes|No, No)` como a do
libfm, Esc e X devolvem Não e o arquivo de teste continua lá; com a política desligada o Esc não faz nada) e
`dialogChromeKeepsTheTransferListAndTheMessageBoxCaptions`.

**Moldura unificada (integração w9).** `ExplorerDialogChrome::Caption`: `Full` (janelas de transferência: ícone + três botões), `CloseOnly`
(caixas de mensagem: X de 32 px, título em x = 10) e `ListClose` (página de lista do conflito do w7-copy: sem ícone, X de 46 px, título em
x = 12; `setCloseOnly(bool)` continua existindo e escolhe `ListClose`). A margem de sombra dos diálogos de transferência passou de 12 para 24 px
(`ExplorerWindowShape::kDialogShadowMargin`), a mesma da janela principal e das caixas.

## 3. Win32 (`MessageBox`) — elemento × medida × fonte

| elemento | valor | status / fonte | no código |
|---|---|---|---|
| quadro visível | cliente + 2 em L, + 31 em A | MEDIDO M-A | `chrome` |
| faixa de título | 30 px + 1 px de borda; texto 9 pt, x=10, cap 8 px | MEDIDO M-A | `kTitleHeight = 31` |
| cor da faixa | `#F9F0F1` com este papel de parede (Mica); neutro `#F3F3F3` | MEDIDO só o tingido; **o neutro é INFERIDO** (de memória) | `titleBar = #F3F3F3` |
| botão X | glifo 10×10, a 12 px da borda direita, topo em y=10; **desabilitado (cinza claro) sem Cancelar** | MEDIDO M-A | `setCompact`, `closeEnabled` |
| borda | 1 px translúcida ≈ preto α 0,4 (sobre o fundo do teste: `#885C65`) | cor exata **NÃO MEDIDA**; usamos `#ADADAD` | `theme.border` |
| raio | 8 px | MEDIDO | `kRadius` |
| corpo | `#FFFFFF`, de y=31 até o rodapé | MEDIDO | `theme.body` |
| rodapé | 42 px, `#F0F0F0`, sem linha | MEDIDO | `footerPadTop 10 + 23 + footerPadBottom 9` |
| ícone | 32×32 em cliente (21, 23) | MEDIDO | `iconX 22, iconTop 23` (+1 da borda) |
| texto | x=62 (cliente), 1 linha: y=33 (centrado ao ícone, bloco 15 px); mais alto que o ícone: y=23; largura máx. **320 px**; 28 px de ar à direita; 20–21 px até o rodapé | MEDIDO | `textX 63`, `maxTextWidth 320`, `textBottom 21` |
| texto sem ícone | x=11, y=23 | MEDIDO | `textXNoIcon 12` |
| corpo (altura) | 23 + máx(32, texto) + 21; com ícone e 1 linha = 78 | MEDIDO | `minBodyHeight 78` |
| botão | caixa 75×23, desenho 73×21; y = topo do rodapé + 10 | MEDIDO | `buttonInset 1` |
| botão normal | fundo `#FDFDFD`, borda `#D0D0D0`, linha inferior `#BABABA`, r≈4 | MEDIDO | `theme.msgButton*` |
| botão padrão / com foco | borda `#0078D4` (inferior `#006BBE`) + retângulo pontilhado preto 2 px por dentro | MEDIDO | `msgDefaultBorder`, `accentDark` |
| hover / pressionado | `#E0EEFB` borda `#0078D4` / `#CCE4F7` borda `#005499` | **INFERIDO** (estados do botão clássico do Windows 11) | `msgButtonHover/Pressed` |
| botão desabilitado | texto `#A0A0A0` | **INFERIDO** | `msgDisabledText` |
| espaço entre botões | 8, 9, 8 (alternado por arredondamento) | MEDIDO | `buttonGap 8 + buttonGapAlt 1` |
| alinhamento | à direita, 15 px (da caixa) da borda; fila ≥ 27 px da esquerda | MEDIDO | `buttonRight 16, buttonLeftMin 28` |
| larguras mínimas (com ícone) | 152 / 200 / 284 de cliente para 1 / 2 / 3 botões; máx. 410 | MEDIDO | `minWidthWithIcon 154`; teste `win32FramesMatchTheVmMeasurements` |
| acelerador | «&Sim» «&Não» sublinhados; OK e Cancelar sem | MEDIDO | `windowsMnemonic()`, `TextShowMnemonic` |
| fonte | Segoe UI 9 pt (LOGFONT −11), x-height 6 px, maiúscula 8 px | MEDIDO | o app usa **Selawik** 9 pt (OFL, clean room): ver «Diferenças» |
| posição inicial | centro do monitor (área de trabalho), +8/+30,5 px em relação ao centro geométrico por causa da barra de tarefas | MEDIDO | `centerOnScreen`: centro do **monitor** (geometria cheia, sem descontar painéis) — **diferença de ≤ 24 px declarada** |
| claro = escuro | pixel a pixel | MEDIDO | teste `win32BoxInADarkAppIsPixelIdenticalToTheLightOne` |
| sombra | alcance 36 esq/dir, 22 topo, 68 baixo (limiar Δ>3); ≈ 30 % logo abaixo da borda → ≈ 11 % a 35 px | MEDIDO (depende do fundo) | margem de 24 px transparente com compositor (`kShadowMargin`); sem compositor: máscara opaca |
| animação/atraso de abertura, hover/pressed reais, título longo (elipse), DPI ≠ 100 % da VM, som | — | **NÃO MEDIDO** | elipse do título e DPI 1/1,5/2 cobertos só por teste de ajuste de texto (`textfit`) |

## 4. Confirm («Excluir …») — elemento × medida × fonte

| elemento | valor | status / fonte | no código |
|---|---|---|---|
| quadro | 482×182 (1 arquivo/pasta, 4 linhas de dados), 482×212 (com «Local original:»), 482×111 (vários itens, sem dados) | MEDIDO M-B | `minWidth 482` |
| corpo | uniforme `#F0F0F0` (claro) / `#2C2C2C` (escuro) até a borda inferior, sem rodapé separado | MEDIDO | `theme.body = theme.footer` |
| faixa de título | 30 px; claro `#F9F0F1` (Mica tingido), escuro `#281C23` (tingido) | tingidos MEDIDOS; **neutros INFERIDOS** (`#F3F3F3` / `#202020`) | `titleBar` |
| borda | 1 px: claro `#BABABA` topo, `#ACACAC` laterais; escuro `#3B3B3B` / `#383838` | MEDIDO | usamos `#ADADAD` / `#3D3D3D` (≤ 8 níveis) |
| ícone | slot 37×39 em (12, 42); ícones de **lixeira/folha/pasta** do Windows: **não reproduzidos** — o app passa `setIconPixmap()` (lote L2) ou cai no ícone de gravidade de 32 px centrado no slot | slot MEDIDO | `iconSlotW/H` |
| pergunta | (61, 42), 410 px de largura, 15 px de altura, 9 pt | MEDIDO | `textX 61` |
| miniatura | 60×60 em (61, 68) | MEDIDO | `thumbW/H 60` |
| dados | x=132, linhas de 15 px a partir de y=68 (nome, Tipo, Tamanho, Data, «Local original:» + caminho em outra linha) | MEDIDO | `dataTextX 71 (+61)`, `fixedLines` |
| botões | «Sim» (276, y) e «Não» (377, y) 89×26 (87×24 visíveis); y = altura − 39; 12 px entre; margem direita 16, inferior 13 | MEDIDO | `buttonHeight 26`, `footerPadBottom 12` |
| botão (claro) | `#FDFDFD`, borda `#D0D0D0`, base `#BABABA`; padrão: borda `#0078D4` + base `#006BBE` + foco pontilhado | MEDIDO | |
| botão (escuro) | `#333333`, borda `#9B9B9B`, base `#8B8B8B`; padrão: borda `#FFFFFF` (base `#E5E5E5`) + foco pontilhado `#CCCCCC` | MEDIDO (esta sessão corrigiu a cor que a ref antiga inferia errada) | `msgDefaultBorder`, `msgFocusDots` |
| anel de foco | só quando aberta por **teclado** (aberta por clique o foco está em Sim sem anel) | MEDIDO | **NÃO reproduzido**: o anel aparece sempre (o app não sabe como abriu). Lacuna declarada |
| padrão / Esc / Enter | **Windows (medido):** Enter → **Sim** (padrão e foco inicial); Esc e X → **Não**. **App:** padrão **Não** por decisão do usuário; **Sim** só com a opção `ConfirmDeleteYesDefault` ligada (§11.4) | MEDIDO (Windows); DIVERGÊNCIA DECLARADA (app) | `ExplorerFilePrompts::yesIsDefault()` → `setDefaultButton` |
| posição | centrada sobre o dono | MEDIDO | `centerOnScreen(..., overOwner)` |
| aceleradores | Alt+S / Alt+N | MEDIDO (UIA) | |
| barra de progresso «Excluindo…» | — | MEDIDO (`w11-ref/5-excluindo`): a janela do app (`ExplorerTransferDialog`, modo «itens») já a desenha; abre ~1,2 s depois (§11.9) | `explorertransferdialog.*` |
| arquivo maior que a Lixeira (449×253, canto superior esquerdo, ícone de relógio, `OperationStatusWindow`) | — | MEDIDO (texto, dados, botões, Esc); no app é a caixa `Confirm` das outras exclusões (diferença declarada, §11.9) | `askTooLargeForTrash` |

**Padrão destrutivo — decisão documentada.** Em «Excluir Arquivo» o botão padrão medido é **Sim** (Enter exclui). O motor segue o medido: `Confirm` e `Win32` honram o padrão **declarado** e, sem declaração, o `Win32` usa o primeiro botão. O padrão «seguro» (Não) só entra para `Shell`/`Confirm` com ícone Warning/Critical e **sem** padrão declarado, e `setSafeDefault(false)` o desliga. Quem monta uma caixa de exclusão (L2) declara o padrão: `No` (decisão do usuário, §11.4) ou `Yes` quando a opção `ConfirmDeleteYesDefault` está ligada (o Windows medido); o filtro nunca torna padrão um botão `Destructive` sem declaração.

## 5. Ícones de gravidade (desenhados à mão, SVG inline)

Sem ativos da Microsoft: quatro desenhos próprios no `viewBox` 32×32, cores ajustadas **a olho** contra `M-A/icons/*-32px.png` (medidos) — círculo `#EA6322→#D94106` com X branco fino (Erro); triângulo `#FFE000→#FFBC00` com contorno `#DC9506` e «!» `#1B1B1B` (Aviso); disco `#1798E1→#047DD5` com «i» / «?» branco (Informação / Pergunta). Rasterizados no DPR do monitor (nítidos a 1/1,5/2). Diferenças vistas a olho (folha 2×): o «!» e o «i» da VM são ligeiramente mais finos e o triângulo da VM tem a base mais baixa; o resto coincide em forma e cor.

## 6. Moldura (`ExplorerDialogChrome`)

- Janela sem moldura do gerenciador (`FramelessWindowHint`), `Qt::Dialog` (modal e transiente do dono pelo gerenciador).
- Com compositor (X11): `WA_TranslucentBackground` + margem transparente de 24 px (a mesma da janela principal, `ExplorerWindowShape::kDialogShadowMargin`; a família de transferência usava 12 — agora uma só) + `_GTK_FRAME_EXTENTS`. Sem compositor: janela opaca com máscara arredondada (sem cantos pretos).
- **Armadilha corrigida:** o `QMessageBox` do Qt cria a janela nativa *antes* do polimento; uma janela criada sem `WA_TranslucentBackground` fica com visual de 24 bits para sempre (cantos opacos, sem sombra), mesmo ligando o atributo depois. O filtro destrói a janela nativa ainda não exibida; o `show()` a cria de novo já com o visual ARGB (`msgbox-x11-compositor` verifica profundidade 32).
- Só o botão X (`Caption::CloseOnly`), alvo 32×30, glifo 10×10 (`setCompact`).
- O arrasto pela faixa de título move a caixa (verificado em X11 real).

## 7. Como o filtro veste um `QMessageBox` existente

Opt-in global (`ExplorerMessageBoxFilter::install` no construtor de `Application`; `kEnabledByDefault`, `setEnabled()`, `EXPLORER_MSGBOX_SKIN=0|1`). No `Polish` instancia o painel (mesma `QMessageBox`: `exec()`, `open()`, `clickedButton()`, `escapeButton()`, códigos de retorno intactos); no `Show` relê o estado final, esconde o conteúdo de fábrica e dimensiona pelo painel. Fora do alcance (ficam como o Qt desenha, `notDressedReason()`): caixas com texto detalhado ou `QCheckBox` próprio, e as que têm a propriedade `explorerNativeMessageBox`.
O **botão padrão** só conta como declarado se tiver o foco (`QMessageBox::defaultButton()` também devolve o «auto-default» do Qt, que em ~1 de 20 aberturas no X11 apontava outro botão — pego pela matriz Xephyr).

### 7b. Legibilidade, tamanho e subclasses (w10-box)

- **Cor do texto = a do corpo REAL da caixa.** A `QMessageBox` do app é filha da janela principal, cuja folha de estilo traz `QWidget { color: <texto do app> }` (quase branco no tema escuro): a regra desce para toda janela filha e vence a `palette` do `QLabel`, então a caixa Win32 (corpo `#FFFFFF`, medido: idêntica nos dois temas) mostrava texto claro sobre branco (capturas `dark-pt-41/50/61/70` do w9). Cada rótulo agora declara a cor na PRÓPRIA folha de estilo (`QLabel { color: ...; background: transparent; }`, aplicada antes do texto: reaplicar com 10 000 linhas custa um segundo), e as âncoras de um texto rico recebem `<style>a { color: ... }</style>` (o `QTextDocument` lê a cor do link da palette do APLICATIVO, não da do rótulo). Teste `dressedBoxesAreLegibleInEveryProfileAndAppTheme` / `linksAndNativeBoxesAreLegibleInEveryAppTheme`: mede pixels de `grab()` (texto, texto informativo, link, título >= 4,5:1; X de fechar, texto dos botões >= 3:1/4,5:1; borda do botão escuro >= 3:1 contra a faixa), com paleta do aplicativo clara/escura E a folha de estilo real da janela principal (`explorerStyleSheet`) num dono, nos três perfis, em `question` Sim/Não, `warning` + texto informativo, `critical`, `information` com botões personalizados; e nas caixas deixadas ao Qt (caixa de seleção própria + texto detalhado aberto). Limite conhecido: a borda do botão CLARO do Win32 (`#D0D0D0` sobre `#F0F0F0`, ≈ 1,3:1) é a medida do Windows e não é testada contra 3:1; só o texto o é.
- **Contorno do botão na grade de pixels do dispositivo.** A 150 % a linha de 1 px lógico caía entre duas linhas do dispositivo e perdia metade do contraste; o contorno é desenhado em unidades do dispositivo com as bordas arredondadas para a grade.
- **Teto de ~90 % da tela.** Largura e altura da moldura (+ margem de sombra) ficam em até 90 % da área disponível da tela do dono (ou do cursor); a largura também respeita o limite duro do próprio `QMessageBox::showEvent` (`QMessageBoxPrivate::updateSize`: largura da tela − 480, no máximo 1000 px), que roda DEPOIS do filtro e recortava a moldura mais larga (o teste compara o tamanho da janela com o do painel). Palavra mais longa que a coluna quebra em qualquer ponto (espaço de largura zero; só se algum trecho sem espaço puder alcançar o limite, para não medir 350 mil caracteres); texto mais alto que o limite rola num `QScrollArea` (barra vertical com a paleta da própria caixa, sem foco: Tab/Enter/Esc continuam nos botões). `centerOnScreen` mantém a moldura inteira dentro da área disponível, mesmo centrada sobre um dono perto da borda. Teste `boxesLargerThanTheScreenAreCappedWrappedAndScrollable`: nome de 255 caracteres largos, 10 000 linhas no texto e 2 000 no texto informativo, três perfis: moldura, X e botões dentro da tela, última linha alcançável pela rolagem, clique no botão padrão responde.
- **Subclasses de `QMessageBox`** (a pergunta de montagem do GVfs: todos os botões `AcceptRole`, `closeEvent` que aborta) continuam vestidas, mas o X fica habilitado e Esc / X / Alt+F4 chegam à subclasse como no Qt (`hostOwnsClose`, detectado por `typeid`, pois uma subclasse sem `Q_OBJECT` devolve o `metaObject()` da base). A `QMessageBox` exata mantém a regra Win32.
- **Padrão declarado e 2º `Show`.** O padrão declarado antes do 1º `Show` fica no `Skin` (o foco do 2º `Show` já está num botão do painel): `exec()` duas vezes na mesma caixa mantém «Não».
- **Links e seleção.** Rótulos do painel: `setOpenExternalLinks(true)` e `LinksAccessibleByMouse | TextSelectableByMouse`, como a caixa de fábrica.
- **O painel é um instantâneo tirado no `Show`.** `setText` / `setButtonText` / `setEnabled` / botão novo DEPOIS do `Show` não chegam ao painel (o Qt não emite evento algum que se possa ouvir com a caixa vestida: o rótulo original está escondido). Nenhum ponto de chamada do app faz isso; quem precisar (progresso, contagem regressiva) usa `ExplorerMessageBox` (reconstrói a cada setter) ou marca a caixa com `explorerNativeMessageBox`. Um widget posto à mão no layout (campo de texto, barra) faz a caixa ficar nativa (`unsupportedReason`: «a custom widget in the layout»).

## 8. API para os próximos lotes (L2, L3, L4, L5, L7, L8, L9)

Resumo também no cabeçalho `explorermessagebox.h`. Exemplo L2:

```cpp
ExplorerMessageBox box(parentWindow);
box.setProfile(ExplorerMessageBox::Profile::Confirm);
box.setTitle(tr("Excluir Arquivo"));
box.setIconPixmap(recycleBinIcon);                          // slot 37×39; sem pixmap: ícone de gravidade
box.setText(tr("Tem certeza de que deseja mover este arquivo para a Lixeira?"));
box.setDataLines({name, tr("Tipo: %1").arg(type), tr("Tamanho: %1").arg(size), tr("Data de modificação: %1").arg(date)}, thumbnail60);
box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
box.setDefaultButton(QMessageBox::Yes);                     // medido
if(box.exec() == QMessageBox::Yes) { ... }
```

| necessidade | chamada |
|---|---|
| erro / aviso / informação / pergunta simples | `ExplorerMessageBox::critical/warning/information/question(parent, title, text, buttons, default)` (perfil `Shell`) ou o builder com `setProfile(Win32)`; ou deixe o `QMessageBox` existente — o filtro veste |
| botões nomeados | `int id = box.addButton(tr("Substituir"), Role::Accept)`; o retorno de `exec()` é esse `id` (≥ `ExplorerMessageBoxSpec::kFirstNamedId`) |
| Esc diferente do padrão | `setEscapeButton(id)`; `-2` = nenhum |
| renomear (TaskDialog) | `Profile::Shell` + `setInstruction(true)` (12 pt `#003399`) + `setInformativeText` |
| manter posição escolhida | `setKeepPosition(true)` |
| forçar aparência | `setAppearance(Light/Dark)`; `Win32` ignora o tema (claro sempre) a menos que se peça `Dark` |
| ajustes finos de layout | (a API `setLayoutOverrides` saiu no lote D: ninguém a chamava; os campos do `Spec` seguem valendo) |
| glifo num botão (escudo UAC), coluna de texto estreita | `box.setButtonIcon(id, icon)`, `box.setMaxTextWidth(px)` (lote L4; uso em `docs/fidelity/net-errors.md`) |
| testes | `box.ensureBuilt(); box.panel()->frameRect()/iconRect()/textRect()/dataRect()/footerRect()/buttons()`; `MSGBOX_SHOTS=<dir>` grava capturas |

## 9. Verificação

- `tst_msgbox` (52 casos): regras do `Spec` (ordem, Esc, padrão), tamanhos medidos 152/200/284×120, geometria Win32 e Confirm (482×182/212/111; botões em (276,143)/(377,143)), cores por pixel, ícones, teclado (Enter, Esc, Tab/setas, Espaço, letra = acelerador), filtro sobre `QMessageBox` reais (não perde `exec`/botões/papéis), claro = escuro pixel a pixel, centralização (monitor × dono), `textFitMatrix` (7 textos em 4 línguas/escritas × 5 conjuntos × 3 perfis × claro/escuro; auditor `tests/textfit`) em DPR 1/1,5/2 × fonte 100/120/150 %.
- `msgbox-x11-none` (metacity, sem compositor: opaca + máscara), `msgbox-x11-compositor` (muffin: 32 bits + 24 px de margem + arrasto + Enter/Esc/X), `msgbox-x11-matrix` (16 combinações × claro/escuro, foco inicial de cada uma): opcionais (`-DEXPLORER_X11_TESTS=ON`, `ctest -L x11`), em Xephyr PRIVADO (`:71`–`:99`, nunca `:0/:1`; a tela hospedeira só abre a janela aninhada). `MSGBOX_MATRIX=1 tests/run_msgbox_x11.sh <msgbox_probe> compositor <dir>` salva as células.
- Comparação a olho contra a VM (folha de contato lado a lado, 4 gravidades × 4 conjuntos × claro/escuro, offscreen e Xephyr): tamanhos idênticos nas combinações com 2 e 3 botões (202×152, 286×152) e nos três «Excluir …»; igual: posição do ícone, dos botões, anel de foco no primeiro botão, X desabilitado no Sim/Não, sublinhados.

## 10. Diferenças reais que restam (a olho) e lacunas

1. **Fonte.** O app usa Selawik 9 pt (Noto Sans no Xephyr sem fontes embutidas); o Windows usa Segoe UI. O texto é ≈ 7–10 % mais largo: a caixa de um botão sai 159 px (offscreen, Selawik) / 164 px (X11) de largura em vez de 154; com 2 e 3 botões a largura vem dos botões e coincide (202, 286).
2. **Faixa de título e borda.** A VM tem Mica tingido pelo papel de parede (`#F9F0F1`) e borda translúcida; o app usa o neutro `#F3F3F3` / `#202020` e uma borda opaca (`#ADADAD` / `#3D3D3D`). Cor neutra do Mica: NÃO MEDIDA.
3. **Glifo X** do app é um pouco mais escuro/grosso que o da VM; o estado desabilitado coincide.
4. **Ícones**: «!» e «i» marginalmente mais grossos que os da VM (ajustados a olho; sem ativos da Microsoft).
5. ~~Ícone de lixeira/folha com X laranja~~ — desenhados no lote L2 (§11).
6. **Anel de foco** do `Confirm` aparece sempre (no Windows só se aberta pelo teclado).
7. **Centro do monitor** sem descontar a barra de tarefas (diferença ≤ 24 px vertical em relação à VM).
8. Não medidos: hover/pressionado reais, animação de abertura, som, DPI ≠ 100 % na VM, título longo, janela de progresso «Excluindo…».

## 11. Confirmações de exclusão e Esvaziar Lixeira (lote L2)

Código: `pcmanfm/explorerfileprompts.{h,cpp}`. Testes: `tests/fileprompts/tst_fileprompts.cpp` (12 entradas CTest: `fileprompts-dpr-{1,1.5,2}` e `fileprompts-textfit-dpr*-font*`) + `tst_nav` (lê a caixa nova). Capturas: `docs/fidelity/delete-prompts/{light,dark}-{pt,en}-dpr1.png` e `{light,dark}-pt-dpr2.png` (folha com as 9 caixas, tiradas quando o padrão ainda era **Sim**, isto é, o estado da opção ligada; conjunto de ícones *clean*, offscreen; geradas por `FILEPROMPTS_SHOTS=<dir> tst_fileprompts captures`, que agora grava um arquivo por caixa e por estado: `<caixa>-<light|dark>-<pt|en>-<nao|sim>.png`). A decisão de padrão (§11.4) tem capturas próprias: `default-{nao,sim}-{light,dark}-pt-dpr1.png` (a mesma caixa «Excluir Arquivo» nos dois estados, claro e escuro) e `preferences-option-{pt-off,pt-on,en-off}-dpr1.png` (a opção nas Preferências).

### 11.1 Como o app passou a perguntar (o overlay do libfm não muda)

`Fm::FileOperation::deleteFiles(paths, prompt, parent)` e `trashFiles(...)` do overlay só abrem a `QMessageBox` do libfm quando `prompt == true` (fonte em `.state/overlay-source/libfm-qt/src/fileoperation.cpp`: `if(prompt && !srcFiles.empty()) { QMessageBox::warning(..., Yes|No, No) ... }`; com `prompt == false` vai direto ao `FileOperation::run()`). Portanto o app **pergunta ele mesmo antes** (`ExplorerFilePrompts::trashFiles / deleteFiles / emptyTrash`, caixa `Profile::Confirm` do motor) e chama o libfm **sempre com `prompt = false`**: só um «Sim» explícito chega ao libfm (um Não/Esc/X/Alt+F4 devolve `nullptr` sem tocar no libfm; teste `simIsTheOnlyAnswerThatReachesLibfm`), e a pergunta nunca aparece duas vezes (`libfmReallyDeletesOnlyAfterSimAndNeverAsksAgain`). Pontos de chamada trocados (hunks mínimos): `mainwindow.cpp` `on_actionDelete_triggered` (2 linhas + `#include`), `explorerstyle_nav.cpp` (Excluir da lateral; Esvaziar Lixeira; + `#include`). **Não** trocados: `desktopwindow.cpp` (modo área de trabalho, 5 chamadas: continuam com a caixa do libfm, vestida pelo filtro como Win32).

### 11.2 Quando pergunta (configurações inalteradas)

| gatilho | configuração | pergunta? |
|---|---|---|
| Delete, `UseTrash` ligado | `ConfirmTrash` (padrão **desligado**, como o Windows) | só se ligado: «mover para a Lixeira» |
| Shift+Delete, ou Delete com `UseTrash` desligado, ou Delete num item da Lixeira | `ConfirmDelete` (padrão **ligado**) | só se ligado: «excluir … permanentemente» |
| «Excluir» no menu da lateral (item fixado) | — (o código já perguntava sempre: `prompt = true`) | sempre (mantido; teste `deleteAndRenameAskFirst…`) |
| «Esvaziar Lixeira» (lateral) | — | sempre; Lixeira vazia: nem pergunta nem executa |

Teste `theMainWindowHonoursConfirmTrashConfirmDeleteAndUseTrash`: percorre a janela principal real com as quatro combinações.

### 11.3 Textos (pt-BR) e fonte

| situação | título | texto | linhas de dados | ícone | status |
|---|---|---|---|---|---|
| mover 1 arquivo | Excluir Arquivo | Tem certeza de que deseja mover este arquivo para a Lixeira? | nome / Tipo / Tamanho / Data de modificação | lixeira | MEDIDO (M-B) |
| mover 1 pasta | Excluir Pasta | …mover esta pasta para a Lixeira? | nome / Data da criação | lixeira | MEDIDO |
| mover N | Excluir Vários Arquivos | …mover estes N itens para a Lixeira? | — | lixeira | MEDIDO (N=3) |
| excluir 1 arquivo | Excluir Arquivo | …excluir este arquivo permanentemente? | como o 1º | folha com X | MEDIDO |
| excluir 1 pasta | Excluir Pasta | …excluir a pasta permanentemente? | como a 2ª | pasta com X | MEDIDO |
| excluir N | Excluir Vários Arquivos | …excluir permanentemente estes N itens? | — | triângulo amarelo | MEDIDO (N=3) |
| item da Lixeira (Delete / Esvaziar com 1) | Excluir Arquivo | …excluir este arquivo permanentemente? | + `Local original:` e o caminho na linha seguinte (482×212) | folha com X | MEDIDO |
| Esvaziar Lixeira, N ≥ 2 | Excluir Vários Arquivos | …excluir permanentemente estes N itens? | — | triângulo amarelo | MEDIDO (N=3 e 50); **N=2 INFERIDO** (mesmo modelo) |
| 1 pasta na Lixeira | Excluir Pasta | …excluir a pasta permanentemente? | nome / Data da criação / Local original | pasta com X | INFERIDO (combinação não medida) |
| pasta num sistema de arquivos sem data de criação | — | — | «Data de modificação: …» no lugar de «Data da criação» | — | INFERIDO (nunca rotular errado) |
| contagem da Lixeira desconhecida (consulta falhou) | Excluir Vários Arquivos | …excluir permanentemente todos os itens da Lixeira? | — | triângulo amarelo | INFERIDO |
| en-US (todas) | Delete File / Delete Folder / Delete Multiple Items | «Are you sure you want to move this file to the Recycle Bin?», «…permanently delete this file?», «Original location:», «Type / Size / Date modified / Date created» | | | NÃO MEDIDO (redação do Windows 11 de memória) |

Pasta **não mostra tamanho** (medido: só nome e data da criação), por isso não há soma recursiva e nada a limitar por orçamento. Tipo = `explorerTypeText`, tamanho = `explorerInfoTipSize` (3 dígitos significativos truncados, «1,87 KB»), data = `explorerDateText` (`dd/MM/yyyy HH:mm`; em en-US o Windows usa `MM/dd/yyyy h:mm tt`: **NÃO aplicado**). Local original = atributo GIO `trash::orig-path` (caminho POSIX, não o do Windows). Miniatura 60×60 = ícone do tipo de arquivo do próprio app (o do Windows é a miniatura real: lacuna).

Leitura das propriedades: um trabalhador (pthread) lê o item com `g_file_query_info(NOFOLLOW_SYMLINKS)`; a GUI espera no máximo `kQueryBudgetMs = 1200 ms` e, vencido o prazo, cancela e abre a caixa só com o nome (o mesmo esquema das sondas do infotip: uma montagem pendurada não congela a janela). A contagem da Lixeira usa `trash::item-count` (O(1)); sem o atributo, enumera até `kMaxCounted = 200000`. Vários itens não consultam nada (só a quantidade). Um link simbólico é tratado como arquivo (é o link que sai).

### 11.4 Decisão de comportamento: **Não é o botão padrão; Sim por opção** (+ escudo de entrada)

**Decisão do usuário (diverge do Windows medido, declarada):** «manter o Não como padrão e adicionar uma opção nas configurações para usar o Sim como padrão». O Windows mede o contrário (M-B: Enter → Sim, foco inicial em Sim, anel pontilhado no Sim), e a primeira versão do lote L2 seguia o medido (`kYesIsDefault = true`). Agora:

| | opção **desligada** (padrão do app) | opção **ligada** |
|---|---|---|
| foco inicial, Enter, Espaço, anel pontilhado e borda de acento | **Não** | **Sim** (como o Windows medido) |
| Esc, X, Alt+F4, fechar por código | Não | Não |
| Sim só por | clique, tecla **S** (acelerador), Tab+Enter | clique, S, Enter, Espaço |
| escudo de 400 ms | vale | vale |

- **A opção**: Preferências → *Comportamento* → «Operações em arquivos» (`PreferencesDialog`, caixa `confirmYesDefault`, ao lado de «Pedir confirmação antes de excluir arquivos» / «…mover arquivos para a "lixeira"»): **«Usar "Sim" como botão padrão nas confirmações de exclusão»** (en: *Use "Yes" as the default button in delete confirmations*), com dica que diz que o padrão seguro é «Não» e que Esc, o X e Alt+F4 sempre respondem «Não». As Opções de Pasta do Explorer não têm opções de confirmação de exclusão (só esta janela), logo não há segunda cópia a sincronizar com `syncFolderOptions`.
- **A chave**: `[Behavior] ConfirmDeleteYesDefault` em `settings.conf` (`Settings::confirmDeleteYesDefault()` / `setConfirmDeleteYesDefault()`), **padrão `false`**; um arquivo antigo sem a chave lê como desligada. Só grava ao OK/Aplicar.
- **Leitura**: `ExplorerFilePrompts::yesIsDefault()` lê a configuração viva **a cada caixa** (sem cache): marcar a opção vale já na próxima caixa, sem reiniciar. Vale para as três: excluir (Lixeira e permanente) e Esvaziar Lixeira (todas passam por `configure()`).
- **escudo de entrada de 400 ms** (`kInputShieldMs`): enquanto a caixa tem menos de 400 ms de aberta, todo `KeyPress`/`KeyRelease`/`Shortcut` dirigido a ela é descartado, **exceto Esc** (que responde Não: sempre seguro). Aplica-se ao Enter, Espaço, letras aceleradoras e Alt+tecla, **com a opção desligada e ligada**. O mouse não é blindado (é deliberado). Implementado como filtro de eventos do aplicativo vivo só durante a caixa (`ConfirmShield`), sem tocar no motor.
- **Esc, X e Alt+F4 = Não** (`setEscapeButton(No)`; Alt+F4 = fechamento espontâneo da janela). Fechar por código também = Não.
- **uma pergunta por vez**: um segundo pedido com a caixa aberta (ou sendo preparada) responde Não (`aSecondPromptWhileOneIsOpenAnswersNo`). Enquanto o trabalhador lê as propriedades a GUI não processa eventos: teclas digitadas ficam na fila e chegam à caixa já aberta (dentro do escudo), não à janela de trás.
- **Testes** (`tst_fileprompts`): `theDefaultButtonIsNaoUnlessTheOptionIsOnAndHasTheFocus` (padrão, foco e borda de acento nos dois estados, claro/escuro, pt/en), `theOptionIsReadAtEveryBoxWithoutRestart`, `simIsTheOnlyAnswerThatReachesLibfm` (13 caminhos × 2 estados: Enter/Espaço/Tab+Enter, S, clique, Esc, X, Alt+F4), `enterOrSpaceTypedBeforeTheBoxIsUpDoNotConfirm` (escudo nos dois estados), `emptyTheBinAsksWithTheRightTextsAndOnlySimDeletes`, `theMainWindowHonoursConfirmTrashConfirmDeleteAndUseTrash` (janela principal real, mudança da opção sem reiniciar), `theOptionIsOffInAFreshConfigurationAndIsSavedAndReloaded`, `thePreferencesWindowOffersTheOptionOffByDefaultSavesItAndShowsItAgain`, `theOptionIsTranslatedAndLeavesNoPortugueseInEnglish`, `textFit` (inclui a janela de Preferências).
- Capturas: `docs/fidelity/delete-prompts/default-{nao,sim}-{light,dark}-pt-dpr1.png`, `preferences-option-*.png`.

### 11.5 Ícones

Desenhados à mão (SVG inline, `viewBox` 37×39 = o slot medido) a partir de `.state/p8/w8-ref/M-B/`: lixeira translúcida com o emblema azul de reciclagem, folha com cantinho dobrado e X laranja, pasta amarela com X laranja; o triângulo amarelo é o ícone Warning do motor. Iguais no claro e no escuro (como no Windows). A olho: proporções e cores próximas; o emblema de reciclagem é mais fino que o da VM e a lixeira tem menos textura.

### 11.6 Fora do lote / lacunas

- ~~**«Este arquivo é muito grande para a Lixeira. Deseja excluí-lo permanentemente?»**~~ e ~~a janela «Excluindo…»~~: feitos no lote w17 (§11.9).
- ~~`desktopwindow.cpp` (5 chamadas) e qualquer outra chamada com `prompt = true` do libfm continuam com a caixa do libfm.~~ Fechado na onda 13 (§11.7).
- Anel de foco: aparece sempre (o Windows só o mostra quando a caixa foi aberta pelo teclado).
- Miniatura = ícone do tipo (não a miniatura real de imagens); texto en-US de memória; data sem o formato en-US.
- Arrastar para a Lixeira (`explorerstyle_nav.cpp`) continua sem pergunta de Lixeira, como o Windows (a pergunta de exclusão permanente de §11.7 vale quando o item não tem Lixeira).

### 11.7 Onda 13 (w13-del): nenhum caminho de exclusão chega ao libfm sem a caixa do app

Achados da revisão da onda 12 (A2, M1, M2, M4). Código: `explorerfileprompts.*` (+ `explorersafetext.*`, um hunk em `launcher.cpp`, `view.cpp`, `explorerstyle_nav.cpp`, `desktopwindow.cpp`); testes: `tests/delpaths` (`delpaths-dpr-1/2`) e um caso em `tests/nav`.

**A2 — sistema de arquivos sem Lixeira.** O trabalho de Lixeira do libfm (`TrashJob`) separa o que não pode ir (`unsupportedFiles`: `g_file_trash` devolveu `G_IO_ERROR_NOT_SUPPORTED`, ou `fm_config->no_usb_trash` e o item está numa mídia removível) e, **depois** do trabalho, o `FileOperation::onJobFinish` abre uma `QMessageBox` própria («Excluir permanentemente?», texto do patch 0003: padrão Não, Esc = Não) e chama `deleteFiles(..., false)` — sem escudo de 400 ms, sem a opção, fora da caixa do app. O app agora decide **antes**: `ExplorerFilePrompts::trashSupport(paths)` lê, num trabalhador com orçamento de 1,2 s, `access::can-trash` de cada item **sem seguir links** (`G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS`; é o mesmo teste que o `g_file_trash` do GLib faz: casa do usuário → sim; outro volume → só se o topo tem `.Trash`/`.Trash-uid` ou é gravável; mídia interna do sistema → não) e a regra de mídia removível do libfm. Resultado: **Sim** (todos), **Não** (pelo menos um), **Desconhecido** (orçamento esgotado ou item ilegível: segue a rota da Lixeira e o libfm relata o erro verdadeiro). Em `trashFiles`, **Não** ⇒ a caixa «Excluir Arquivo / Pasta / Vários Arquivos» **permanente** (a do §11.3, texto do Windows «Tem certeza de que deseja excluir … permanentemente», padrão Não, escudo, Esc/X/Alt+F4 = Não, opção lida a cada caixa) e só um Sim chama `deleteFiles(prompt=false)`; **nunca** se chama `trashFiles` do libfm com um item que não dá Lixeira. Pergunta **sempre**, seja qual for `ConfirmTrash`/`ConfirmDelete` (o usuário pediu a Lixeira, não isto). Seleção mista: a caixa fala de **todos** os N itens («excluir permanentemente estes N itens») e um Sim exclui todos; não há duas operações. Teste de gancho: `ExplorerFilePrompts::setCanTrashHook`. Teste real: tmpfs em `/dev/shm`.

**Lacuna que sobra (não evitável sem mexer no overlay, que é fixo).** Se o GIO diz que dá (`can-trash` verdadeiro) e o `g_file_trash` mesmo assim devolve `NOT_SUPPORTED` — a pasta da Lixeira do volume não pôde ser criada na hora (volume somente leitura, dono errado em FAT, corrida de montagem) — o libfm ainda abre a pergunta dele depois do trabalho (padrão Não, em português, **sem** escudo de 400 ms e sem a opção). Outros motivos de falha (cota, permissão, I/O) **não** passam por ela: viram `emitError`, a janela de erro do app. A pergunta do libfm é uma confirmação (nada some sem clicar Sim) e não está acessível ao app (a chamada é interna ao `FileOperation::onJobFinish`).

**M1 — pontos de entrada.** Todos os pontos do app que levam ao libfm de exclusão, e o que cada um faz agora (grep de `trashFiles|deleteFiles|emptyTrash|FileOperation::Trash|Delete` em `pcmanfm/` e no libfm do overlay; o guarda `onlyThePromptsModuleCallsLibfmToTrashOrDelete` do teste falha se uma chamada nova nascer fora de `explorerfileprompts.cpp`):

| Ponto de entrada | Antes | Agora |
|---|---|---|
| Delete / Shift+Delete / botão «Mover para a Lixeira» da barra (`MainWindow::on_actionDelete_triggered`) | caixa do app (L2) | igual, + decisão de Lixeira de A2 |
| «Excluir» / «Mover para a Lixeira» do menu de contexto das vistas, arquivo e pasta, estilo Windows 11 (barra de ações) e Windows 10 (`Fm::FileMenu::onDeleteTriggered`) | caixa do libfm (inglês, sem escudo) | `ExplorerFilePrompts::interceptFileMenu` (chamada em `Launcher::guardFileMenu`, que já corre em `View::prepareFileMenu` e na árvore do painel lateral) desliga o tratador do libfm e chama `deleteSelection` (Lixeira ou permanente, conforme `UseTrash`/itens já na Lixeira) |
| «Excluir» de um item **dentro** da Lixeira | caixa do libfm | idem: permanente, caixa do app |
| «Empty Trash» do menu de fundo da Lixeira (`Fm::FolderMenu`, `deleteFiles(trash:///, true)`) | caixa do libfm | `interceptFolderMenu` (em `View::prepareFolderMenu`): `emptyTrash` do app (conta, mostra «Local original», só Sim apaga) |
| Painel lateral: «Excluir» do nó, «Esvaziar Lixeira» (`explorerstyle_nav.cpp`) | caixa do app (L2) | igual |
| Arrastar arquivos para o item Lixeira do painel lateral | `trashFiles(.., false)` do libfm direto | `ExplorerFilePrompts::trashFiles(.., false)`: sem pergunta de Lixeira (como o Windows), mas item sem Lixeira ⇒ caixa permanente |
| `Fm::PlacesView::onEmptyTrash` / `PlacesModel::dropMimeData` (libfm) | — | inalcançáveis pela UI: a `PlacesView` só existe escondida (a árvore do app é outro widget com modelo próprio) e todos os comandos dela são os do app |
| Área de trabalho (`desktopwindow.cpp`: Delete, Shift+Delete, soltar na Lixeira ×2, «Esvaziar Lixeira» do ícone, remoção dos atalhos `computer`/`network`) | 6 chamadas ao libfm | todas por `ExplorerFilePrompts` (Delete/Shift via `deleteSelection`; soltar via `trashFiles`; esvaziar via `emptyTrash`, adiado para depois do menu). A remoção dos atalhos que o próprio app criou segue sem pergunta (`deleteFiles(.., false)`, desmarcar em Preferências é o gesto do usuário). **`desktopwindow.cpp` não é compilado neste fork** (`Application::createDesktopWindow` devolve `nullptr`; o arquivo não está no CMake): as trocas foram só verificadas por compilação de sintaxe isolada, sem teste de execução |

**M4 — nome e «Local original» na caixa.** `Plan` passa o nome do item e o caminho original por `explorerSafeText` (a função de `safeName` do diálogo de cópia, movida para `explorersafetext.*` e reutilizada por ambos): controles, quebras de linha e formatação bidi (U+202A..202E, U+2066..2069, U+200E/F, U+061C…) viram U+FFFD; ZWJ/ZWNJ ficam. O tipo («Tipo: Arquivo EXE») vem do nome já limpo. As linhas de dados já eram `QLabel` com `Qt::PlainText` (`explorermessagebox.cpp`); o teste confere o formato.


### 11.8 Onda 14 (w14): fechamento da revisão da onda 13 (N1–N10, M5, M8)

Código: `explorerfileprompts.*`, `mainwindow.cpp` (menu de abas), `explorerrenameprompts.cpp`, `explorerchooser.*`, `explorerproperties.cpp`. Testes: `tests/delpaths`, `tests/fileprompts`, `tests/transient`, `tests/rename`, `tests/properties`. Cada correção tem um teste que falhou antes (RED) e passa depois.

**N1 — «Selecionar tudo» da Lixeira.** O libfm só cria «Empty Trash» quando a pasta não está vazia **no instante em que o menu é montado**; com a Lixeira vazia, ou ainda carregando, a primeira ação é «Select All» e o código a religava a `emptyTrash` (desligando todas as conexões dela). `interceptFolderMenu` agora só toma a primeira ação se ela **não** for nenhuma das ações que o libfm expõe por ponteiro (`createAction`, `pasteAction`, `selectAllAction`, `invertSelectionAction`, `sortAction`, `showHiddenAction`, `propertiesAction`) **e** for seguida do separador que o libfm põe depois dela; nunca pelo texto (a tradução o muda). Teste `theSelectAllEntryOfTheLixeiraMenuIsNeverRewiredToEmptyTrash` (Lixeira real do shard privado): vazia e carregada, montada **durante** o carregamento com itens (RED: a seleção ficava vazia e a pergunta de esvaziar abria) e com itens (a primeira ação continua sendo a de esvaziar, com a caixa do app).

**N4 — «desconhecido» não é a rota da Lixeira.** Quando a consulta `access::can-trash` não termina no orçamento (montagem morta), falha ou o GIO não sabe, a rota da Lixeira deixava o libfm perguntar depois («Do you want to delete them instead?», inglês, **Sim** como padrão, sem escudo). Agora `trashFiles` trata `Unknown` como `No`: a caixa **do app** de exclusão permanente (Não padrão, escudo de 400 ms, Esc/X = Não, opção `ConfirmDeleteYesDefault` como as demais) com o texto «Não foi possível verificar se este arquivo/esta pasta pode ir para a Lixeira. Tem certeza de que deseja excluí-lo(a) permanentemente?» (vários itens: «… estes N itens podem ir para a Lixeira. … excluí-los permanentemente?»), para que «permanentemente» não pareça uma certeza que o app não tem. Só um **Sim** chama o libfm, e como `deleteFiles(prompt = false)`. Custo para o usuário: numa montagem lenta, o Delete que antes ia para a Lixeira agora pergunta (padrão Não). Falso «desconhecido» só pergunta a mais.

**N5 / M5 — nada de janela congelada.** A espera do trabalhador (consulta de Lixeira, propriedades do item da caixa, contagem do «Esvaziar Lixeira») era uma `QWaitCondition` de até 1,2 s na thread da GUI, a cada exclusão (inclusive a de Lixeira sem pergunta). Agora a GUI espera num `QEventLoop` aninhado que **ignora entrada do usuário** (`ExcludeUserInputEvents`; temporizadores, repintura e o resto do app seguem) e o trabalhador o acorda por evento enfileirado; o orçamento interativo é `kInteractiveBudgetMs = 150`. Passados os 150 ms: a consulta de Lixeira vira «desconhecido» (caixa do app, N4), as propriedades ficam de fora (a caixa nomeia o item pelo nome-base) e a contagem vira «todos os itens da Lixeira». Reentrada durante a espera (`g_deciding`, `g_preparing`) não faz nada; se a janela dona some durante a espera, nada é excluído. Os parâmetros de orçamento das funções públicas (`factsOf`, `trashItemCount`, `trashSupport`, padrão 1,2 s) seguem como estavam para quem os chama sem pressa (testes). **Não feito nesta onda (decisão; feito no w17, §11.9):** preencher a caixa com as propriedades quando elas chegarem **depois** de aberta — `ExplorerMessageBox::setDataLines` reconstrói o painel visível (`rebuild()`), o que zeraria o foco/botão padrão de uma caixa de segurança, e `explorermessagebox.*` não era tocado nesta onda. Testes (gancho `setProbeHook` que faz todo trabalhador dormir 5 s): `aHungMountNeverFreezesTheWindowAndTheDeleteKeyFallsToTheAppBox` (Delete real, batimento de `QTimer` de 10 ms sem lacuna > 500 ms, caixa em < 1 s, Não não chama o libfm, Sim chama `DeletePermanently`), `theBoxOfAPermanentDeletionAndOfEmptyingOpensWithoutWaitingForAHungMount`, `unknownTrashSupportAsksWithTheAppBoxAndNeverReachesLibfmWithoutSim` (substitui o teste que fixava a rota da Lixeira). RED: 1201 ms de congelamento e `MoveToTrash` sem pergunta.

**N2 e N3 — decisão, sem mudar código.**
- *N2 («um item sem Lixeira faz a seleção toda virar exclusão permanente»):* **aceito.** A caixa lista os N itens («excluir permanentemente estes N itens»), tem **Não** como padrão e escudo, e dividir a seleção em dois grupos (os que vão para a Lixeira e os que não) geraria **duas perguntas** em sequência para uma só ação do usuário, com o risco de o segundo «Sim» ser dado no embalo do primeiro. Quem responde Não não perde nada.
- *N3 (a caixa permanente do fallback segue `ConfirmDeleteYesDefault`):* **aceito.** A opção é uma escolha explícita do usuário (Preferências, desligada por padrão) e vale para **todas** as caixas de exclusão do app; abrir uma exceção só neste ramo tornaria a opção imprevisível. Com ela desligada (o padrão) o padrão é sempre **Não**, e o escudo de 400 ms vale nos dois casos.

**N6.** «Fechar guia» e «Duplicar guia» do menu de abas seguram o quadro por `QPointer`, como as outras duas linhas (RED: SIGSEGV ao escolher a linha depois de desligar a divisão com o menu aberto). **N7.** `associationTip_` (gravado e nunca lido) removido. **N8.** A caixa de «nome já usado» diz «pasta» quando o destino é um **link para pasta** (o nome parece pasta ao usuário); a mescla continua só para pasta real dos dois lados. **N9.** Propriedades passa por `explorerSafeText` o título, o «Local:», o «Nome do objeto:» da aba Segurança, o tipo («… (.ext)»), as linhas da aba Detalhes, os nomes da seleção múltipla e o nome do aplicativo; o campo de nome editável da seleção única **não** (é o nome real que o usuário pode renomear). Não há rótulo de «destino do link» nas Propriedades do app.

**N10.** Revisado de novo: o `PlacesView` do libfm só existe escondido e todos os comandos da árvore visível são os do app; o soltar de **arquivos** sobre a Lixeira da árvore vai a `ExplorerFilePrompts::trashFiles` (`explorerstyle_nav.cpp`), e o `dropMimeData` do modelo só recebe o arrasto interno de favoritos. Os `trashFiles`/`deleteFiles` de `placesview.cpp:365/401` e `placesmodel.cpp:586` não são alcançáveis pela interface (conclusão por leitura do código, **sem** teste de execução): fica registrado como lacuna **verificada só por leitura**.

**M8 (atributos recursivos de Propriedades na thread da GUI) — lacuna aberta, fora desta onda.** Continuam valendo as ressalvas da revisão da onda 12: a travessia roda na thread da GUI, desce por pontos de montagem sem limite de profundidade, a corrida `lstat`→`chmod(path)` (usar `fchmodat(AT_SYMLINK_NOFOLLOW)`/fd) e a falha no meio que deixa metade alterada.


### 11.9 Lote w17: «muito grande para a Lixeira», «Excluindo…» e as propriedades que chegam tarde (M5)

Código: `explorerfileprompts.*`, `explorertransferdialog.*`, `explorermessagebox.*` (hunk mínimo, abaixo). Testes (RED → GREEN em cada item): `tests/fileprompts/tst_fileprompts.cpp` (`lateProperties_*`, `lateContentOfTheEngine*`, `lateCount*`, `lateRows*`, `theTooLarge*`, `aTrashOperationAsksTooLarge*`, `theDeleteWindow*`, `cancelOnTheDeleteWindow*`, `capturesOfTheDeleteWindow`). Capturas offscreen conferidas a olho contra `w8-ref/M-B/*/big1-*` e `w11-ref/5-excluindo/*` (DPR 1 e 2, claro e escuro).

**M5 restante — as linhas de dados que chegam depois (`explorermessagebox.*`).** `ExplorerMessageBoxSpec` ganhou `reserveDataLines` / `reserveDataThumb`; `ExplorerMessageBox::reserveDataBlock(linhas, miniatura)` (antes de mostrar) reserva a altura e a largura do bloco (a coluna inteira de 410 px: o que chega nunca alarga a janela) e `ExplorerMessageBox::updateLateContent(...)` / `ExplorerMessageBoxPanel::updateLateContent` troca título, frase, ícone e linhas **no lugar, sem `rebuild()`**: os botões são os MESMOS objetos, o foco, o botão padrão, o escudo de 400 ms e o tamanho da janela ficam como estavam (teste: ponteiros dos botões, `focusWidget()`, `visibleSize()`, `dataRect()` iguais antes e depois; Enter/Espaço dentro do escudo não agem; Enter depois da atualização responde o padrão, Não). Cada parte só entra se couber no espaço que a caixa já tem (frase que precisaria de mais linhas, mais linhas que as reservadas: ficam como estavam e `updateLateContent` devolve `false`). `setDataLines()` e o resto do motor não mudaram (continua reconstruindo, para o que se sabe antes de mostrar); `sameSpec` compara os dois campos novos. Hunk declarado: ~50 linhas novas em `explorermessagebox.{h,cpp}`, nenhuma existente alterada além de `build()` (rótulos de dados = `max(linhas, reserva)`, miniatura reservada, largura da coluna).
`ExplorerFilePrompts` (a chamada): o trabalhador que lê o item **continua vivo enquanto a caixa está aberta** (`startJob` / `waitJob`; antes era cancelado aos 150 ms) e a caixa abre aos 150 ms **com o nome do item e o espaço de 4 linhas + miniatura (6 na Lixeira: «Local original:» + caminho)**; um `QTimer` de 40 ms (`LateSource`) consulta o trabalhador e, quando ele responde (até `kQueryBudgetMs` = 1,2 s; depois é cancelado e a caixa fica como está), preenche **no lugar** — se o item era uma pasta, também o título, a frase e o ícone mudam (a caixa abre com a redação de arquivo, a melhor aposta sem a leitura). «Esvaziar Lixeira» com a contagem tardia (a caixa abre dizendo «todos os itens da Lixeira»): com 2 ou mais itens a frase ganha o número no lugar; com 0 ou 1 a frase genérica, que continua verdadeira, fica (trocar para a caixa de arquivo mudaria título, ícone e linhas). Fechar a caixa cancela o trabalhador.

**«Este arquivo é muito grande para a Lixeira.»** O GIO não tem limite de tamanho para consultar (`access::can-trash` só diz se o volume tem Lixeira), então **o app reage ao erro**. Texto medido (M-B, confirmado em `w17-ref/2-muito-grande`): título «Excluir Arquivo»; «Este arquivo é muito grande para a Lixeira.» ⏎ linha em branco ⏎ «Deseja excluí-lo permanentemente?»; nome / Tipo / Tamanho / Data de modificação com a miniatura; Sim (Alt+S) / Não; Esc = Não. Pasta: «Excluir Pasta» / «Esta pasta é muito grande para a Lixeira.» ⏎ ⏎ «Deseja excluí-la permanentemente?» — **INFERIDO** (mesma frase no feminino; o título e as linhas são os da caixa de pasta medida). en: «This file is too large for the Recycle Bin.» ⏎ ⏎ «Do you want to permanently delete it?» — NÃO MEDIDO (de memória). O caminho: `ExplorerTransferDialog::error()` (a janela da operação de Lixeira é a do app) vê `G_IO_ERROR_NO_SPACE` (sem espaço / cota no local da Lixeira) numa operação `Trash` e chama `ExplorerFilePrompts::askTooLargeForTrash(item)`: a mesma caixa `Confirm` das outras exclusões (Não padrão; Sim padrão só com `ConfirmDeleteYesDefault`; escudo de 400 ms; Esc / X / Alt+F4 = Não; uma pergunta por vez: se outra estiver aberta o item é deixado). **Nada é excluído na hora**: um Sim só anota o item (`deleteAfterOperation`) e o `error()` devolve CONTINUAR (o trabalho de Lixeira segue para o próximo item); quando a operação termina, o item vai para `deleteFiles(prompt = false)` (o «Sim» já foi dado nesta caixa); um **cancelar** da operação esvazia a lista (nada é excluído por trás), um Não deixa o item onde está. Outros erros de Lixeira (permissão, E/S…) e o mesmo erro em Copiar / Mover / Excluir seguem a página de erro de sempre (teste). **Diferenças declaradas:** no Windows é a janela `OperationStatusWindow` (449×253, canto superior esquerdo, ícone de relógio, «Mais detalhes» desabilitado, sem ícone no corpo); no app é a caixa `Confirm` de 482 px centrada (com o ícone de folha com X, 218 px de altura por causa das duas frases) — a medida só descreve o texto e o comportamento, o desenho é o das outras exclusões.
**O que o overlay do libfm AINDA faz (lacuna, não evitável: o overlay é fixo).** O `TrashJob` do libfm trata `G_IO_ERROR_NOT_SUPPORTED` **sozinho**: junta o item em `unsupportedFiles` e, no fim do trabalho, `FileOperation::onJobFinish` abre a pergunta dele («Excluir permanentemente?», padrão Não, sem escudo, sem a opção do usuário) — esse erro **nunca** passa por `error()`, então o app não o intercepta. O app evita o caso ANTES (`trashSupport`/`access::can-trash`, §11.7); o que sobra é o volume que diz «sim» e depois recusa (Lixeira que não pôde ser criada na hora). `G_IO_ERROR_NO_SPACE` e os demais erros viram `emitError` → a janela do app, que é onde a caixa nova entra. Nenhum código do libfm foi alterado.

**«Excluindo…» (exclusão permanente e «Esvaziar Lixeira»).** A janela já era a do app: `ExplorerTransferDialog` em modo «itens» (o mesmo desenho medido da cópia: 449×165 / 287, barra 395×15 `#60CDFF`/`#383838`, gráfico 395×80 em **itens/s**, «Nome / Tempo restante / Itens restantes», amarelo `#FCE100` quando pausado, claro e escuro) — o diálogo do libfm nunca aparece (`setDialogFactory`). O que faltava e entrou: (a) **o atraso** — o libfm mostra a janela a 1,0 s (`SHOW_DLG_DELAY`) e o Windows mediu 1,11–1,40 s (`w11-ref/5-excluindo`): as janelas de excluir / reciclar esperam `kExtraShowDelayMs` = 200 ms a mais (1,2 s no total); uma operação que acaba nesse tempo nunca mostra janela; uma página de erro ou de conflito e `showNow()` a mostram na hora; copiar / mover não foram medidos e não mudam; (b) «Itens restantes: **N (tamanho)**» também na exclusão (o trabalho de excluir conhece os bytes; o de Lixeira conta itens nos dois números e não mostra tamanho); (c) testes de cancelamento e legibilidade. **Pausar / Retomar: NÃO oferecido para exclusão** — o `DeleteJob` do libfm não coopera com a pausa (`supportsCooperativePause()` é `false`; só a cópia de um arquivo nativo tem o ponto de pausa do patch 0002) e o overlay não muda: o botão fica escondido (um botão desabilitado fingiria um recurso) e o Cancelar mantém o lugar medido. **Cancelar funciona de verdade**: `reject()` → `requestCancellation()`; o `DeleteJob` confere `isCancelled()` entre os itens (teste real: um item que falha, página de erro aberta com o trabalho parado, clique em Cancelar da janela de «Excluindo», «Ignorar» → os itens seguintes continuam no disco). «Mais detalhes» expande o gráfico e as três linhas (já testado na onda 6; capturas desta onda). Medido e conferido nas capturas: título «N% concluído», «Pausado - N% concluído» (amarelo), link da pasta, rótulo «Velocidade: N itens/s». **Tema claro: NÃO MEDIDO** (as capturas claras são a inferência do motor: mesmos tons do diálogo de cópia clara, `docs/fidelity/transfer-dialog.md`). Contraste ≥ 4,5:1 medido em pixels (resumo, percentual, linhas, «Mais detalhes»; ≥ 3:1 no glifo ✕) com a folha de estilo real do app, claro e escuro, DPR 1 / 2, excluir e reciclar, recolhido e expandido.

**Lacunas que ficam (w17).** Variante «vários itens» da caixa «muito grande» (não medida no Windows e não existe aqui: o erro chega **por item**, então cada item grande tem a sua caixa de um item); Pausar na exclusão (libfm); o desenho da caixa «muito grande» (janela de operação do Windows); texto en de «muito grande»; «Excluindo» em tema claro e o estado pausado recolhido; singular («1 item») e «Preparando» do progresso de exclusão; a redação de arquivo da caixa tardia quando o item era uma pasta (corrigida no lugar, mas o app abre antes de saber); o ícone do relógio na barra de título da caixa «muito grande».
