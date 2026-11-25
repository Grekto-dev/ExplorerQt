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
- **Nunca na thread da interface**: `ExplorerFreeSpace` consulta em um `QThreadPool` próprio de 1 thread (`QStorageInfo` para caminhos locais, GIO
  `g_file_query_filesystem_info` com vigia de 5 s para os demais). Cada resposta leva uma **geração**: a resposta lenta da pasta anterior é descartada.
- Atualiza **ao mudar de pasta/unidade** (debounce de 150 ms desde a última mudança: uma série rápida gera uma consulta só), quando o conteúdo da pasta muda
  (coalescido, no mínimo 2 s entre consultas) e **periodicamente** a cada 15 s enquanto a opção está ligada. Desligada: nenhum timer, nenhuma consulta.
- Ao mudar de pasta o valor da pasta anterior some até a nova resposta chegar (não se mostra o espaço de outra unidade).
- **Sem capacidade** (`bytesTotal() ≤ 0`, p.ex. `/proc`): omitido. **Pastas virtuais** (Este Computador, Lixeira, busca, recentes, rede…): nunca consultadas.

## Layout
O rótulo central é filho livre da barra (o layout de `QStatusBar` não centra no todo), com a mesma elevação de 1 px dos textos da esquerda. Largura máxima =
o dobro da menor folga entre o centro e a margem esquerda/os botões de modo à direita: **nunca sobrepõe os botões**. Além disso o texto é elidido **no meio**,
a dica (tooltip) traz o texto completo e a propriedade `textFitFullText` o declara para a auditoria `tests/textfit`. A largura do rótulo tem a paridade da barra,
para o mesmo número de pixels de cada lado.

## Testes de pixel
`StatusInfoTest::centredOnTheWholeWindow`: janela de 700/1104/1600 px × claro/escuro × DPR 1/1,5/2: o centro da tinta do texto na captura real da janela difere do
centro da janela ≤ 1,5 px lógico (bearing do primeiro/último glifo), a barra está centrada na janela, o texto não encosta nos botões de modo.
