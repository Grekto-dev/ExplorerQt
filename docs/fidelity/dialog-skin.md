# Moldura e controles Windows 11 para as janelas genéricas — `ExplorerDialogSkin` (Onda 8, lote L5)

> **Onda 19:** nenhum diálogo é mais «sempre claro» (Preferências, Conectar ao servidor e Criar lançador seguem o app, ao vivo); Opções de Pasta, Propriedades e os
> sub-diálogos também. As linhas «sempre claro» desta página são o estado de ANTES; o estado atual e o inventário completo estão em `dialog-theme-audit.md`.

Autor: Grekto. Código: `pcmanfm/explorerdialogskin.{h,cpp}` (filtro), `pcmanfm/explorerdialogchrome.{h,cpp}` (moldura, reaproveitada do L1).
Testes: `tests/dialogskin/` (`tst_dialogskin`, 12 entradas CTest: `dialogskin-dpr-{1,1.5,2}` e `dialogskin-textfit-dpr*-font*`).
Medidas do Windows: `.state/p8/w8-ref/M-E/RESUMO.md` (Bloco de Notas: Abrir / Salvar como / Confirmar Salvar como / aviso de salvar; winver; assistentes Mapear unidade de rede, Adicionar local de rede, Criar Atalho). Inventário: `docs/fidelity/dialogs-inventory.md` §3 e §6 (L5).
Convenção de status (a mesma de `message-boxes.md`): **MEDIDO** · **INFERIDO** · **NÃO MEDIDO**.

## 1. O que faz

Um filtro de aplicação opt-in (o mesmo caminho do `ExplorerMessageBoxFilter` do L1) que, ao **polir** um `QDialog`:

1. troca a moldura do gerenciador de janelas pela do Windows 11 (`ExplorerDialogChrome`, modo `Dialog`, legenda `CloseOnly`: cantos de raio 8, borda de 1 px, faixa de título de 30 px com o título e só o X, sombra de 24 px quando há compositor, máscara arredondada sem compositor). A moldura é desenhada por um **widget filho** (`explorerDialogUnderlay`) abaixado sob o conteúdo: nenhum `paintEvent` do diálogo (nem de subclasses) é tocado;
2. põe o layout do próprio diálogo dentro da moldura (`setContentsMargins`), mantém o diálogo **redimensionável quando era** (arrasto pelas bordas via `startSystemResize`, cursores de redimensionar, zona de 6 px fora / 5 px dentro da borda) e **fixo quando era fixo** (o tamanho fixo cresce o que a moldura ocupa);
3. desenha a faixa de botões do Windows (`#F0F0F0` sob uma linha, igual ao corpo no escuro) sob o `QDialogButtonBox` que estiver na base;
4. declara uma **paleta explícita e uma folha de estilo dos controles na PRÓPRIA folha do diálogo** (botões, campos, caixas combinadas, spin, listas/árvores/tabelas e cabeçalhos, abas, grupos, caixas de seleção e botões de opção com marca desenhada em SVG, barras de rolagem finas, barra de progresso, menus e dicas dentro do diálogo). **A lição do L1:** a folha da janela principal (`explorerStyleSheet`) tem `QWidget { color: ... }` (quase branco no tema escuro) e desce para todo diálogo filho, vencendo a `palette`; a folha do próprio widget vence a herdada, por isso toda cor é declarada ali (inclusive `QMenu`/`QToolTip`, que herdam o mesmo cascata);
5. não muda nada do chamador: modalidade, dono (`parent`), ordem de Tab, foco inicial, Esc / Alt+F4 / X e códigos de retorno são do diálogo.

Ligação: **uma linha** em `Application::Application` (`ExplorerDialogSkin::install(this)`, ao lado do `ExplorerMessageBoxFilter::install`). `EXPLORER_DIALOG_SKIN=0` desliga (`=1` força); `ExplorerDialogSkin::setEnabled()` é ignorado enquanto a variável existir. Diagnóstico: `EXPLORER_DIALOG_CHROME=plain|mask|translucent`, `EXPLORER_DIALOG_SHADOW=0|1` (os mesmos nomes do motor, com o prefixo `EXPLORER_DIALOG`).

## 2. Janelas vestidas e não vestidas

| janela | classe / origem | vestida? | tema | observação |
|---|---|---|---|---|
| Sobre | `ExplorerFramedDialog` (`ExplorerAboutDialog`, `MainWindow::on_actionAbout_triggered`) | sim | segue o app | o winver é claro mesmo no escuro (MEDIDO), mas um link em texto rico lê a cor da paleta **do aplicativo** (`QTextHtmlParser`): um diálogo claro num app escuro ficaria ilegível (1,8:1, pego pelo teste). Decisão: segue o app. Tamanho do winver (460×423, logotipo) **não reproduzido** |
| Preferências | `PCManFM::PreferencesDialog` | sim | ~~sempre claro~~ **segue o app (w19)** | era: espelhava Opções de Pasta (clássica, clara mesmo no escuro) |
| Conectar ao servidor | `PCManFM::ConnectServerDialog` | sim | ~~sempre claro~~ **segue o app (w19)** | equivalente do assistente «Mapear Unidade de Rede» (claro nos dois temas, MEDIDO). O assistente (cabeçalho azul `#003399`, páginas, Concluir) **não** é reproduzido: o app tem uma tela só |
| Criar lançador | `PCManFM::DesktopEntryDialog` | sim | ~~sempre claro~~ **segue o app (w19)** | equivalente de «Criar Atalho» (MEDIDO claro); sem assistente |
| Renomear em lote | `PCManFM::BulkRenameDialog` | sim | segue o app | sem equivalente no Windows |
| QProgressDialog (Renomeando arquivos…) | `bulkrename.cpp` ×3 | sim | segue o app | posiciona rótulo/barra/botão à mão contra o retângulo inteiro: um reajuste na fila (`relayoutProgress`) os recoloca dentro da moldura e acompanha `setLabelText`/redimensionar. Sem título, a faixa mostra o nome do aplicativo |
| Atalhos ocultos | `HiddenShortcutsDialog` (`shortcuts.ui`) | sim | segue o app | |
| Editar favoritos / Pesquisar arquivos | `Fm::EditBookmarksDialog`, `Fm::FileSearchDialog` (libfm) | sim (qualquer `QDialog`) | segue o app | sem equivalente no Windows |
| Abrir / Salvar como / Selecionar pasta | `QFileDialog` | sim, **se o app usa o de widgets** | segue o app (escuro MEDIDO) | tamanho 706×473, botões 86×24, lista `#191919` / cabeçalho `#333333` / rodapé `#383838` no escuro (M-E). O arquivo nativo do Portal/GTK **não** é tocado (§4) |
| Selecionar cor / fonte | `QColorDialog`, `QFontDialog` | sim, se de widgets | segue o app | o Bloco de Notas 11 não tem diálogo de fonte (expansor em Configurações): sem referência |
| QInputDialog | Qt / libfm | sim | segue o app | |
| QMessageBox | — | **não** (L1 já veste) | — | `notDressedReason`: «a QMessageBox» |
| transferência, conflito, comparar, erro | `ExplorerTransferDialog`, `ExplorerConflictDialog`… | **não** (moldura própria) | — | `FramelessWindowHint` já no construtor |
| Propriedades, editor de menu | `ExplorerProperties`, `ExplorerMenuEditor` | **não** (moldura própria) | segue o app (w19) | idem. Os sub-diálogos «Abrir com» e «Permissões» têm a moldura do lote **L8**. **Opções de Pasta** (w19) deixou de ter moldura própria: é vestida por esta skin |
| Aviso de salvar 318×187 do Bloco de Notas | — | n/a | — | o app não tem editor nem esse aviso (MEDIDO, sem chamador) |
| «Confirmar Salvar como» | `QMessageBox` interno do `QFileDialog` | já vestido pelo L1 | — | texto do Qt «já existe / Deseja substituí-lo?» (catálogo do Qt) coincide com o do Windows; o **título** é o do diálogo («Salvar como»), não «Confirmar Salvar como», e o Esc segue a política do app (Esc = Não), não a medida (Esc não fecha): lacuna |

Fora do alcance (`notDressedReason`): `QMessageBox`; janela já frameless; `WA_DontShowOnScreen` (o `QFileDialog` mostrado pela plataforma); `QFileDialog`/`QColorDialog`/`QFontDialog` que a plataforma mostraria nativamente (§4); janela que não é `Qt::Dialog` (popup, ferramenta); `QDialog` sem layout (exceto `QProgressDialog`); propriedade `explorerNativeDialog`.

## 3. Segurança e usabilidade

- **Fechar**: o X (alvo 32×30), Esc e Alt+F4 fecham como antes (Esc e o pedido do gerenciador são do `QDialog`; o X chama `close()`, que passa por `closeEvent`/`reject`). Teste `escapeAltF4AndTheXCloseEveryDressedDialog` percorre os 15 diálogos do teste, incluindo Alt+F4 espontâneo (`QWindow::close()`).
- **Foco e Tab**: nenhum widget focável é acrescentado (o X e a camada não têm foco). Teste `tabOrderAndInitialFocusAreTheOriginals`: cadeia de 15 passos idêntica à do diálogo sem o filtro, em 14 diálogos.
- **Modalidade e dono** preservados (`setWindowFlags` mantém `parent` e a modalidade; teste confere `activeModalWidget`, `transientParent`, `exec()` e os códigos).
- **Redimensionável**: o que era redimensionável continua; o que era `setFixedSize` continua fixo (mais a moldura); o `QSizeGrip` (que cairia na margem de sombra) é desligado: as bordas redimensionam.
- **Arquivo nativo**: `platformMayShowNatively` reproduz o `canBeNativeDialog()` do Qt (classe exata, sem `DontUseNativeDialog`, sem `AA_DontUseNativeDialogs`, `QPlatformTheme::usePlatformNativeDialog`). O `QFileDialog` já vem **polido do construtor**, então a decisão não pode esperar o `show`. Sem tema nativo (offscreen, xcb puro) o diálogo de widgets é o que o usuário vê e é vestido. **Não verificado com Portal/GTK real** (sem sessão gráfica permitida): só o ramo de decisão e o `WA_DontShowOnScreen`.
- **Janela nativa**: como no L1, a janela criada sem `WA_TranslucentBackground` guarda o visual de 24 bits: o atributo entra antes das flags e a janela ainda oculta é destruída para o `show()` recriá-la em ARGB.
- **Coluna de datas do `QFileDialog`**: a lista de detalhes do Qt elide a data («26 Nov …1:00:49»; defeito do próprio Qt, também sem o filtro, pego pelo audit de ajuste de texto). O filtro alarga as colunas ao conteúdo e a coluna Nome cede antes de aparecer barra de rolagem.

## 4. Medidas M-E aplicadas × não aplicadas

| item | valor | status | no código |
|---|---|---|---|
| Abrir / Salvar como: quadro | 706×473 | MEDIDO | `Skin::dress` (só `QFileDialog`) |
| botões Abrir/Salvar/Cancelar | 86×24 | MEDIDO | `min-width/max-width:60px` (+ padding e borda = 86), altura = texto + padding 3 px + borda (24 a 100 %) |
| dark: lista / cabeçalho / campos+rodapé | `#191919` / `#333333` / `#383838` | MEDIDO | folha extra do `QFileDialog` |
| light: lista / rodapé | `#FFFFFF` / `#F0F0F0` (campos `#F9F9F9`) | MEDIDO | corpo e rodapé do tema; a faixa de campos `#F9F9F9` fica `#F0F0F0` (uma faixa só): INFERIDO |
| barra de endereço, barra de comandos (Organizar / Nova pasta), painel de navegação do Windows | — | **NÃO reproduzido** | o `QFileDialog` do Qt tem «Procurar em»/barra de ferramentas/lateral próprias |
| botões comuns (demais diálogos) | 75×23, vão 8–9 | MEDIDO (M-A, `Win32`) | `QDialogButtonBox QPushButton { min-width:49px }` (a `min-width` do QSS é a caixa de CONTEÚDO: 49 + 2×12 de padding + 2 de borda = 75); altura = texto + padding 2 px + borda (23 a 100 %; sem `min-height`, que vira o mínimo real do widget e espreme o texto a 150 %) |
| botão padrão | borda `#0078D4` (escuro: branco) | MEDIDO (M-A/M-B) | `QPushButton:default`; o retângulo pontilhado de foco **não** é desenhado (QSS não tem) |
| corpo / faixa de título / borda / raio | tokens do `ExplorerDialogTheme` | MEDIDO (claro) / neutros INFERIDOS (faixa `#F3F3F3`/`#202020`, como no L1) | `ExplorerDialogChrome` |
| campos de texto (borda `#7A7A7A`, foco `#0078D4`; escuro `#9B9B9B`/`#60CDFF`, fundo `#1F1F1F`) | — | INFERIDO (controles clássicos do Windows 11) | `sheetOf()` |
| seleção de listas (`#CCE8FF`/preto; escuro `#1B5E96`/branco), abas, grupos, barra de progresso, barras de rolagem | — | INFERIDO | `sheetOf()` |
| hover / pressionado / desabilitado | — | INFERIDO (como o L1) | |
| fonte | a do aplicativo (Selawik 9 pt) | — | não alterada |
| assistentes (cabeçalho azul, rodapé `#F0F0F0` com Avançar/Concluir 80×21, ícone no título), «Adicionar local de rede», «Procurar Pasta» | M-E §5 | MEDIDO, **não reproduzido** | o app não tem assistentes; as janelas equivalentes só recebem moldura clara e botões |
| aviso de salvar 318×187 (ContentDialog XAML: raio 8, botões 91/89/80, acento `#0067C0`/`#4CC2FF`) | M-E §3 | MEDIDO, **sem chamador** | — |
| winver 460×423 | M-E §4 | MEDIDO, **não reproduzido** | o «Sobre» do app tem conteúdo e abas próprios |

## 5. Preferências × Opções de Pasta (só avaliação)

Opções de Pasta (`ExplorerFolderOptions`, 3 abas Geral / Modo de Exibição / Pesquisar) é o equivalente medido do Windows; **Preferências** (`PreferencesDialog`, herdada do upstream, 6 páginas: Comportamento / Exibição / Interface do usuário / Miniaturas / Volume / Avançado) é alcançada por: a ação «Preferências» (`MainWindow::on_actionPreferences_triggered`, menu legado da barra de menus oculta), a linha de comando `--show-pref[=página]` e o aviso «emulador de terminal não definido» (abre na página Avançado). Sobreposição de chaves: `PreferencesDialog::syncFolderOptions` existe justamente porque as **duas janelas editam as mesmas chaves** (a Opções de Pasta o chama ao aplicar, `explorerfolderoptions.cpp:612`), e as duas gravam `Settings`. Páginas que **não foram comparadas chave a chave** com a Opções de Pasta (não verificado aqui): Miniaturas, Volume e Avançado parecem não ter equivalente lá; Comportamento e Exibição se sobrepõem em parte (cliques, confirmar exclusão, ocultos). **Recomendação** (não implementada: o pedido era só documentar): manter Preferências enquanto essas três páginas não migrarem; depois remover o que Comportamento/Exibição duplicam e deixar a janela como «Mais opções»; enquanto isso ela ganha só a moldura e os controles (clara, como a Opções de Pasta).

## 6. Verificação

`tst_dialogskin` (20 casos): moldura em `QDialog` genérico (cantos, faixa, corpo, borda por pixel) e em 14 diálogos reais (Sobre, Preferências, Conectar, Renomear em lote, lançador, Atalhos, Editar favoritos e Pesquisar arquivos do libfm, QInputDialog, QColorDialog, QFontDialog, QFileDialog abrir/salvar, QProgressDialog); Esc / Alt+F4 / X; ordem de Tab e foco inicial iguais ao original; modal e dono; **legibilidade medida em pixels (≥ 4,5:1 texto, ≥ 3:1 o X) em app claro e escuro COM a folha real do app (`explorerStyleSheet`) num dono, e sem dono**; diálogos «sempre claros» num app escuro; troca de paleta com o diálogo aberto; faixa de botões `#F0F0F0`, botão ≥ 75×21, borda do padrão; redimensionável × fixo, zona de arrasto e cursores, margem de sombra; `QProgressDialog` dentro da moldura; diálogo nativo e recusas (`QMessageBox`, frameless, `explorerNativeDialog`, sem layout); interruptor (`setEnabled(false)`, `EXPLORER_DIALOG_SKIN=0|1`); ajuste de texto (`TextFit::Audit`, DPR 1/1,5/2 × fonte 100/120/150 %); borda de 1 px do dispositivo a 1/1,5/2.
**RED:** com `EXPLORER_DIALOG_SKIN=0` (o diálogo original) 14 dos 19 casos então existentes falhavam (o 20º, do `QFileDialog`, veio depois); com o filtro, 20/20 em DPR 1, 1,5 e 2. Os testes foram escritos junto da implementação e o RED medido contra o filtro desligado (não houve uma rodada anterior à implementação).
Capturas offscreen claro/escuro de cada janela: `DIALOGSKIN_SHOTS=<dir>` (fora do Git); vistas a olho.

## 7. Lacunas declaradas

- Sem Portal/GTK/compositor real: o ramo nativo foi verificado só pela lógica; a sombra e o arrasto pelas bordas (`startSystemResize`) não foram exercitados em X11 (o L1 tem `msgbox-x11-*` em Xephyr privado; **não** há equivalente aqui, o offscreen não tem gerenciador de janelas).
- Foco pontilhado do botão padrão do Windows não reproduzido; anel de foco = borda de acento.
- Os assistentes do Windows (cabeçalho azul, páginas) não existem no app; as janelas equivalentes só têm a moldura e a cor clara.
- «Confirmar Salvar como»: título e Esc divergem do medido (§2).
- Ícones dos botões da barra do `QFileDialog` são os do estilo Qt (visíveis nos dois temas, mas não os do Windows).
- Preferências × Opções de Pasta: só documentado.
