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

## Correção (exige mexer no libfm-qt: NÃO aplicada, falta aprovação; overlay 20-40 min)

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
