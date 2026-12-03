# Atualização automática de pastas e arquivos (w43-live)

Pedido: «mudanças nas pastas e arquivos aparecem automaticamente, sem precisar recarregar a página e sem que isso consuma muitos recursos do sistema,
sobretudo em hardware antigo». Primeiro MEDIR O QUE JÁ ATUALIZA SOZINHO (libfm-qt + inotify), depois corrigir só o que falta e é do app.

Tudo abaixo foi medido com `tests/live/tst_liveupdates.cpp` (CTest `live-updates`, `live-updates-noinotify`, `live-updates-nowatches`, `live-updates-fuse`): janelas reais offscreen, pasta privada,
**outro processo** (`sh`, `touch`, `mv`, `ln`, `chmod`, `head -c >>`, `seq | xargs touch`, um servidor FUSE próprio) faz a mudança, o teste espera pela CONDIÇÃO (nunca por tempo fixo)
e mede a latência em ms (relógio de parede só para a latência; CPU sempre por `CLOCK_THREAD_CPUTIME_ID`/`CLOCK_PROCESS_CPUTIME_ID`). `LIVE_MEASURE=1 LIVE_MATRIX=<arq.tsv>` só mede e grava a matriz;
sem `LIVE_MEASURE` cada linha é AFIRMADA: o que atualiza continua atualizando e as lacunas conhecidas (`kGaps` no teste) continuam lacunas (uma lacuna que passa a funcionar derruba o teste até sair da lista).
Máquina com carga ~7-10 (outros agentes), Debug (-O0), `taskset` em 1 núcleo nas medidas de CPU; `-1` = não atualizou em 6 s.

## O que o libfm-qt já faz (leitura do código + medição)

* `Fm::Folder` liga um `GFileMonitor` (inotify) ao diretório (`g_file_monitor_directory(..., WATCH_MOUNTS)`). Cada evento (CREATED/CHANGED/ATTRIBUTE_CHANGED/DELETED) entra numa fila
  (`paths_to_add/update/del`); um `QTimer(0)` (`processPendingChanges`) lança UM `FileInfoJob` para o lote inteiro e emite `filesAdded/filesChanged/filesRemoved` (um sinal por lote,
  não por arquivo) → `FolderModel` → visão. O limite de 800 ms do GIO é só do `CHANGES_DONE_HINT`, que o libfm ignora: os `CHANGED` saem na hora. Medido: **2 a 16 ms** do fim do comando externo à tela.
* `Folder` é compartilhado (cache por caminho): várias abas na mesma pasta usam O MESMO objeto (aba inativa: 0 ms, sem custo extra).
* Recarga total (`Folder::reload`): F5/«Atualizar» (`TabPage::reload`), evento `CREATED` da própria pasta, montagem/desmontagem sob a pasta, e pastas SEM monitor depois de renomear (`explorerrenameprompts.cpp`).
  O app não tinha nenhuma outra recarga (nem por foco).
* Janela inativa/minimizada: nada muda no libfm (o modelo é atualizado do mesmo jeito, de graça); offscreen não minimiza de verdade (a linha registra isso).
* A flag de cache é o próprio compartilhamento do `Folder`; não há recarga por foco.

## Tabela: superfície × mudança → atualiza sozinha? (latência ms; antes das correções = HEAD c981df85)

Latências típicas (faixa de 3-6 repetições). «=» = igual à linha da primeira superfície.

| Superfície | criar | apagar | renomear | append (tamanho) | touch (data) | chmod | criar/apagar subpasta | link novo / quebrado | mover p/ dentro / fora | renomear extensão (tipo/ícone) |
|---|---|---|---|---|---|---|---|---|---|---|
| Detalhes | 5-8 | 3-5 | 4-9 | 5-10 | 4-7 | 4-6 | 6-7 / 2-5 | 6-9 / 5-8 | 5-8 / 13-16 | 3-12 |
| Ícones pequenos (`s`), médios (`m`), grandes (`l`), enormes (`xl`) | = | = | = | = | = | = | = | = | = | = |
| Lista | = | = | = | = | = | = | = | = | = | = |
| Blocos / Conteúdo | só existem em Este Computador (as pastas não têm esses modos: `explorerViewModeSpec`, «NOT AVAILABLE») | | | | | | | | | |
| Pasta com filtro ativo | 8-14 (casa) / fica oculto (não casa) | 2-8 | 5-8 (entra) / 2 (sai) | 5 | – | – | – | – | – | – |
| Pasta ordenada por Nome / Tipo / Tamanho / Data | o item muda de lugar certo em 4-6 ms em cada uma das 4 colunas (comparado com uma reordenação nova) | | | | | | | | | |
| Diálogo Abrir/Salvar (`--file-dialog`) | 12 | 2 | 9 | – | – | – | – | – | – | – |
| Lixeira (itens colocados por outro processo, 1ª ativação do `gvfsd-trash` lenta) | 13 | 3 | – | – | – | – | – | – | – | – |
| Várias abas na MESMA pasta | ativa 7-12; inativas 0 | | | | | | | | | |
| Janela inativa / minimizada | 5-9 | | | | | | | | | |
| Miniaturas (imagem reescrita por outro programa) | 12-14 (mtime em segundos inteiros: uma reescrita no MESMO segundo mantém a miniatura antiga) | | | | | | | | | |
| Painel de detalhes (item selecionado cresce / é renomeado) | 6-7 / 6 | | | | | | | | | |
| Barra de status | contador +1: 8-10 · −1: 2-7 | | | | | | | | | |
| Barra de status: «N itens selecionados  tamanho» | tamanho do item selecionado que cresce: 5 ms · item selecionado apagado: ~300 ms (o atraso de 200 ms do libfm para anunciar a seleção) | | | | | | | | | |
| Painel de navegação | favorito acrescentado por outro programa (`gtk-3.0/bookmarks`): 3 ms; pasta do favorito apagada: a linha continua (o Windows também mantém o atalho) | | | | | | | | | |
| Este Computador (fonte falsa do app, `tests/computer` tem os exemplos) | unidade surge/some quando a fonte avisa: 0 ms (a fonte GIO liga 9 sinais do `GVolumeMonitor` + debounce 150 ms) | | | | | | | | | |

### Lacunas medidas em HEAD (todas `-1`, 6 s) e o que mudou

| Superfície | Mudança | Antes | Depois |
|---|---|---|---|
| Início | arquivo recente apagado por outro programa | **-1** (só atualizava ao mexer em fixados/favoritos) | 2-3 ms ao voltar à janela |
| Início | arquivo aberto em outro programa (`recently-used.xbel`) | **-1** | ~125 ms (1 `GFileMonitor` no xbel, só com a página mostrada) |
| Início | pasta do Acesso rápido apagada por fora | **-1** | 2 ms ao voltar à janela |
| Este Computador | espaço livre/usado (a fonte GIO guardava a capacidade para sempre) | **-1** (1→1 consultas) | re-consulta ao voltar à página e ao reativar a janela (no máx. 1 por 2 s); o número antigo fica na tela até o novo chegar |
| Barra de endereço | seta (chevron) da última migalha quando surge a 1ª subpasta / some a última | **-1** (só no próximo layout, 3 s depois) | ~245 ms (sem polling: o aviso do libfm reabre a sonda; 1 `stat` do mtime num worker) |
| Pasta em FUSE/sshfs/NFS/SMB (mudança feita pelo servidor) | criar / apagar | **-1 / -1** (F5 mostra em 10 ms) | 0,3-0,6 s no teste (intervalos de teste 0,3 s); em uso real 8 s → 16 s → 32 s |
| Sistema recusa inotify (limite de instâncias: `Unable to find default local file monitor type`; ou limite de watches: o GIO cria o monitor e ele nunca dispara) | criar / apagar | **-1 / -1** (só `qDebug`, nenhum aviso) | 0,3-0,6 s no teste (os dois casos) |

Continuam lacunas (§ LACUNAS): resultados de pesquisa `search://` (-1/-1). A rajada de 10 000 arquivos deixou de ser lacuna (w45, patches `0007`, `0009`, `0010` do libfm-qt: seção «Rajada»).

## Rajada (outro processo cria N arquivos de uma vez; pasta de 2 000 itens aberta em Detalhes, 1 núcleo)

| N | todos aparecem | CPU da thread principal (até completar / +1,5 s) | CPU do processo | maior travada do laço de eventos | lotes `rowsInserted` |
|---|---|---|---|---|---|
| 1 000 | 575-1 363 ms | 64-129 ms / 76-151 ms | 305-709 ms | **29-37 ms** | 2-3 |
| 10 000 | 8 692 ms | **3 022 ms** / 3 037 ms | 5 734 ms | **4 132 ms** (a janela congela 4 s) | 3 |

**Depois (w45; `tst_liveupdates burst`, mesmo roteiro; patches `0007-folder-event-queues` + `0009-foldermodel-batch-remove` + `0010-fileinfojob-no-can-trash`):**

| N | todos aparecem | CPU da thread principal (até completar / +1,5 s) | CPU do processo | maior travada do laço de eventos | lotes `rowsInserted` |
|---|---|---|---|---|---|
| 1 000 | 981 ms | 66 ms / 90 ms | 575 / 599 ms | **19 ms** | 2 |
| 10 000 | 4 949 ms | **289 ms** / 315 ms | 2 787 ms | **149 ms** (antes 4 132 ms) | 3 |

A linha `rajada 10000|laço de eventos nao trava` saiu de `kGaps` e agora é afirmada em toda execução (a linha de 10 000 não depende mais de `LIVE_BIG=1`).

Medido com o app real à parte (`.state/p8/w45/burst_cpu.py`: `explorerqt` Debug offscreen, UM núcleo, HOME/bus privados, pasta de 2 000 itens; CPU da thread principal por `schedstat`, não relógio de parede; 3 rodadas alternadas antes/depois, mesmo binário, só a `libfm-qt6.so` muda):

| outro processo faz | antes (CPU thread principal) | depois (patches 0007+0009) | CPU do processo antes → depois |
|---|---|---|---|
| cria 1 000 | 65-98 ms | 27-55 ms | 0,55-0,87 s → 0,50-0,76 s |
| cria 10 000 | 5,2-6,5 s | **0,20-0,24 s** | 9,9-12,6 s → 5,6-5,8 s (0010: → 2,5-2,9 s) |
| cria 20 000 | 9,8-13,0 s | **0,56-0,66 s** | 17,9-19,5 s → 11,8-16,4 s |
| apaga 10 000 (2 000 ficam) | 9,7-17,2 s | **0,09-0,16 s** | 9,7-17,2 s → 0,11-0,18 s |
| renomeia 10 000 (apaga + cria) | 15,6-20,2 s | 5,5-10,3 s (o resto é pintura e o `FileInfoJob`) | 20,8-26,2 s → 10,3-17,3 s |
| `touch` em 10 000 existentes | 1,6 s | 0,12 s | 5,9-6,4 s → 4,2-5,4 s |

Correções (libfm-qt, 1 patch por assunto): **0007** troca os três `std::vector<FilePath>` de `Fm::Folder` (arquivos a adicionar/atualizar/apagar) por filas com índice hash (`Fm::PathQueue`);
**0009** faz `FolderModel::onFilesRemoved` tirar um lote numa passada e em blocos de linhas consecutivas (uma busca linear + um `erase` no meio + um `rowsRemoved` por arquivo: O(n²));
**0010** tira `access::can-trash` da consulta por arquivo do `FileInfoJob` (em pasta fora do sistema de arquivos da lixeira, o GIO relia a tabela de montagem a cada arquivo: ~45 % do worker). O que sobra de CPU
do processo numa rajada de criação é o `FileInfoJob` (statx + tipo MIME de 10 000 arquivos, em worker; Release é ~10× menor).

Depois da rajada de 1 000 e de 10 000: a **seleção** (um arquivo selecionado e corrente), a **rolagem** (item do topo igual, `scroll` idêntico) e o **editor de renomear aberto** sobrevivem.
O libfm junta a rajada em 2-3 inserções de linhas (não uma por arquivo): o app NÃO precisa de temporizador de UI próprio.

**Onde vão os 3 s da rajada de 10 000** (amostrador SIGPROF 1 kHz, app real, `explorerqt` Debug, pasta de 2 000 + 10 000 criados): 45,6 % das amostras estão em
`Fm::Folder::onFileChangeEvents` → `std::find` sobre `paths_to_add/update/del` (`std::vector<FilePath>`) com `FilePath::operator==` (`g_file_equal`), **para CADA evento**:
quadrático (64 ms para 1 000 → 3 022 ms para 10 000 = 47× para 10× mais). Outros ~39 % são o trabalho linear do `FileInfoJob` (statx de 10 000 arquivos, em worker).
(Era código do libfm-qt: corrigido pelo patch `0007`, ver acima.)

## Custo em repouso (app real offscreen, 1 núcleo, pasta de 50 000 arquivos + abas de 5 arquivos)

`tests/live/idle_cost.py` (uma pasta de 50 000 arquivos vazios + N-1 pastas de 5 arquivos, uma aba cada, `taskset` no núcleo 3, 10 s parado depois de a CPU ficar quieta; CPU = `utime+stime` de `/proc/PID/stat`,
acordadas = trocas de contexto de todas as threads; offscreen: sem o X do Xephyr, por isso ~0,2/s em vez dos ~3/s do bench w38 com Xephyr; o que vale é ANTES × DEPOIS). Debug (-O0).

| abas | antes: CPU ms/s | antes: acordadas/s | depois: CPU ms/s | depois: acordadas/s | watches inotify (= pastas abertas) | RSS | threads / fds |
|---|---|---|---|---|---|---|---|
| 1 | 0,0 | 0,2 | **0,0** | **0,2** | 2 | 258 MB | 8 / 18 |
| 10 | 0,0 | 0,2-0,3 | **0,0** | **0,2** | 11 | 262 MB | 8 / 18 |
| 50 | 0,0 (uma amostra 1,0) | 0,2-0,5 | **0,0** | **0,2-0,4** | 51 | 282 MB | 8 / 18 |

Ocioso continua em 0 ms/s e sem acordadas novas: não há timer em pasta local (`ExplorerLiveWatch` só liga o timer numa pasta cega). Os watches são 1 por pasta aberta (libfm), o que o app já fazia.

Rajada de 10 000 arquivos no app real (pasta de 50 000, CPU total do processo até ficar quieto, 3 repetições alternadas, máquina com carga 11-15 e o CTest completo rodando):
antes 9,8 / 11,8 / 15,2 s; depois 14,4 / 13,9 / 15,7 s. A variação entre repetições do MESMO binário (±50 %) é maior que qualquer diferença: o app não ganha nem perde aqui (as mudanças só rodam 2-3 vezes por rajada, a cada
`statusChanged`). A rajada de 1 000 na thread principal: antes 64-129 ms, depois 90-99 ms (+1,5 s de calma: 111-118 ms). Acordadas durante a rajada ~2 000-3 300/s (o libfm alterna entre a thread da interface e as do `FileInfoJob` por
`BlockingQueuedConnection`; isso é do libfm: ver LACUNA 1).

## O que foi corrigido no app (design mais barata, sem polling onde há inotify)

1. **Início** (`explorerhomesource.cpp`, `explorerhomepage.cpp`, `tabpage.cpp`, `mainwindow.cpp`): enquanto a página está MOSTRADA, um `GFileMonitor` no arquivo `recently-used.xbel` (a
   MESMA instância do inotify que o processo já usa: o limite por usuário é de 128 instâncias e esta máquina já o esgotou; um `QFileSystemWatcher` gastaria mais uma) agenda a releitura (debounce de 120 ms que já existia); nada fica ligado com a página escondida. Ao voltar à janela (`WindowActivate`) a página refaz a leitura (um
   worker faz os `stat` das linhas; coalescida pela lógica existente). Sem timer.
2. **Este Computador** (`explorercomputersource.cpp`): a capacidade era consultada UMA vez por unidade e guardada para sempre. Agora `setActive(true)` e a reativação da janela marcam as
   capacidades como velhas e perguntam de novo (assíncrono, no máximo 1 rodada por 2 s; o valor antigo continua na tela até o novo chegar: sem piscar).
3. **Barra de endereço** (`explorerbreadcrumb.cpp`): a seta da última migalha («tem subpasta?») era re-perguntada só num novo layout. Agora o aviso de conteúdo do libfm (o mesmo que atualiza a
   barra de status) agenda UMA re-pergunta em 250 ms (um `stat` do mtime num worker; nada roda enquanto nada muda; rajada = uma pergunta).
4. **Pastas sem monitor útil** (`explorerlivewatch.*`, 1 por janela): só olha a pasta da aba visível de uma janela ATIVA, mostrada e não minimizada.
   * Uma pasta LOCAL com inotify custa **1 `statx`+`statfs` num worker ao abrir** (para classificar o sistema de arquivos) e **nada depois** (sem timer: provado por `looksTaken()==1` depois de
     mudanças e de 2 s, no teste `localFolderCostsNothing`).
   * «Cega» = o monitor falhou (`hasFileMonitor()==false`: inotify recusado), OU nenhuma instância de inotify DESTE processo guarda um watch no diretório (lido de `/proc/self/fdinfo`, no worker;
     é o que acontece com o limite de watches: o GIO cria o monitor e ele nunca dispara; reconferido uma vez 1,5 s depois antes de concluir), OU o sistema de arquivos é daqueles em que o outro lado muda sem avisar (FUSE, NFS, SMB/CIFS, 9p, Ceph, AFS...,
     decidido por `statfs`, em worker: uma montagem morta trava o worker, nunca a interface; no máx. 3 workers vivos). Aí, um `statx` do mtime do diretório (um worker curto, `pthread` desanexada como as
     outras consultas do app) a cada **8 s**, dobrando (16, 32 s) enquanto nada muda, voltando a 8 s quando algo mudou; se o mtime mudou, `Folder::reload()`. Parado com a janela inativa,
     minimizada ou oculta; ao voltar à janela olha na hora (no máx. 1 por 2 s). **Sem opção** (não há texto novo, 0 i18n): onde não é preciso, não existe.
   * Limites declarados: o mtime do DIRETÓRIO só muda com criar/apagar/renomear; um arquivo que só cresce num servidor remoto não é visto (F5). `/proc` e `/sys` não notificam e não são sondados.
   * Não testado: `sftp://`/`smb://` pelo GVfs (sem rede neste ambiente): são pastas não nativas, ficam fora da sondagem; os daemons do gvfs têm o monitor deles.

## LACUNAS restantes (por importância para o usuário)

1. ~~Rajada de 10 000+ arquivos congela a janela ~4 s~~ — **resolvido no w45** (patches `0007`, `0009`, `0010` do libfm-qt; medidas na seção «Rajada»): a maior travada do laço de eventos foi de 4 132 ms para 149 ms
   e a CPU da thread principal de 3,0 s para 0,29 s (10 000 arquivos). Resta o trabalho linear do `FileInfoJob` numa thread à parte (em UM núcleo ele ainda compete com a janela).
2. **Resultados de pesquisa (`search://`)** não ficam vivos: o resultado de `FileSearchDialog` é uma varredura única (o job de busca do libfm não tem monitor). Decisão de produto (o Windows atualiza a
   pesquisa em andamento): reexecutar a busca ao receber o aviso de qualquer pasta-raiz custaria uma varredura recursiva por evento.
3. **Início aberto e janela ATIVA**: um arquivo apagado por outro programa só some ao voltar à janela (não há monitor por arquivo/pasta fixada: seria 1 watch por linha).
4. **Link simbólico cujo alvo foi apagado**: o ícone de «link quebrado» não muda (o inotify não avisa a pasta do link). F5.
5. **FUSE/NFS/SMB**: arquivo que só CRESCE no servidor, e atributos, não mudam o mtime do diretório: F5 (limite da sondagem barata, descrito acima).
6. Miniatura de uma imagem reescrita no mesmo segundo da anterior (mtime em segundos inteiros, regra do cache de miniaturas).
7. Sem aviso visível quando o inotify é recusado (só `qDebug`): agora a pasta continua viva pela sondagem lenta; um aviso exigiria texto novo em 53 idiomas (decisão do dono).

## Como reproduzir

```
.state/w31-build.sh tst_liveupdates explorerqt
LIVE_MEASURE=1 LIVE_MATRIX=/tmp/m.tsv .state/live-run.sh               # mede tudo (W43_PIN=3 fixa o núcleo)
.state/w31-run.sh '^live-updates'                                       # os 3 CTest: afirma
tests/live/idle_cost.py <explorerqt> <overlay/lib> --tabs 1,10,50 --files 50000 --cpu 3 [--burst 10000]
```

`tests/live/fuse_ns.py` monta, dentro de `unshare -Urm`, um FUSE mínimo que MOSTRA uma pasta (as mudanças feitas nela nunca geram evento no ponto de montagem); `tests/live/noinotify.c` é um
`LD_PRELOAD` cujo `inotify_init*` falha com `EMFILE` (instâncias esgotadas) ou, com `NOINOTIFY_WATCHES=1`, cujo `inotify_add_watch` falha com `ENOSPC` (watches esgotados). Nenhum toca HOME, lixeira ou dispositivos reais.
