# Auditoria do tema dos diálogos (Onda 19) — todo diálogo acompanha o claro/escuro do aplicativo

Autor: Grekto. Pedido (verbatim, `.state/agents/p8-user-requests.md`, Onda 19): «todos os diálogos (incluindo preferências e opções de pasta) precisam ficar no tema
acompanhando o app principal … o diálogo de opções de pasta … precisa de um makeover … crie uma aba chamada preferências … deixe o diálogo … com altura um pouco maior».
Código: `pcmanfm/explorerdialogskin.*` (moldura + folha dos controles), `explorerfolderoptions.cpp`, `explorerproperties.cpp` (`PropsLook`), `explorerframeddialog.*`
(`followApp`), `application.cpp` (`ProxyStyle`, `Application::preferences(page, owner)`). Testes: `tests/dialogtheme/` (`tst_dialogtheme`, CTest `dialogtheme-dpr-*` e
`dialogtheme-textfit-dpr*-font*`), `tests/options`, `tests/dialogskin`, `tests/msgbox`, `tests/properties`.
Convenção: **MEDIDO** (VM Windows 11 26H2, `.state/p8/w19-ref/2-opcoes-pasta/RESUMO.md`) · **INFERIDO** (escolha de projeto) · **NÃO MEDIDO**.

## 1. Método

`DIALOGTHEME_SHOTS=<dir> tst_dialogtheme inventory` (offscreen, QT_SCALE_FACTOR 1 e 2, tema claro e escuro) abre cada diálogo com a folha REAL da janela principal por baixo
(`MainWindow` dona), tira uma captura e imprime uma linha `AUDIT|…`: o corpo (cor mais comum dos pixels opacos) segue o tema? tem moldura `ExplorerDialogChrome`
(X no tema)? quantos dos 4 cantos da captura são transparentes? ordem dos botões? tamanho. O mesmo varrido vira o contrato (`everyDialogFollowsTheApp`,
`aThemeChangeRepaintsOpenDialogs`, `comboPopupsFollowTheApp`, `keyboardFocusIsVisible`, `textFitMatrix`, `buttonOrderIsWindowsWhateverThePlatformThemeSays`).

## 2. Inventário (`grep QDialog|QMessageBox|QFileDialog|QInputDialog|QColorDialog|QFontDialog|Fm::*Dialog`)

ANTES = medido no commit-base `1c45d4b` com a app escura (capturas DPR 1 vistas; **DPR 2 do ANTES não capturado**: o binário antigo não foi recompilado, o código era o mesmo
nos dois DPR). DEPOIS = este lote, DPR 1 e 2 vistos, claro e escuro.

| diálogo (origem) | ANTES: segue o app? | cantos | moldura / X | dropdowns / botões | DEPOIS |
|---|---|---|---|---|---|
| **Opções de Pasta** (`ExplorerFolderOptions`) | **não: sempre claro** (`#F7F7F7`) | **retos** (0/4) | barra própria, «×» de `QPushButton` fora do tema | Fusion clássico; botões fixos 73×21 | `QDialog` vestido pela skin: segue o app (ao vivo), raio 8, X no tema, combos/abas/grupos Fluent, 4 abas, ~565 px (era 487) |
| **Preferências** (`PreferencesDialog`) | **não: sempre claro** | 4/4 | moldura clara | ordem **Aplicar/Cancelar/OK** com o tema GTK3 | segue o app; OK, Cancelar, Aplicar fixos (`ProxyStyle`) |
| **Conectar ao servidor** (`ConnectServerDialog`) | **não: sempre claro** | 4/4 | moldura clara | — | segue o app |
| **Criar lançador** (`DesktopEntryDialog`) | **não: sempre claro** | 4/4 | moldura clara | — | segue o app |
| Renomear em lote (`BulkRenameDialog`) + `QProgressDialog` | sim | 4/4 | no tema | skin | igual + controles Fluent |
| Sobre (`ExplorerAboutDialog`) / Atalhos ocultos | sim | 4/4 | no tema | skin | igual |
| Editar favoritos / Pesquisar arquivos (libfm `Fm::EditBookmarksDialog`, `Fm::FileSearchDialog`) | sim | 4/4 | no tema | skin | igual |
| `QInputDialog`, `QColorDialog`, `QFontDialog`, `QFileDialog` (de widgets) | sim | 4/4 | no tema | skin | igual; combos com popup Fluent |
| `QFileDialog` nativo (Portal/GTK) | da plataforma | — | da plataforma | — | **não tocado** (a skin não veste o que a plataforma mostra) |
| **Propriedades** (`PropertiesDialog`, arquivo e pasta) | **não: sempre claro** (`#F9F9F9`) | 4/4 (forma própria) | próprio, X claro | desenhados à mão | segue o app (ao vivo): `PropsLook::Tone` claro = os valores medidos de sempre, escuro = tokens escuros do diálogo |
| **Permissões para …**, **Confirmar Alterações de Atributo**, **Aplicando atributos** (`ExplorerFramedDialog`) | **não: sempre claros** (`classicTheme`) | 4/4 | no tema claro | — | `followApp()`: claro = Win32 clássico inalterado, escuro = diálogo escuro (ao vivo) |
| Editor do menu de contexto (`ExplorerMenuEditor`) | sim (próprio) | 4/4 | próprio, no tema | próprio | igual; texto secundário claro `#656565` (4,49:1 → ≥ 4,5:1 nos pixels) |
| Seletor «Abrir com» (`ExplorerAppChooser`) | sim (escolhido ao abrir; **não** muda com a janela aberta: modal curto) | 4/4 | sem faixa (medido) | — | igual |
| Caixas de mensagem do app (`ExplorerMessageBox`, perfil Shell) | sim | 4/4 | no tema | — | igual |
| **`QMessageBox` (libfm, Qt, estáticos)** — perfil Win32 | **não: claro no escuro** (medido no Windows) | 4/4 | claro | — | **segue o app** |
| Cópia / conflito / erro (`ExplorerTransferDialog`, `ExplorerConflictDialog`) | sim (`paletteIsDark` ao criar e em `changeEvent`) | 4/4 | próprio, no tema | próprios | igual (fora da varredura: precisam de uma `Fm::FileOperation`; testes próprios `transferdlg`) |
| «Usar ícones do Windows» (`DownloadDialog`) | sim (`QDialog` com pai: a skin veste) | 4/4 | no tema | skin | igual |
| `AutoRunDialog`, `DesktopPreferencesDialog` (modo desktop, morto no build) | `QDialog` comum: a skin veste | — | — | — | igual (só lido no código) |
| `Fm::FilePropsDialog`, `Fm::AppChooserDialog` do libfm | **não alcançáveis** (substituídos por Propriedades e «Abrir com» do app) | — | — | — | — |

Defeitos conhecidos do pedido, todos fechados: Preferências/Conectar/Lançador/Propriedades/sub-diálogos/`QMessageBox` claros no escuro; Opções de Pasta sem cantos
arredondados, com «×» fora do tema e combos clássicos; ordem **Aplicar/Cancelar/OK** em Preferências.

## 3. O que mudou e por quê

- **Tema.** `ExplorerDialogSkin::alwaysLight` saiu: nenhum diálogo é claro-só (a propriedade `explorerDialogLook` continua sendo uma saída opt-in). O perfil Win32 do
  `QMessageBox` deixou de forçar claro (a medida do Windows é claro nos dois temas; o pedido do usuário vence). Mudança de tema com o diálogo aberto: a skin reaplica
  paleta + folha em `ApplicationPaletteChange`; `PropertiesDialog` e `ExplorerFramedDialog::followApp` reaplicam **um turno depois** (o Qt resolve as paletas de todos os
  widgets DEPOIS do evento e desfaz um `setPalette` feito dentro dele) e **folha antes, paleta depois** (uma folha nova re-poleia o widget e restaura a paleta que ele
  guardou antes da folha antiga). Lição da folha da janela principal mantida: toda cor é declarada na folha do próprio diálogo (`QWidget { color }` do app vence paletas).
- **Ordem dos botões.** `ProxyStyle::styleHint(SH_DialogButtonLayout) = WinLayout` (`application.cpp`, hunk de 5 linhas): OK, Cancelar, Aplicar em TODO `QDialogButtonBox`,
  seja qual for o tema de plataforma (GTK3 inverte). Teste com um estilo-base que responde GnomeLayout. **RED:** com a linha desligada o teste falhava (2/2, claro e escuro); com ela, passa.
- **Opções de Pasta.** Deixou de ser um `QDialog` sem moldura com barra própria, palette Fusion clara e folha própria: é um `QDialog` comum, vestido pela skin (raio 8,
  borda 1 px, faixa de 30 px, X 32×30 com hover `#C42B1C`, MEDIDO). Sem tamanho fixo em pixels: `QLayout::SetFixedSize` (não redimensionável como a folha do Windows, mas
  nunca menor que o conteúdo em 1,2×/1,5× de fonte e DPR 1/1,5/2). **Altura:** 487 → ~565 px visíveis (+16 %; piso 545 no teste) e 400 px de largura (era 380): espaços
  entre linhas 1 → 3–6 px, sem os apertos das ondas 5 a 8. Ilustrações dos grupos seguem o esquema (arte clara no claro, escura no escuro).
- **Aba «Preferências»** (`tr "Preferências"` / en «Preferences»): grupo «Preferências do aplicativo», uma linha explicativa e o botão **«Abrir Preferências…»** (en «Open
  Preferences…», `objectName openPreferences`). **Modalidade decidida:** a janela de Preferências abre **empilhada, modal, por cima** de Opções de Pasta (as folhas de
  propriedades do Windows abrem os diálogos-filhos assim), com Opções de Pasta por baixo e **as escolhas pendentes e OK/Cancelar/Aplicar intactos**; Esc fecha só a de cima.
  Nunca duas instâncias: `Application::preferences(page, owner)` (hunk em `application.cpp/.h`) mantém o ponteiro único; se já houver uma visível, é trazida à frente.
  Ao fechar Preferências, Opções de Pasta recarrega os controles **só se não houver alteração pendente** (o que está pendente vence; Aplicar grava só o que difere do
  estado salvo, então não devolve um valor antigo por cima do que Preferências gravou). O item do menu avançado **permanece** (w19-chrome o move).
- **Controles Fluent na skin** (uma folha só, `sheetOf`; nada paralelo): campos/combo/spin com preenchimento de controle e traço inferior mais escuro, sublinhado de acento de
  2 px com foco; combo com `combobox-popup:0` (lista de itens com linhas arredondadas e realce suave em vez do menu clássico de realce azul sólido); abas «pivô» (topo
  arredondado, acento no topo da selecionada, contorno de acento com o foco do teclado); grupos com raio 6; anel de foco de acento nas caixas/rádios.
- **Privacidade (w19-home).** O relatório do w19-home não entregou chaves de privacidade em `Settings` (só o sinal `privacySettingsRequested` na página Início): a UI de
  arquivos recentes/frequentes e «Limpar» **fica como lacuna**; os campos «Mostrar pastas usadas frequentemente» e «Mostrar recomendações da conta» seguem desabilitados.

## 4. Opções de Pasta × Windows 11 (VM, `RESUMO.md`)

| item | medido no Windows | aplicado | status |
|---|---|---|---|
| raio, borda 1 px, faixa 30 px, X 31×29, hover `#C42B1C` | sim | sim (`ExplorerDialogChrome`) | MEDIDO |
| tamanho visível 382×488 | sim | **não: 400×~565 por pedido** (mais altura) | desvio do pedido |
| diálogo escuro no tema escuro | **não: o Windows NÃO escurece esta janela** | **sim, escurece** (pedido do usuário) | desvio do pedido |
| botões 73×21 | sim | 75×22 (padding 2, borda 1 do skin; 75×23 nos demais diálogos) | INFERIDO |
| abas: selecionada 2 px mais alta, fill `#F9F9F9`/hover `#EDEDED` | sim | selecionada sem margem + acento no topo, topo arredondado raio 6, hover | INFERIDO (estilo «guias» pedido) |
| combo fechado fill `#FDFDFD`, hover `#E5F1FB`/`#0078D4`; popup Win32 clássico `#0078D7` | sim | combos Fluent da skin (fill de controle, hover suave, popup com linhas arredondadas) | desvio do pedido («dropdowns parecendo clássico») |
| caixas/rádios 13×13 `#005FB8` | sim | 16×16 raio 3, acento do tema (skin) | INFERIDO |
| escuro: valores dos controles | **NÃO MEDIDO** (a janela nunca escurece) | tokens escuros do diálogo + `ctrl*` da skin | INFERIDO |
| foco do teclado, botão pressionado | **NÃO MEDIDO** | anel de acento | INFERIDO |

## 5. Verificação

RED/GREEN: o inventário `ANTES` (acima) já é o vermelho (Opções de Pasta, Preferências, Conectar, Lançador, Propriedades, `QMessageBox`: `follows=0` no escuro; Opções de
Pasta `framed=0`, 0/4 cantos); ordem dos botões: vermelho com o hint desligado (2/2 falham), verde com ele; os testes antigos que cravavam «claro no escuro»
(`lightOnlyDialogsStayLight…`, `win32BoxIsLightEvenInADarkApp`, `lightThemeIsScoped`, `separateModalLightThreeTabs`) foram reescritos para o contrato novo.
Capturas vistas a olho (offscreen, claro/escuro, DPR 1 e 2): `tst_dialogtheme inventory` + `subWindowsFollowTheApp` + `comboPopupsFollowTheApp`.

## 6. Lacunas declaradas

- ANTES em DPR 2 não capturado (ver §2). Sem gerenciador de janelas/compositor reais no offscreen: sombra e arraste pelas bordas já eram lacunas do L5.
- «Abrir com» (`ExplorerAppChooser`) escolhe o tema ao abrir, não reage a uma troca com a janela aberta (modal curto; o L8 já o tratava assim).
- Cópia/conflito/erro e o diálogo de consentimento de ícones não entram na varredura de pixels (precisam de uma operação real); seguem o tema pelo código já existente.
- Qt nativo (Portal/GTK) e o diálogo de arquivo do GTK não são tocados.
- Privacidade (arquivos recentes/frequentes + «Limpar») na aba Geral > Privacidade: sem chaves do w19-home, fica como está.

**Atualização (w19-int).** A lacuna «Privacidade (arquivos recentes/frequentes + Limpar)» foi fechada na integração: as caixas e o Limpar estão ligados ao `ExplorerHomeStore` (ver `integration-w19.md`). «Mostrar recomendações da conta» segue desabilitada.
