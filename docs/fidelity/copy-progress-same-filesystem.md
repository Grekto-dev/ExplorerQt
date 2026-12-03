# Progresso de cópia parado em 0% (mesmo sistema de arquivos) — diagnóstico

QA do app instalado: título «0% concluído» com 2,27 GB de 5,37 GB já copiados (um arquivo esparso); noutra amostra «39%»; cópia de 3 arquivos andou 0→33→66 %, ou seja,
por arquivo e não por byte.

## Causa raiz (provada; NÃO é o patch do app)

`Fm::FileTransferJob` calcula o progresso por bytes (`FileOperationJob::progress()` = (bytes de arquivos prontos + bytes do arquivo em curso) / total) e alimenta o
«bytes do arquivo em curso» só pelo callback de `g_file_copy()`. O GIO 2.80 (glib do sistema), para origem e destino locais NO MESMO sistema de arquivos, faz **um único**
`copy_file_range(fd_in, fd_out, len = arquivo inteiro)` e chama o callback **uma vez**, no fim, com 100 %. Entre sistemas diferentes (`EXDEV`) ele cai em `splice` de 1 MiB e
chama o callback a cada MiB.

Medido (arquivos de 300 MiB, apagados depois; fontes em `.state/p8/w40-debug4/`):

| cenário | `g_file_copy` direto | `Fm::FileTransferJob::progress()` (overlay do app) |
|---|---|---|
| ext4 → ext4, denso | 1 callback (100 %), `strace`: `copy_file_range(…, 314572800)` | 0 % até acabar, depois 100 % |
| ext4 → ext4, esparso | 1 callback | 0 % até acabar, depois 100 % |
| tmpfs → ext4 | 301 callbacks, `copy_file_range` = EXDEV, depois `splice` 1 MiB | 64,7 % no meio da cópia |

A chamada é a mesma do libfm-qt original (`copyRegularFile` já usava `g_file_copy` com `gfileCopyProgressCallback`; o patch `0003-file-operation-data-safety` só põe a cópia
num arquivo temporário `.fm-xxxxxxxx.partial` ao sobrescrever e não muda o progresso). Quem cai em 39 % é cópia entre sistemas ou arquivo que caiu em `splice`.

Efeitos que vêm da mesma causa (inferidos do mesmo `strace`, não medidos em arquivo grande): o botão Pausar (patch 0002, `waitWhilePaused()` só é chamado dentro do callback) e
Cancelar só agem quando a chamada de sistema volta, ou seja, no fim do arquivo, em cópia local no mesmo sistema de arquivos.

## Plano original (a correção «Completo» foi aplicada: ver «Correção aplicada» no fim)

Em `FileTransferJob::copyRegularFile` (patch novo `0007-…`), para origem e destino nativos regulares:
1. **Mínimo**: enquanto `g_file_copy` bloqueia, uma thread leve sonda `statx(destino ou .partial).stx_size` a cada ~250 ms e chama `setCurrentFileProgress(total, size)`. Só dá
   progresso por byte (barra, %, velocidade, tempo restante); Pausar/Cancelar continuam só no fim do arquivo.
2. **Completo**: para o mesmo sistema de arquivos, copiar o conteúdo em blocos de 8 MiB com `copy_file_range` (cancelamento e pausa entre blocos, progresso exato; reflink
   continua instantâneo na tentativa de `FICLONE`) e deixar o `g_file_copy` só para metadados (`G_FILE_COPY_ALL_METADATA` não é separável: reaplicar permissões, mtime,
   xattrs). Mais código e nova auditoria de segurança de dados (0003).
Teste (a escrever com a correção): o `job.cpp` de `.state/p8/w40-debug4/` como teste QtTest com o overlay novo; como a cópia de 300 MiB no cache de páginas leva ~0,1 s, o teste deve
usar uma costura de teste (sonda de tamanho/`statx` injetável e um `g_file_copy` simulado que bloqueia) para ver `progress()` crescer antes do fim; RED = overlay sem o patch.

Alternativa só no app (sem libfm): o diálogo próprio (`ExplorerTransferDialog`) sondar o tamanho do destino pelo nome (`pasta de destino/nome da origem`); descartada como
frágil (conflito com «manter os dois», sobrescrita via `.partial`, renomeio automático).

## Correção aplicada (w45, patch `patches/libfm-qt/0008-copy-in-blocks.patch`)

`FileTransferJob::copyFileData()` copia, ele mesmo, em blocos de 8 MiB (`copy_file_range` por bloco; `pread`/`pwrite` de 1 MiB se o kernel/FS não oferece) o arquivo regular com conteúdo, de origem e
destino locais **na mesma `st_dev`**; depois de cada bloco chama `setCurrentFileProgress()`, e ANTES de cada bloco olha o portão de pausa (`waitWhilePaused()`) e o cancelamento. O `FICLONE` do arquivo inteiro
(o que o GIO faz em btrfs) continua sendo tentado primeiro; metadados (modo, datas, xattrs) vão por `g_file_copy_attributes()` com as mesmas flags do GIO, erros ignorados como no GIO. Tudo o mais continua no
`g_file_copy()` de antes: outro sistema de arquivos (já tinha progresso por MiB), destino que existe, `OVERWRITE` (o retorno ao «substituir no lugar» do 0003), link simbólico (copiado como link), arquivo de tamanho 0,
provedores remotos e qualquer falha ao abrir/criar (os erros/EXISTS são os do GIO). O destino é criado de forma exclusiva (`O_EXCL|O_NOFOLLOW`) e uma cópia falha/cancelada o remove de novo se o nome ainda é o arquivo
criado ali; a cópia por cima de arquivo existente continua indo para o `.fm-xxxxxxxx.partial` (0003), que também passa pelo copiador novo, e Cancelar no meio deixa o original intacto e apaga o `.partial`.

| medida (ext4 → ext4, 300 MiB denso, cache quente, 1 núcleo, 9 rodadas alternadas, Debug, mediana) | antes | depois |
|---|---|---|
| tempo de parede | 108,4 ms | 106,4 ms |
| CPU da thread | 107,9 ms | 105,9 ms |
| vazão | 2 766 MiB/s | 2 819 MiB/s |
| amostras de `progress()` entre 10 e 90 % (arquivo de 256 MiB, polling 1 ms) | **0** (0 → 100 %) | **25** de 34 (passos de 3,1 % = 8 MiB) |
| Cancelar com o arquivo a ~15 % | só no fim do arquivo; parcial fica até acabar | para em **8 ms**; nada sobra na pasta (nem `.partial`) |
| Pausar a ~9 % | só no fim do arquivo | para na hora (uma amostra de bytes escritos: 25 165 824 e igual 500 ms depois) |

`strace` (100 MiB): 13 × `copy_file_range(…, 8388608)` + 1 `ioctl(FICLONE)` = `EOPNOTSUPP` (ext4) e depois o `utimensat` dos metadados.
Teste: `tests/transfer/tst_copy_progress.cpp` (CTest `libfm-copy-progress`; ~800 MiB temporários, apagados; pula as fatias «no meio do arquivo» se o FS clona instantaneamente): RED sem o patch = as 6 fatias
«no meio do arquivo» (progresso, pausa, cancelar, cancelar durante pausa, cancelar sobrescrita, vários arquivos por byte); as fatias de equivalência (modo/data/xattr == `g_file_copy`, esparso, link, existente, EFBIG,
outro sistema de arquivos) passam com e sem o patch. Mutações: sem `g_file_copy_attributes` → 5 fatias de metadados falham; sem o portão de pausa → a pausa falha; sem `setCurrentFileProgress` → o progresso falha;
sem o `unlink` do parcial → nenhuma fatia falha (mutante equivalente: o chamador já apaga o destino quando a consulta prévia deu «não existe»; o `unlink` cobre só o caso «desconhecido»).
