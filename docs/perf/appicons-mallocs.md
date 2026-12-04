<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Ícone por aplicativo padrão: de onde vinham os mallocs a mais (w49)

Pedido: o bench de Release do `f5ee10ff` (função «o ícone do arquivo segue o aplicativo padrão do tipo», `pcmanfm/explorerappicons.*`) mostrava,
contra a versão anterior, +13 % de mallocs na partida (310,15 k → 351,63 k), +14 % no diálogo Abrir/Salvar, +11…+32 % na rolagem em Detalhes e
+2,5 MB de RSS. CPU não tinha piorado. Aqui: a causa de cada malloc, o que foi mudado, o que foi medido e o que foi descartado.

## Como foi medido

* **mallocs** = `malloc+calloc+realloc` por thread (shim `LD_PRELOAD`, só arma em processo `explorerqt*`; determinístico: ±0,5 k entre execuções),
  no mesmo binário de depuração ligando/desligando a função (`EXPLORER_APPICONS_OFF=1`, só existe com os ganchos de teste) e no Release
  (`bench/` do w38, `W38_BIN=<prefixo>/bin/explorerqt`, prefixo privado, `taskset` em um núcleo, mediana de 5).
* **de onde**: o mesmo shim grava o backtrace de **cada** chamada (profundidade 40); símbolos do binário de depuração; contagem inclusiva por função,
  ligado menos desligado.
* **CPU** = CPU do processo (`utime+stime`) do bench; no teste de unidade, `CLOCK_THREAD_CPUTIME_ID`. O host estava com carga 8–17 (outros agentes):
  CPU de partida tem ±15 % de ruído; **mallocs e RSS anônimo não** têm.
* Release «antes» e «depois» comparados com as **mesmas bibliotecas** (o prefixo «depois» é o «antes» com só `libexec/explorerqt` trocado): duas cópias
  das mesmas `.so` têm páginas em cache diferentes e o RSS de arquivo mapeado varia ±2 MB entre cópias (visto: +2,1 MB «de piora» que era só cache).

## Causa provada (partida, pasta `small`, Debug, mesmo binário; total 346,87 k ligado × 305,97 k desligado = **+40,9 k**)

| origem | thread | mallocs | prova |
|---|---|---|---|
| `readIni` + `themeChain`: ler o `index.theme` do tema do sistema (hicolor, ~600 linhas) com `QHash<QString,QHash<QString,QString>>`, um `QString` por linha/chave/valor | trabalhador | **14,0 k** (+0,7 k tabelas) | backtrace: 13 994 amostras em `readIni`; hoje 0,29 k para um tema de 120 diretórios (3,56 k antes) |
| `g_app_info_get_default_for_type`: 1ª chamada do processo carrega o `mimeinfo.cache` de todas as pastas de aplicativos | trabalhador | **15,0 k** | programa C isolado: 1ª chamada 16,6 k mallocs / 4,5 ms, as seguintes 0,3–0,7 k / 0,1–0,2 ms por tipo |
| `findCandidates`: um `QString` + `QFile::exists` por sonda (diretórios × raízes × 2 extensões) | trabalhador | 1,2 k | backtrace; hoje `stat()` num buffer, só o arquivo achado vira `QString` |
| `AppIconEngine::render`: 1 SVG por aplicativo distinto no 1º desenho (5 tipos → 5 SVG a 16 px, 1× cada: traço `W49_TRACE`) | GUI | **7,5 k** | `QSvgRenderer::load` = 1,5 k por arquivo; não há renderização repetida |
| `Hub::finish` (ícones prontos, `dataChanged`), construtor + 5 monitores GIO | GUI | 0,95 k + 0,24 k | backtrace |

* **Rolagem (Detalhes)**: nada é alocado por linha pintada. A rolagem de ida a linhas ainda não vistas custa por **tipo novo**: 0,3–0,7 k (GIO) +
  1,5 k (1 SVG no 1º desenho) + 1 repaint quando o lote chega (~4,5 k em Debug para ~25 linhas, que o Qt faria de qualquer jeito). Voltar por linhas já
  vistas, 100 cliques (pasta de 1 k, mesmo binário, carga baixa): **16 554 ligado × 16 354 desligado (+1,2 %)**. O «+11…+32 %» do bench era o custo
  único dos tipos que aparecem na rolagem (`d1k`: ida 23,2 k ligado × 22,0 k desligado; `big50k` com `.png/.pdf/.mp3`: mais tipos, mais custo único).
  **Esta parte não mudou** com o w49 (a ida mede 27,3 k antes × 27,8 k depois sob carga 9–17): é o custo mínimo de resolver e desenhar cada tipo novo.
  Sob carga o Qt junta os cliques de roda e a contagem da rolagem cai pela metade: compare só medições feitas no mesmo estado do host.
* **RSS**: memória anônima (`smaps`, Release, mesmas bibliotecas) 19 680 kB → 17 836 kB (−1,8 MB): as tabelas temporárias do leitor de `index.theme` ficavam
  na arena da thread do trabalhador (inferido: some junto com o leitor; o RSS total mudou −1,6 MB no bench).
* **Repouso (achado novo, não estava no pedido)**: o GIO responde a um monitor em diretório que **não existe** (`$XDG_DATA_HOME/applications` de um perfil
  sem aplicativos próprios, `/usr/local/share/applications`, uma entrada ausente de `XDG_CONFIG_DIRS`) com `inotify_add_watch` de novo **a cada ~4 s,
  para sempre**: `strace` de uma janela parada mostrou a thread `gmain` acordando a cada 4 s para falhar duas vezes (e a thread principal junto, pelo
  despachante glib do Qt). É a «acordada nova» do bench (`idle` 1,65 → 2,60 acordadas/s).

## O que mudou

| arquivo | mudança |
|---|---|
| `pcmanfm/explorerappicons.cpp` (`readIndexTheme`, `keysOf`, `valueOf`, `applicationDirs`) | `index.theme` lido em **um** buffer; seções são *views* (`QByteArrayView`); só os diretórios de aplicativos viram `QString`; mesmos resultados (veja testes) |
| `pcmanfm/explorerappicons.cpp` (`findCandidates`, `existsUtf8`) | sondas por `stat()` num único `QByteArray` reaproveitado |
| `pcmanfm/explorerappicons.cpp` (`Hub::watch`, `clearWatches`, `onMonitor`, `invalidate`) | monitor **nunca** em diretório inexistente: fica no ancestral existente mais profundo e espera a entrada que falta; quando ela aparece, os monitores são refeitos e os tipos conhecidos revistos uma vez |
| `tests/appicons/tst_appicons_theme.cpp` (novo, `appicons-theme`) | o leitor antigo (cópia literal) como referência: 14 arquivos difíceis + os 85 temas de `/usr/share/icons` dão a mesma resposta; contagem de mallocs (290 × 3 562) e CPU de thread no hicolor real |
| `tests/appicons/tst_appicons.cpp` | `aMissingDirectoryIsWaitedForFromItsParentNotPolled`, `aDirectoryThatAppearsLaterIsPickedUp` (vermelhos por mutação com o comportamento antigo) |

## Antes × depois (Release, mesmas bibliotecas, mediana de 5; núcleo único)

| cenário | antes (`f5ee10ff`) | depois | |
|---|---|---|---|
| partida: mallocs | 352,36 k | **337,53 k** | −4,2 % (−14,8 k; a função inteira custava +41 k: sobram +26 k = GIO 15 k + SVG 7,5 k + resto, ver acima) |
| partida: CPU | 0,21 s (0,19…0,24) | 0,18 s (0,14…0,22) | **dentro do ruído de carga** (carga 7–9): não afirmo ganho de CPU na partida; o trabalho do leitor era ~1 ms na thread do trabalhador |
| partida: RSS | 70,72 MB | 69,11 MB | −1,6 MB |
| diálogo Abrir/Salvar: mallocs | 337,29 k | **322,78 k** | −4,3 % |
| diálogo: RSS | 62,00 MB | 60,39 MB | −1,6 MB |
| diálogo: CPU | 0,25 s (0,21…0,25) | 0,24 s (0,18…0,27) | ruído |
| repouso: acordadas da thread `gmain` em 30 s | 9 | **1** | o polling de 4 s sumiu; thread principal 18–26 → 7–9 em 30 s |
| ler o `index.theme` do hicolor, CPU de thread, `-O2`, melhor de 200 | 0,970 ms | **0,366 ms** | 2,6× (Adwaita: 0,060 → 0,014 ms). Em `-O0` (Debug) o leitor novo é *mais lento* (4,6 × 2,8 ms: `QByteArrayView` inline sem otimização), por isso não há teste de CPU de unidade |

## O que NÃO foi feito (e por quê)

* **Resolver o aplicativo padrão sem o GIO** (ler `mimeapps.list`/`mimeinfo.cache` com `memmem` e evitar os 15 k da 1ª chamada): reimplementaria a ordem de
  precedência do GIO (listas por desktop, associações removidas/adicionadas, tipos-pai, aliases); risco de mudar a escolha do aplicativo para ganhar
  4 % uma vez por processo. O mesmo custo seria pago na primeira abertura de arquivo. Mantido o GIO.
* **Cache de SVG entre tamanhos / entre motores**: no cenário medido há 1 renderização por aplicativo e tamanho, sem repetição (5 renders, 5 arquivos
  distintos). Nada a ganhar; manter o `QSvgRenderer` vivo custaria memória.
* **Armar os monitores só depois do 1º desenho / criar o `Hub` sob demanda**: o construtor inteiro (5 monitores) custa 0,24 k mallocs (0,07 %); o que custava
  de verdade era o polling de diretório ausente, corrigido na causa.
* **`dataChanged` só das linhas cujo tipo mudou**: exigiria varrer as 50 000 linhas a cada lote para economizar um repaint de ~25 linhas.
* **Atrasar o lote (>0 ms) para juntar tipos na rolagem**: mudaria o instante em que o ícone aparece; sem ganho medido no repouso.
* **Cache de ícone composto por linha**: o desenho já é uma busca por tipo sem alocação (+200 mallocs em 100 cliques voltando por linhas conhecidas).
