# «Somente leitura» recursivo das Propriedades: trabalhador, progresso e relatório (w17a, achado M8 da revisão w12)

Antes, «Confirmar Alterações de Atributo» → «…subpastas e arquivos» rodava `chmod` recursivo **na thread da GUI** (`QDir::entryInfoList` + `lstat` + `chmod(path)`): a
janela congelava em pastas grandes, a descida atravessava pontos de montagem, não havia limite de profundidade, havia a janela `lstat` → `chmod(path)` em que a
entrada podia virar link, e uma falha no meio deixava metade alterada com aviso só do último erro.

## O que acontece agora

* **Uma pasta/seleção + «Aplicar» + «…subpastas e arquivos»** inicia `ExplorerProps::AttributeRun` (`pcmanfm/explorerattrdialog.*`): um `AttributeJob` (`QThread`,
  `pcmanfm/explorerattrjob.*`) faz o trabalho; a GUI só recebe sinais enfileirados de progresso (no máximo um a cada 40 ms). O trabalhador **nunca toca widget**.
* **«Apenas esta pasta»** continua não recursivo e síncrono (um `chmod`); nenhum trabalhador nem caixa de progresso.
* **Caixa de progresso** (`explorerAttrProgress`, `ExplorerFramedDialog` clássico claro nos dois temas, como «Confirmar Alterações de Atributo», janela-modal sobre as
  Propriedades): «Aplicando atributos», o que está sendo feito, barra, «N de M itens», o item atual (elidido no meio, dica = texto inteiro), o aviso fixo
  «Se você cancelar, o que já foi alterado continua alterado: as alterações não são desfeitas.» e **Cancelar** (Esc e o X também cancelam; a caixa só fecha no
  relatório). Uma primeira passada **conta** os itens (barra indeterminada, «N itens encontrados») para a barra ter total; a contagem é aproximada se a árvore muda.
* **Relatório** (a mesma caixa vira o relatório): «**N itens alterados, M falhas**», quantos já estavam com o atributo, quantos links simbólicos foram deixados de lado,
  quantas pastas não foram percorridas, a lista (limitada a `kAttrMaxListed` = 100; os contadores são exatos e a lista diz «e mais K…») das falhas e das pastas não
  percorridas **com o caminho e o motivo**, e, se foi cancelado ou houve falha, a declaração «…continuam alterados; as alterações não são desfeitas.» (título «Operação
  cancelada» / «Atributos aplicados com falhas»). Não existe rollback; a UI diz isso.
* Depois de um relatório parcial (cancelamento ou falha) as Propriedades continuam abertas e a caixa «Somente leitura» **relê o disco**; «OK» não fecha a janela nem
  roda «Executar»/renomear. Só uma execução limpa continua o «Aplicar» (Executar, renomear) e, se foi «OK», fecha a janela.

## Segurança da descida

* Descritor, não caminho: cada entrada é aberta com `openat(pai, nome, O_PATH|O_NOFOLLOW)`, tipo/modo/dispositivo/mount-id vêm de `statx` **nesse descritor**, e o
  modo é mudado por `chmod("/proc/self/fd/N")` (age no inode que o descritor segura; `fchmod` recusa `O_PATH`). Para descer, o mesmo descritor é reaberto por
  `/proc/self/fd/N` (`O_RDONLY|O_DIRECTORY`): é o **mesmo inode**, não "o que o nome aponta agora". Logo uma entrada trocada por link entre a verificação e a
  mudança não redireciona nada (teste com um `chmod` que troca a entrada por link no meio).
* **Link simbólico nunca é seguido nem alterado** (nem como raiz): conta em «links deixados de lado».
* **Montagens**: uma pasta cujo `st_dev` **ou** mount-id (`STATX_MNT_ID`, pega *bind mount* do mesmo sistema de arquivos) difere do da raiz **não é percorrida**
  (nem alterada) e vai para «pastas não percorridas». A raiz pode ser ela mesma um ponto de montagem. Teste real: o executável de teste se reexecuta em
  `unshare -Urm`, faz *bind* de uma pasta de `/dev/shm` (tmpfs) e de uma pasta do mesmo sistema de arquivos para dentro da árvore (sem `unshare` o teste é pulado).
* **Profundidade**: no máximo `kAttrMaxDepth` = 64 níveis abaixo da raiz; a pasta no limite não é percorrida e é reportada com o motivo.
* Falhas **não interrompem** a execução: o item que falhou é listado e o resto continua. Pasta que não abre (`EACCES`) = falha com o motivo do sistema; um `chmod` que
  o sistema de arquivos aceita mas não aplica (vfat, ntfs, FUSE) é detectado relendo o modo.
* `ExplorerProps::changeMode` (editor de permissões, um item) usa o mesmo caminho por descritor (`chmodNoFollow`); `setReadOnly(path, ro, recursive, err)` continua
  existindo (síncrono, sem progresso) sobre o mesmo motor.

## Ciclo de vida

`AttributeRun` é filho de `qApp`; a caixa é filha da janela de Propriedades. Fechar as Propriedades no meio apaga a caixa; o `AttributeRun` percebe (`destroyed`),
**cancela** o trabalhador e, ao terminar, mostra o relatório numa janela própria (sem pai): o estado parcial nunca fica sem declarar. A janela de Propriedades guarda o
`AttributeRun` num `QPointer` e liga o `finished` com ela mesma como contexto (nada roda depois que ela morreu). No encerramento do app o destrutor cancela e espera a thread.

## Testes

`tests/attrjob/tst_attrjob.cpp` (CTest `attrjob`, `attrjob-dpr-1.5|2`, `attrjob-textfit-dpr{1,1.5,2}-font{1.2,1.5}`): links (alvo de arquivo, de pasta, laço, pendente),
troca por link no meio do `chmod`, montagem real (`/dev/shm` + bind do mesmo FS), profundidade, falha por permissão (pasta 000 e `chmod` que devolve `EPERM`), lista limitada com
contador exato, cancelamento do trabalhador (< 500 ms), pasta com **20 000 arquivos** com *heartbeat* de `QTimer` de 10 ms (lacuna máxima < 500 ms) e relatório
«20101 itens alterados, 0 falhas», Cancelar pela caixa, lista de falhas, fechar as Propriedades no meio (inclusive durante a contagem), «apenas esta pasta» síncrono,
legibilidade ≥ 4,5:1 medida em pixels (e barra ≥ 3:1) com a folha de estilo **real** do app no dono, claro e escuro, e a auditoria de *text fit* (DPR 1/1,5/2 × fonte 100/120/150 %).
`tst_i18n` varre também a caixa de progresso e o relatório em en_US/en_GB com os `.qm` reais.
