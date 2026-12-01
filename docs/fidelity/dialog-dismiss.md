# Clicar fora de um diálogo: quais fecham e por quê (w31-fd, seletor de aplicativo)

Autor: Grekto. Pedido do usuário: «quando abrir o diálogo pra selecionar aplicação padrão (ou qualquer outro diálogo que não abra janela autônoma),
clicar fora dele deve fechá-lo».
Código: `pcmanfm/explorerframeddialog.{h,cpp}` (`setCloseOnDeactivate`, `OutsideClickFilter`), `pcmanfm/explorerchooser.cpp` (`ExplorerChooser::choose`).
Testes: `tests/test_chooser_dismiss_xephyr.py` + `tests/dialogs/chooser_dismiss_probe.cpp` (CTest `chooser-dismiss-xephyr`, XTEST em Xephyr privado,
pula sem `DISPLAY`) e os slots `chooser*` / `choose*` de `tests/dialogs/tst_dialogs.cpp` (mouse real pela `QWindow`, DPR 1).

## 1. Causa raiz (medida)

O seletor era aberto com `QDialog::exec()`, isto é, **modal para a aplicação**. O Qt descarta o evento de mouse de uma janela bloqueada por um modal
**antes** de qualquer filtro de eventos, da ativação ou da própria janela (`QGuiApplicationPrivate::processMouseEvent`); como ela também não recebe o
foco, **nunca há `WindowDeactivate` nem `MouseButtonPress`**. A regra «fecha ao perder o foco» (`setCloseOnDeactivate`) só disparava quando outro
**aplicativo** tomava o foco. A hipótese do coordenador está certa para tudo o que é janela do próprio app e também vale para a barra de título do pai.

Evidência 1 (filtro-espião no `qApp` do probe, `CHD_SPY=1`, clique XTEST na janela dona com o seletor modal aberto): nenhum `MouseButtonPress`
(tipo 2) em nenhum widget; a única atividade é `WindowDeactivate`/`FocusIn` da abertura do seletor.

Evidência 2 (`tests/test_chooser_dismiss_xephyr.py`, Xephyr privado + metacity, ponteiro por XTEST; «antes» = commit 3ba98843, «depois» = este):

| clique | antes | depois |
|---|---|---|
| janela dona, botão esquerdo / direito / do meio | NÃO fecha | fecha |
| barra de título da janela dona | NÃO fecha | fecha |
| outra janela do próprio app | NÃO fecha | fecha |
| de Propriedades > Alterar...: na janela de Propriedades (esq. e dir.) | NÃO fecha | fecha |
| ... na barra de título de Propriedades | NÃO fecha | fecha |
| ... na janela avó (a que abriu Propriedades) | NÃO fecha | fecha |
| janela de OUTRO aplicativo | fecha (já) | fecha |
| janela do tipo DESKTOP (o que é a área de trabalho de um shell) | fecha (já: outro cliente X toma o foco) | fecha |
| raiz sem nenhuma janela de desktop (metacity puro) | não fecha | não fecha (limite, ver §5) |
| dentro do seletor (título, linha, botões direito/meio) | não fecha | não fecha |
| link «Escolha um aplicativo no seu PC» (abre o seletor de arquivos) | não fecha | não fecha; Esc fecha só o seletor de arquivos, depois só o seletor |
| Esc | fecha, nada escolhido | fecha, nada escolhido |

Antes: 12 falhas em 14 cenários; depois: 0 (os 2 que sobram na tabela de §5 viraram teste que documenta o limite).

## 2. Correção (a mais simples que se prova com XTEST)

1. `ExplorerChooser::choose()` deixou de usar `exec()`: mostra o seletor **sem modalidade** (`show()` + `QEventLoop` local que sai em `finished` e em
   `destroyed`), com os mesmos resultados e códigos (`Result{app, remembered, error}`; fechar sem escolher = `Choice::None` = `app` nulo). O seletor
   fica na pilha de heap atrás de um `QPointer`: o pai (Propriedades, uma janela principal) é dono dele e pode ser destruído enquanto está aberto
   (antes: o `ExplorerAppChooser dlg` da pilha seria destruído duas vezes).
2. Sem o bloqueio, o clique na janela de trás é entregue e **ativa** a janela de trás: `WindowDeactivate` do seletor fecha-o (regra que já existia).
   Para não depender do gerenciador de janelas e para que o clique que fecha **não aja** na janela de trás (um OK de Propriedades poderia destruir o
   chamador de `choose()` embaixo dele), `ExplorerFramedDialog` instala, enquanto visível e com `setCloseOnDeactivate(true)`, um filtro no `qApp`:
   um **botão pressionado** (ou duplo clique) em uma janela do app que o diálogo **não possui** (a cadeia de `parent` não passa por ele; sem popup
   ativo) fecha-o uma volta do laço depois (uma vez só) e **consome o clique**. A regra de perda de foco continua (outro aplicativo, Alt+Tab) e a
   exceção «uma janela própria tomou o foco: ainda em uso» foi preservada.
3. Alternativa descartada: manter o modal e ouvir o clique da janela bloqueada. Um filtro no `qApp` / `QWindow` nunca o vê (evidência 1);
   `QEvent::WindowBlocked` só avisa que a janela foi bloqueada; sobra um `QAbstractNativeEventFilter` com eventos XInput2 do xcb, específico da
   plataforma, sem teste offscreen e frágil. O não-modal vale em xcb, offscreen e Wayland.
4. Efeito colateral aceito: com o seletor aberto a janela de trás não está bloqueada (o teclado fica no seletor; qualquer clique nela o fecha e é consumido).
   Fechar a janela de trás por outros meios (barra de tarefas) destrói o seletor junto: `choose()` devolve «nada escolhido» (teste
   `chooseSurvivesItsParentBeingDestroyedWhileOpen`; o primeiro rascunho travava porque o laço só saía em `finished`).

## 3. Inventário e classificação

Critério. (A) flyout/seletor: painel sem barra de título ou sem dado a perder, cujo fechar é inofensivo e cujo resultado de fechar é «nada escolhido»:
**clique fora fecha**. (B) o resto: confirmações, erros, progresso, formulários com dados, Propriedades, editor de menu, Sobre, Preferências,
Abrir/Salvar: janela autônoma com barra de título e X (ou fechar por engano custa algo); **clique fora NÃO fecha** (o Windows também não fecha;
fechar uma confirmação de exclusão/sobrescrever, ou jogar fora um formulário, por um clique acidental é perigoso).

| Diálogo (arquivo) | Classe | Observação |
|---|---|---|
| `ExplorerAppChooser` (`explorerchooser.*`): Abrir com / Definir padrão | **A** | sem barra de título nem X; única exceção; **aplicado** |
| `CrumbFlyout` (lista de subpastas sob o chevron, `explorerbreadcrumb.*`) | A (já) | `Qt::Popup`: o Qt já fecha com clique fora; não é diálogo |
| `ExplorerHomeFilterPopup` (`explorerhomefilter.*`) | A (já) | `Qt::Popup`, idem |
| `ExplorerMessageBox` (confirmações, erros, avisos; `explorermessagebox.*`) e todos os `QMessageBox` de `launcher`, `explorermenuengine`, `explorerneterrors`, `application`, `mainwindow`, `explorerportalpage`, `explorericontheme` (consentimento do download) | B | decisão do usuário (excluir, sobrescrever, renomear com extensão, rede); alguns são modais por segurança |
| `ExplorerConflictDialog`, `ExplorerConflictListDialog` (conflito de cópia) | B | decisão com perda de dados |
| `ExplorerTransferDialog` (progresso copiar/mover/excluir), `AttrBox` («Aplicando atributos»), `QProgressDialog` do renomear em lote | B | progresso com cancelar; fechar não é a ação do clique |
| Propriedades (`explorerproperties.*`), «Permissões para...» e «Confirmar Alterações de Atributo» (`ExplorerFramedDialog` com faixa de título) | B | formulários; janela autônoma (Propriedades é não modal) |
| `ExplorerMenuEditor`, `ExplorerMenuImportDialog` e «Importação recusada» | B | editor com dados não salvos |
| `ExplorerAboutDialog` («Sobre») | B | janela com barra de título e X; sem dado, mas é janela de verdade |
| `PreferencesDialog`, `ExplorerFolderOptions` («Opções de Pasta»), `DesktopPreferencesDialog` (modo desktop morto) | B | formulários |
| `ConnectServerDialog`, `AutoRunDialog`, `BulkRenameDialog`, `DesktopEntryDialog`, `HiddenShortcutsDialog`, `DownloadDialog` (ícones do Windows) | B | formulários / progresso |
| `ExplorerFileDialog` (Abrir / Salvar / Pasta, também `--file-dialog`) | B | janela autônoma com barra de título e X |
| `NameBalloon` (balão do renomear), `DragOverlay`, `FilterBar` | — | não são diálogos (widgets embutidos / balões que o próprio editor controla) |

**Só o seletor** é classe (A) entre os diálogos; os dois `Qt::Popup` já fecham pelo Qt. `setCloseOnDeactivate` só é usado pelo seletor (e por um teste de
`tst_filedialog`), logo nenhum outro diálogo passou a fechar por clique fora.

## 4. Testes e mutações

- Xephyr (`chooser-dismiss-xephyr`, 15 cenários): ver a tabela de §1.
- QTest com mouse real (`QTest::mouseClick(QWindow*, ...)`: passa pela entrega do evento; os overloads de widget não servem): dono com os 3 botões, Propriedades e
  seu dono, margem/sombra, corpo (3 botões), menu popup, janela filha, fechado uma vez só com dois cliques, pai destruído, resultado de uma escolha real,
  perda de foco e janela filha ainda existentes.
- Ajuste justificado de testes existentes (nenhum relaxado): `driveModal` (tst_dialogs) e o poller de `tst_fdcallers` procuravam o seletor por
  `activeModalWidget()`; ele deixou de ser modal, então procuram também um `ExplorerAppChooser` visível (`dialogToDrive()` / `chooserOnScreen()`).
  `tst_explorer` já o procurava por `topLevelWidgets()`.
- Mutações (cada uma derruba testes, restauradas depois):
  - voltar ao modal (`ApplicationModal`): 2 slots do QTest e 9 cenários do Xephyr caem (os mesmos do «antes» da §1);
  - desligar o fechamento por clique fora (filtro não instalado): 3 slots do QTest caem;
  - fechar por clique dentro/margem (`owns()` falso): o slot da margem cai;
  - fechar quando a janela filha toma o foco (tirar a exceção da cadeia de janelas): 2 slots do QTest e o cenário do seletor de arquivos no Xephyr caem;
  - não consumir o clique (filtro devolve `false`): o slot que conta os cliques recebidos pela janela de trás cai.

## 5. Limites conhecidos

- **Raiz nua**: sob um gerenciador sem janela de desktop (metacity puro no Xephyr) o clique na área de trabalho não muda o foco nem chega ao app: o
  seletor não fecha. Com uma janela de tipo `DESKTOP` (a área de trabalho de um shell que tenha janela de fundo que aceite foco) o foco muda e ele fecha
  (testado com uma janela `_NET_WM_WINDOW_TYPE_DESKTOP`). Pegar o clique na raiz exigiria XInput2 bruto no xcb; não feito.
- O clique que fecha é consumido (decisão de segurança); um segundo clique age normalmente.
