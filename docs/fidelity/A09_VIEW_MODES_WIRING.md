# A09 — menu Visualizar

Na captura pt-BR de 18/11/2026 (`vm-light-view-full.png`), o recorte DWM da
janela é `(168,120)`, 1104×642. Os oito modos aparecem na ordem abaixo, com
passo de ~32 px, antes dos painéis e de **Mostrar**. A captura não comprova
atalhos de teclado para essas linhas.

| Item | ID A09 | Modo libfm-qt | Tamanho |
|---|---|---|---:|
| Ícones extra grandes | `xl` | Thumbnail | 256 px |
| Ícones grandes | `l` | Thumbnail | 96 px |
| Ícones médios | `m` | Icon | 48 px |
| Ícones pequenos | `s` | Compact | 16 px |
| Lista | `list` | Compact | 16 px |
| Detalhes | `details` | DetailedList | 16 px |
| Blocos | `tiles` | indisponível | — |
| Conteúdo | `content` | indisponível | — |

Os seis itens ativos passam por `explorerApplyViewMode` → `TabPage` →
`MainWindow::viewModeChanged`, preservando os filtros e o estilo da vista
recriada, além da ordem Nome/Data/Tipo/Tamanho sem zebra em Detalhes.

A escolha explícita (variante e tamanho) vale só para a aba e a pasta atuais.
Recarregar a pasta ou aplicar Preferências sem mudar o modo da aba mantém a
escolha. Um novo tamanho em Preferências vira padrão das outras pastas, sem
substituir a escolha ativa. Navegar para outro caminho, inclusive no histórico,
ou mudar de modo por outro fluxo descarta a escolha e aplica o tamanho
configurado para o modo resultante. Voltar à pasta não recupera a variante.
Uma visualização personalizada por pasta continua salvando somente o modo
libfm-qt, não o ID A09 nem o tamanho.

A marca acompanha a escolha explícita enquanto ela vale. Sem ela, Compact
marca Lista (mesmo tendo o tamanho de Ícones pequenos), e Thumbnail marca
Ícones grandes, ou Ícones extra grandes se o tamanho configurado for 256 px.
O menu usa o passo de 32 px do estilo Qt existente e uma faixa de fundo para
indicar a linha marcada, em vez do ponto separado da captura do Windows.

**Mostrar** reutiliza as ações Linux de ocultos (`Ctrl+H`) e miniaturas.
`Ctrl+Shift+1/2/3/4` continuam selecionando, respectivamente, Icon, Thumbnail,
Compact e DetailedList com os tamanhos das Preferências. Esses atalhos e os
botões de status descartam a escolha explícita mesmo no mesmo modo libfm-qt.
A barra de status mantém as ações anteriores de DetailedList e Icon (o botão
de ícones marca Ícones médios no menu, sem mudar o tamanho configurado).
Com um tamanho personalizado, a marca indica a família do modo e não um
tamanho exato. Nenhum atalho novo foi adicionado.

## Regressões automatizadas

O teste `explorer-content` (QtTest, offscreen) abre o menu real e confirma
Preferências pelo botão OK. Cobre a transição para outra pasta com Icon,
Thumbnail e Compact; voltar pelo histórico; recarregar a mesma pasta;
confirmar Preferências com ou sem alteração de tamanho; e abrir a mesma pasta
em outra aba com o modo salvo, mas sem a escolha A09. Também cobre Detalhes,
Mostrar, os quatro atalhos legados e a troca pela barra de status.

## Lacunas

- Blocos e Conteúdo aparecem desabilitados: libfm-qt não fornece esses layouts.
  Os painéis de detalhes e de visualização não foram simulados nem adicionados.
- Ícones pequenos ainda fluem de cima para baixo como Lista, não da esquerda
  para a direita como no Windows. O realce do modo de ícones cobre o rótulo,
  não o conjunto ícone+rótulo, e o espaçamento da grade não é idêntico.

## Onda 21: ícones 10 % maiores em "Ícones grandes", miniaturas iguais

Pedido do usuário: no modo **Ícones grandes** (`l`, modo de miniaturas do libfm abaixo dos 256 px de "Ícones extra grandes") o ÍCONE (glifo de tipo de arquivo, de pasta e
seus emblemas) fica 10 % maior; as MINIATURAS de imagem/vídeo ficam do tamanho de sempre; os outros modos não mudam.

* Uma constante, um lugar: `ExplorerTokens::kLargeIconScale = 1.10` (`explorertokens.h`). `View::iconEdgeFor()` a aplica (96 -> 106 px); `View::setIconSize/setModel`
  (escondem os do libfm; o `TabPage` e o `updateFromSettings` sempre chamam por `View`) guardam a aresta NOMINAL (`View::nominalIconSize`, a do modo antes do aumento).
* O libfm usa a mesma aresta para o ícone, a célula/grade, o delegate, o emblema (metade da aresta) e o tamanho que pede ao carregador de miniaturas. A célula e a
  grade seguem a aresta nova pela própria fórmula do libfm (`max(icone, 13 caracteres)+4+2*margem` x `icone+3 linhas+4+2*margem`: 116x(106+3 linhas+10) em vez de 106x...),
  a placa de hover/seleção (`explorerCellPlateRect`) usa `iconSize()` e acompanha. O rótulo não muda.
* `View::syncThumbnailSize()` devolve ao `ProxyFolderModel` o tamanho de miniatura nominal (96 x DPR px: mesmo cache, mesmos pixels do carregador); nada é carregado no
  intervalo (as miniaturas são pedidas por `data()`, depois).
* O Qt estica a miniatura de um `QIcon(QPixmap)` até a caixa do ícone quando o DPR é maior que 1 (medido: 192x135 px viram 212x148 numa caixa de 106 px a 2x). Por isso,
  enquanto o modo está aumentado, o `ExplorerFolderProxy` entrega a miniatura como um ícone que a pinta no tamanho próprio, centrada na caixa (`CentredPixmapIconEngine`);
  nos outros modos nada muda.
* Este Computador, modo grande: ícone 106 px, célula 115 e passos 126 x 142 (o rótulo mantém a largura medida e a quebra de linha).
* Testes: `tests/content/tst_largeicons.cpp` (`explorer-large-icons`, DPR 1 / 1,5 / 2, claro e escuro): 96 -> 106, miniatura igual pixel a pixel à imagem do carregador, ícone 1,1x,
  célula/placa sem cortar nem sobrepor, os outros modos com as arestas e a célula de sempre.
