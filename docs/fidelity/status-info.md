# Barra de status: itens e espaço livre centralizados (fase 8, onda 5, item B)

Pedido do usuário (2026-11-25): «nas opções gerais, criar uma configuração checkbox para mostrar na barra inferior (texto horizontalmente centralizado na janela)
o número de itens e espaço livre naquela unidade».

Implementação: `pcmanfm/statusbar.{h,cpp}` (`setCenteredInfo`, `setFreeSpace`, `updateCenter`), `pcmanfm/explorerfreespace.{h,cpp}` (consulta em thread),
`pcmanfm/explorerstyle_nav.cpp` (`explorerStatusCenteredText`), `pcmanfm/explorerfolderoptions.cpp` (a caixa), `pcmanfm/settings.{h,cpp}`
(`Behavior/CenteredStatusInfo`, padrão **desligado**), `pcmanfm/mainwindow.cpp` (ligação). Testes: `tests/statusinfo/tst_statusinfo.cpp` (CTest `statusinfo-dpr{1,15,2}`),
`tests/options/tst_explorerfolderoptions.cpp` (`centeredStatusInfoCheckbox…`).

## A opção
Opções de Pasta › Geral › **«Mostrar o número de itens e o espaço livre na barra de status»**. Desligada (padrão) a barra é exatamente a de antes (texto à esquerda).
Ligada, os dois textos da esquerda dão lugar a **uma linha só**, centralizada no meio da **janela inteira** (o centro da barra de status, que tem a largura da janela;
não o centro do espaço que sobra entre os outros itens). Vale ao vivo em todas as janelas (Aplicar/OK) e é gravada no perfil.

## Texto (pt-BR, mesmo formatador de tamanho `ExplorerDetails::formatSize`)
| Situação | Texto |
|---|---|
| sem seleção | `9 itens, 52,5 GB livres` · `1 item, 52,5 GB livres` · `0 itens, 52,5 GB livres` |
| com seleção | `2 itens selecionados (1,20 MB), 52,5 GB livres` · `1 item selecionado (90,0 KB), …` (a seleção substitui a contagem total; o tamanho vai entre parênteses) |
| seleção só de pastas (sem tamanho) | `3 itens selecionados, 52,5 GB livres` |
| unidade sem capacidade / pasta virtual | só a contagem: `9 itens` (o espaço é omitido, nunca «0 bytes livres» inventado) |

O tamanho do item selecionado continua o de hoje (`explorerFormatSize`); o espaço livre usa `ExplorerDetails::formatSize` (3 algarismos significativos truncados,
vírgula decimal, KB/MB/GB de 1024).

## Espaço livre
- **Nunca na thread da interface**: `ExplorerFreeSpace` consulta numa **thread por consulta** (`QStorageInfo` para caminhos locais, GIO
  `g_file_query_filesystem_info` com vigia de 5 s para os demais). Cada resposta leva uma **geração**: a resposta lenta da pasta anterior é descartada.
  Uma montagem travada (NFS/FUSE sem resposta) não segura mais as janelas (antes: um pool de 1 thread sem prazo): a consulta tem **prazo de 5 s** (também no ramo local; passado o prazo
  a janela deixa de mostrar o espaço daquela unidade), a thread presa termina sozinha quando o sistema devolver, **nada novo é enfileirado enquanto há uma consulta em andamento para o
  mesmo caminho** (no máximo uma nova ao voltar) e há no máximo 8 threads em voo no processo. A consulta e o seu vigia de 5 s (consulta remota por GIO) usam `pthread_create` com `PTHREAD_CREATE_DETACHED`, nunca `std::thread` (a biblioteca não tem exceções: a falha de `std::thread` abortaria o aplicativo justamente com o limite de processos esgotado). Se o vigia não puder ser criado, a consulta remota **não** é feita sem vigia e o lugar responde «sem capacidade» com um aviso (`theRemoteQueryWithoutAWatchdogThreadAnswersNoCapacityInsteadOfAborting`, que também confere que nenhum vigia fica para trás). Se a thread de consulta falhar (limite de processos do usuário, memória), o espaço da consulta é devolvido (o caminho não fica «em andamento» e o contador não vaza) e vai um aviso; ao chegar às 8 threads em voo também vai **um** aviso por episódio (as janelas ficam sem espaço livre até uma voltar). Testes: `aThreadThatCannotBeStartedGivesItsSlotBack` (limite `RLIMIT_NPROC`), `reachingTheWorkerLimitIsReported`. Testes: `aHungDriveDoesNotLeaveOtherWindowsWithoutFreeSpace`,
  `aHungQueryIsGivenUpOnAndNeverQueuedTwiceForTheSamePath`.
- **Janela oculta ou minimizada: nenhuma consulta** (`MainWindow::syncFreeSpaceActivity`: ativo só com a opção ligada e a janela visível); ao reaparecer a resposta volta.
  Teste `aHiddenWindowAsksNothing`.
- Atualiza **ao mudar de pasta/unidade** (debounce de 150 ms desde a última mudança: uma série rápida gera uma consulta só), quando o conteúdo da pasta muda
  (coalescido, no mínimo 2 s entre consultas) e **periodicamente** a cada 15 s enquanto a opção está ligada. Desligada: nenhum timer, nenhuma consulta.
- Ao mudar de pasta o valor da pasta anterior some até a nova resposta chegar (não se mostra o espaço de outra unidade).
- **Sem capacidade** (`bytesTotal() ≤ 0`, p.ex. `/proc`): omitido. **Pastas virtuais** (Este Computador, Lixeira, busca, recentes, rede…): nunca consultadas.

## Layout
O rótulo central é filho livre da barra (o layout de `QStatusBar` não centra no todo), com a mesma elevação de 1 px dos textos da esquerda. Largura máxima =
o dobro da menor folga entre o centro e a margem esquerda/a **reserva real** dos botões de modo à direita (da posição do espaço reservado até a borda da barra, não só a largura dos botões: uma margem direita entra na conta): **nunca sobrepõe os botões**. Além disso o texto é elidido **no meio**,
a dica (tooltip) traz o texto completo e a propriedade `textFitFullText` o declara para a auditoria `tests/textfit`. A largura do rótulo tem a paridade da barra,
para o mesmo número de pixels de cada lado.

## Testes de pixel
`StatusInfoTest::centredOnTheWholeWindow`: janela de 700/1104/1600 px × claro/escuro × DPR 1/1,5/2: o centro da tinta do texto na captura real da janela difere do
centro da janela ≤ 1,5 px lógico (bearing do primeiro/último glifo), a barra está centrada na janela, o texto não encosta nos botões de modo.

Variante com a margem de sombra do X11 composto (`EXPLORER_WINDOW_CHROME=translucent EXPLORER_WINDOW_SHADOW=1`, CTest `statusinfo-shadow-dpr1/2`): o centro medido é o da janela
**visível** (`ExplorerWindowShapeController::visibleFrame`), com a margem de sombra comprovadamente ativa. `aBarWithARightMarginKeepsTheElidedTextClearOfTheButtons`: com margem direita de
12/24 px o texto elidido continua ≥ 8 px antes dos botões (antes da correção, com a largura dos botões, a borda do rótulo chegava em 195 contra o botão em 196).

## Divisória «quase branca» no escuro (captura do app real, onda 9, D2): é a medida da referência
A captura do app instalado mostra, no escuro, uma linha de 1 px #f7f7f7 depois de «15 itens» (no claro ela some no fundo branco). A referência da VM tem **exatamente isso**:
`.state/p5/visual-20261118/vm-dark-selected-full.png` (1440×900, 96 DPI): coluna de 12 px #f7f7f7 sobre a barra #1c1c1c em x=233 (depois de «14 itens») e em x=397 (depois do tamanho da seleção);
`.state/p5/annotated-20261119/guest-dark-closed-full.png`: a mesma coluna em x=233, sem seleção. No claro (A03/A14) é o mesmo #f7f7f7 sobre #ffffff. Ou seja, o token `statusSeparator`
(#f7f7f7) é **medido nos dois temas**, não inferido, e o app já pinta o mesmo pixel que o Windows. Nenhuma mudança de cor: trocar o valor afastaria o app da referência.
Teste `statusDividerIsTheMeasuredF7F7F7InBothSchemes` (`tests/nav/tst_nav.cpp`, roda nos dois sabores): claro e escuro, barra #ffffff/#1c1c1c, divisória 1×12 #f7f7f7 com vizinhos da cor da barra.
Se o produto preferir uma divisória discreta no escuro, é uma escolha deliberada contra a referência (o valor está em `kDark.statusSeparator`, `explorerstyle_nav.cpp`), a decidir pelo coordenador.
