# Lotes L8 e L9 — sub-diálogos de Propriedades, seletor «Abrir com», atributos e editor de menu

Autor: Grekto. Código: `pcmanfm/explorerframeddialog.{h,cpp}` (moldura), `pcmanfm/explorerchooser.{h,cpp}` (seletor), `pcmanfm/explorerproperties.cpp`
(só os sub-diálogos: «Permissões para…», «Confirmar Alterações de Atributo», «Alterar…»), `pcmanfm/launcher.{h,cpp}` (ponto de chamada),
`pcmanfm/explorermenueditor.{h,cpp}` (janelas de importação). Testes: `tests/dialogs/` (`tst_dialogs`, CTest `dialogs-dpr-{1,1.5,2}` e
`dialogs-textfit-dpr*-font*`; opcional `dialogs-x11-{none,compositor}` em Xephyr PRIVADO, `-DEXPLORER_X11_TESTS=ON`).
Medidas da VM (Windows 11 pt-BR, 100 %, DPI 96) em `.state/p8/w8-ref/M-G/` (RESUMO.md): **MEDIDO** = capturado ali; **INFERIDO** = derivado/escolha de projeto.

## 1. L8-a — o defeito: sub-diálogos sem moldura

Os dois sub-diálogos (`Qt::Dialog | Qt::FramelessWindowHint` sem nada desenhado) não tinham título, borda, sombra nem como mover a janela.
`ExplorerFramedDialog` é o `ExplorerDialogChrome` das caixas de mensagem/transferência dentro de um `QDialog` pronto: cantos de 8 px, borda de 1 px,
margem de sombra de 24 px com compositor (máscara opaca sem), faixa de título de 30 px com título e **X** (`Caption::CloseOnly`), arraste pela
faixa (gerenciador de janelas; sem ele, arraste manual — vale para um X nu e para a plataforma offscreen), `Esc`/X/pedido de fechar do gerenciador
(Alt+F4) = `reject()`, foco inicial no conteúdo, centrada sobre a janela dona. `client()` + `setClientSize()`/`fitToLayout()` recebem o conteúdo.

| item | valor | status |
|---|---|---|
| «Permissões para <nome>» (título) | nome do arquivo/da pasta | MEDIDO (M-G §3) |
| corpo do diálogo Win32 | `#F0F0F0` até a borda, igual no claro e no escuro (o diálogo NÃO escurece) | MEDIDO (M-G §3/§4) |
| borda | 1 px `#ADADAD` (a VM mede `#B2B2B2` topo / `#ADADAD` lateral) | MEDIDO |
| faixa de título | `#F3F3F3` neutro (a VM tem o Mica tingido pelo papel de parede, `#F9F0F1`) | INFERIDO |
| conteúdo de «Permissões…» | bits dono/grupo/outros do sistema de arquivos (não há ACL do Windows) — só moldura e título seguem o Windows | decisão de projeto |

O diálogo-pai (Propriedades) é claro mesmo no tema escuro (decisão documentada em `properties-reference.md`); os sub-diálogos clássicos ficam claros
também (`classicTheme()` + `classicPalette()`: a palette NÃO se propaga a uma janela filha, a folha de estilo sim).

## 2. L8-b — o seletor «Abrir com»

**Decisão sobre o libfm (sem tocar no overlay nem nos 3 patches).** `Fm::FileLauncher::chooseApp()` é `virtual` e o `Launcher` do app já o sobrescrevia:
o seletor entra ali (duplo clique em arquivo sem aplicativo associado). A entrada «Outros aplicativos…» do `Fm::FileMenu` abre o `AppChooserDialog` dentro
de um slot **privado** (`onOpenWithTriggered`): o app já interceptava a *ação* (`menu->openWithAction()`, `Launcher::guardFileMenu`, chamado pela janela e
pela vista); agora a intercepta sempre (antes só sem o auxiliar `menu-cached`) e abre o seletor próprio. Propriedades > Alterar… chama o seletor direto.
Sobra do libfm: o «Personalizar» do `Fm::AppChooserComboBox` da janela de propriedades do libfm (`Fm::FilePropsDialog`), que o app não alcança
(guardado desde a D-02). **Lacuna declarada:** o seletor não substitui esse ponto.

O seletor lista só por GIO (`g_app_info_get_all_for_type`, `g_app_info_get_all`); o libmenu-cache (que abortava sem `menu-cached`) não entra mais.
Saem `Launcher::showNoAppMessage` (a caixa em inglês «No application associated») e `pickApplicationWithoutMenuCache`.

| elemento | valor | status |
|---|---|---|
| janela | 448×371 (2 linhas + 2 links), sem barra de título, sem X, cantos ≈8 px, sombra, centrada sobre o dono | MEDIDO |
| título | «Selecione um aplicativo para abrir este .zzz arquivo» / «Selecione um aplicativo padrão para arquivos .zzz» (em Propriedades) | MEDIDO |
| rodapé | 59 px; botões 195×32 em x=26 e x=229, y=325: «Sempre» e «Só uma vez» (**desabilitados** até escolher uma linha); em Propriedades só «Definir padrão» à direita | MEDIDO |
| lista | linhas 422×52, ícone 32 px em x+14, nome em x+56; linha escolhida com placa + barra de acento 3×16 | MEDIDO |
| cores | corpo `#323232`/`#FDFDFD`; rodapé `#2B2B2B`/`#FCFCFC`; borda `#3B3B3B`/`#AEAEAE`; placa `#3B3B3B`/`#F7F7F7`; barra `#4CC2FF`/`#0067C0`; link `#99EBFF`/`#003E92`; botão `#373737`/`#3F3F3F` e `#FEFEFE`/`#EDEDED` | MEDIDO |
| **Esc** fecha sem abrir nada; **perder o foco fecha** (qualquer operação de fundo a dispensa) | `setCloseOnDeactivate`; uma janela filha dele (caixa de erro, seletor de arquivo) não conta como perda | MEDIDO (comportamento) |
| botão «Sempre» habilitado | fundo de acento (`#4CC2FF` texto preto / `#0067C0` texto branco) | INFERIDO (a VM só mostra desabilitado) |
| hover/pressionado, foco por teclado, duplo clique/Enter na linha = «Só uma vez» | — | INFERIDO |
| mais de 2 aplicativos | a janela cresce 52 px por linha até 5 linhas visíveis, depois rola | INFERIDO (M-G §5: não medido) |
| links | «Mostrar mais aplicativos» (lista todos os instalados) no lugar de «Procurar aplicativos na Microsoft Store»; «Escolha um aplicativo no seu PC» (executável) | substituição declarada (não há Store) |
| texto «Sempre usar este aplicativo para abrir arquivos .ext» | **não usado**: a VM mede os botões «Sempre»/«Só uma vez» sem caixa de seleção | a medida vence o pedido |
| arraste | o Windows não tem barra nem arrasto; aqui o corpo (fora de controles) arrasta a janela | desvio declarado |

«Sempre» grava `g_app_info_set_as_default_for_type` (e abre); «Só uma vez» **não** muda nenhuma associação (o `AppChooserDialog` do libfm gravava
`set_as_last_used_for_type`).

## 3. L8-c — «Confirmar Alterações de Atributo»

Diálogo Win32 (claro nos dois temas), 388×247 medido (largura/altura crescem quando a fonte do app é mais larga que a Segoe UI: a largura de 388 só vale
quando «Aplicar as alterações a esta pasta, subpastas e arquivos» cabe). Textos exatos de M-G §4; as linhas «definir como somente leitura» / «remover definição
somente leitura» dependem do atributo (por isso `Prompts::recursiveChoice` recebe `bool makeReadOnly`). Rádio padrão = «…a esta pasta, subpastas e arquivos»
(MEDIDO); **OK** é o botão padrão e tem o foco; Esc/X/Cancelar devolvem 0 e nada é alterado.

Desvios declarados: (1) o Windows **desabilita** «apenas a esta pasta» quando a pasta tem conteúdo; aqui ela fica habilitada, pois mudar só a pasta (chmod) é uma
operação válida no sistema de arquivos. (2) No Windows **Cancelar fecha também as Propriedades**; aqui fecha só a confirmação e as Propriedades continuam abertas
(nada foi aplicado: mais seguro).

Atualização w17a (M8): a escolha «…subpastas e arquivos» já não roda na thread da GUI: trabalhador cancelável com caixa de progresso e relatório, sem seguir links
simbólicos nem atravessar pontos de montagem — ver `docs/fidelity/properties-attributes-job.md`.

## 4. L9 — família do editor de menu de contexto

* As caixas do editor (restaurar padrão, exportar, conflito do arquivo) são `QMessageBox`: já são vestidas pelo motor L1 (`ExplorerMessageBoxFilter`, perfil
  Win32 = claras também no tema escuro, MEDIDO em M-A). O teste `menuEditorBoxesAreDressedAndLegible` prova que as três são vestidas e legíveis (>= 4,5:1 em pixels)
  com a folha de estilo do editor em cascata.
* «Importar menu de contexto» (`ExplorerMenuImportDialog`) e «Importação recusada» passam a `ExplorerFramedDialog`: título, X, arraste, sombra, cantos; o corpo é o
  fundo do editor (`#202020`/`#F3F3F3`) e herdam a folha de estilo do editor (cores de texto declaradas ali). Largura 780 (620 a recusa), altura pelo layout, limitada a 90 %
  da tela (as listas encolhem até a altura mínima).
* **Segurança intacta** (testada: `importReviewWindowIsFramedAndKeepsItsSecurityRules`): o painel mostra **cada comando por inteiro** (inclusive um argumento de 900+
  caracteres), `[SHELL]`/`[LINHA LONGA]`/`[NÃO ASCII]` na lista, «Entendo que estes comandos…» desabilita «Importar» até ser marcado, «Cancelar» é o padrão, Esc/X/Alt+F4
  cancelam sem alterar nada, e **nenhum comando é executado** (um comando que criaria um arquivo marcador não o cria, nem depois de importar).
* Sem equivalente no Windows: tudo INFERIDO (cores do editor + moldura do motor L1).

## 5. Verificação

`tst_dialogs` (28 entradas com as de dados, DPR 1/1,5/2): moldura/arraste/fechar/foco; Permissões, Alterar… e a confirmação **abertas pela janela de Propriedades real**; medidas do
seletor (448×371, botões, linhas, cores por pixel, barra de acento); teclado, Esc, duplo clique, perda de foco, «Sempre» × «Só uma vez» contra o GIO real;
legibilidade (>= 4,5:1) em pixels nos dois temas com a folha `explorerStyleSheet` real no dono; `textFitMatrix` (auditor `tests/textfit`) em DPR × fonte 100/120/150 %.
RED (rodado antes de entregar, com `explorerproperties.*`/`launcher.*` da base): `permissionsSubdialogIsFramed`, `permissionsSubdialogMovesAndClosesEveryWay`,
`alterarOpensTheWindows11Chooser` e `attributesDialogHasTheMeasuredTextsAndFrame` falham («sub-dialog is a QDialog, not an ExplorerFramedDialog…»).
Testes existentes ajustados porque o comportamento antigo saiu: `tst_explorer` (a caixa «No application associated» → o seletor abre e Esc não escolhe nada; «Outros
aplicativos» abre o seletor do app), `tst_i18n` (sem `showNoAppMessage`), `tst_explorerproperties`/`tst_textfit` (assinatura de `recursiveChoice`).
X11 (Xephyr privado, metacity sem compositor e muffin com): 32 bits + `_GTK_FRAME_EXTENTS` 24 px sob compositor, 24 bits opaco sem; transitório do dono; sem moldura do
gerenciador; arraste (faixa / corpo do seletor), Esc, X, Alt+F4, e o seletor fecha quando outra aplicação recebe o foco.

## 6. Diferenças reais que restam (a olho) e lacunas

1. **Fonte**: Selawik (e Noto Sans no Xephyr), não Segoe UI: texto 7–10 % mais largo; o título do seletor quebra «…abrir este / .zzz arquivo» (a VM: «…este .zzz / arquivo») e,
   com a fonte da VM de 14 pt, a janela cresceria até 6 px (o corpo usa 18 px para manter 371).
2. Faixa de título dos diálogos Win32: neutra `#F3F3F3` (a VM é Mica tingido).
3. Ícones do seletor: os do tema do sistema (a VM mostra ícones do Windows).
4. O «Personalizar» do `Fm::AppChooserComboBox` (propriedades do libfm) continua o do libfm (guardado, inalcançável pelo app).
5. «Aplicar»/«OK» recursivo em pastas: o app não desabilita a opção «apenas esta pasta» nem fecha as Propriedades no Cancelar (ver §3).
6. Hover/pressionado dos botões do seletor, animação de abertura (fade ≈ 0,3 s) e o seletor por tipo (.txt com mais aplicativos): NÃO medidos (M-G §5).

## Onda 13 — «Sempre» / «Definir padrão» e o tipo real (revisão M6)

O seletor grava o TIPO MIME inteiro do primeiro arquivo (`g_app_info_set_as_default_for_type`; o `mimeapps.list` não tem glob). Para um tipo genérico
(`application/octet-stream`, `inode/*`) isso mudaria o aplicativo de TODOS os arquivos desconhecidos: `ExplorerChooser::choose` não grava nesses casos, o botão
(«Sempre» ou «Definir padrão») fica desativado com a razão na dica (`setAssociationNote(tip, locked=true)`), Enter/duplo clique não o contornam e só
«Só uma vez» abre. Para um tipo específico o título de «Definir padrão» diz «arquivos do tipo <descrição do tipo>» (não «arquivos .txt») e «Sempre» ganha a dica
«Vale para todos os arquivos do tipo <descrição>». Lacuna: em «Propriedades > Alterar…» de um arquivo de tipo genérico o único botão fica desativado (não há como
associar uma extensão sem criar um tipo MIME próprio).
