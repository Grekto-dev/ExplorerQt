# Chamadas síncronas que travam a abertura da janela (w19-trash)

## O defeito

Com um `gvfsd-trash` preso (um compartilhamento de rede morto em `/etc/fstab` com `x-gvfs-show`: o daemon fica em `cifs_wait_for_server_reconnect`
no kernel e nunca responde), `g_file_query_exists("trash:///")` nunca retorna. Duas chamadas assim rodavam na thread da interface, antes de qualquer janela:

1. `Settings::Settings` (`supportTrash_(Fm::uriExists("trash:///"))`), no construtor de `Application`, antes de `exec()`.
   Confirmado pela pilha de quem reproduziu: `main` -> `Application::Application` -> `Settings::Settings` -> `Fm::uriExists` -> `g_file_query_exists` ->
   `g_dbus_proxy_call_sync` -> `poll(timeout=-1)`.
2. `Fm::PlacesModel::createTrashItem` (libfm-qt, `placesmodel.cpp`), chamado pelo construtor do `PlacesModel`, que o painel lateral
   (`Fm::SidePane`) cria com **toda** `MainWindow`. Esta não aparecia no diagnóstico original e travaria do mesmo jeito mesmo com o item 1 corrigido
   (a janela é construída com `ui.setupUi`, antes de `show()`).

Os dois são do mesmo tipo: *uma pergunta ao VFS, feita de forma síncrona na thread da GUI, cuja resposta depende de um servidor que pode não existir.*

## Correção (classe do defeito)

| Peça | O que mudou |
|---|---|
| `Settings::supportTrash()` | Valor inicial `true` (ver "Por que `true`"), consulta numa thread própria (`startTrashProbe()`, iniciada por `Application` só na instância primária). A GUI só guarda um `QTimer` de 1,5 s, que cancela o `GCancellable` e mantém o valor provisório. Resposta tardia ainda é aplicada. `supportTrashResolved()` diz se houve resposta; `supportTrashChanged(bool)` é emitido quando ela difere do provisório. |
| `Application` | Liga `supportTrashChanged` a: esconder/mostrar `actionTrash` e rodar `MainWindow::updateFromSettings` em cada janela aberta (texto/dica de "Mover para a Lixeira"/"Excluir"). Janelas criadas depois leem o valor já corrigido. |
| libfm-qt `PlacesModel` (patch `0004-places-trash-async.patch`) | A consulta roda em thread do pool do GLib (`g_task_run_in_thread`). O construtor espera a resposta **no máximo 300 ms** (variável de condição): com o daemon saudável (alguns ms; ~100 ms na ativação a frio) a linha da Lixeira já está lá quando ele retorna, como antes (sem "pulo" no painel e sem mudar os testes que olham o painel logo após criar a janela); com o daemon preso o construtor segue depois de 300 ms e a linha entra quando (se) a resposta chegar. Modelo destruído no meio: `QPointer`. `setShowTrash(false)` antes da resposta a torna indesejada. Exige reconstruir o overlay (veja `patches/libfm-qt/README.md`). |
| Abas da sessão anterior (`Application::doLaunchFiles`) | `StartupGuard::unresponsiveNativePaths` faz um `stat()` de cada aba salva em threads separadas, com **um** orçamento comum de 1,5 s (variável de condição, sem polling); a aba que não responde é deixada de fora e a janela abre com as outras (ou na pasta atual). O lançador (`FileInfoJob` + laço aninhado) nunca mais espera por ela. |
| `kindFor` (ícone da barra de endereço) | O teste "é um link para a Home" (`QFileInfo::exists` + `canonicalFilePath`) só roda quando a tabela de montagens é conhecida e o caminho não está em montagem remota (`CrumbIO::isRemoteMountCached`). |
| `Application::cleanPerFolderConfig` | Não pergunta ao sistema de arquivos por pastas de montagem remota (ou sem tabela): "ausente" não é "inexistente"; as configurações dela ficam. |

### Por que `true` e não `false` como valor provisório

`useTrash()` devolve `false` quando `supportTrash_` é `false`, e então **Delete vira exclusão permanente**. Errar para esse lado perde dados. Errar para o
lado `true` custa pouco: `ExplorerFilePrompts::trashFiles` pergunta ao GIO `access::can-trash` de cada item, com orçamento
(`kInteractiveBudgetMs`, numa thread de trabalho), antes de chamar o libfm; item que não pode ir à Lixeira, ou resposta que não veio a tempo
(`TrashSupport::Unknown`), cai na pergunta "excluir permanentemente?" com Não como padrão, que já existia. O menu/a barra mostram "Mover para a Lixeira"
até a resposta chegar (fração de segundo num sistema saudável).

## Tabela de chamadas auditadas

"Bloqueia?" = pode parar a thread da GUI com uma montagem de rede morta (ou com o `gvfsd-trash` preso) no caminho de iniciar o aplicativo ou abrir
janela/aba. Linhas de `pcmanfm/` são as do commit que fecha o w19-trash.

| Chamada | Onde | Bloqueava? | Correção / situação |
|---|---|---|---|
| `Fm::uriExists("trash:///")` | `settings.cpp:57` antes do w19 (construtor de `Settings`) | **Sim** (causa do defeito) | Corrigido: consulta assíncrona, valor provisório, sinal (`Settings::startTrashProbe`). |
| `g_file_query_exists("trash:///")` | libfm-qt `placesmodel.cpp` (`createTrashItem`, no construtor; uma por janela) | **Sim** (travaria a `MainWindow`) | Corrigido: patch 0004 (thread do pool + callback). |
| `g_file_monitor_directory("trash:///")` | libfm-qt `placesmodel.cpp` (`addTrashItem`) | Só se o daemon aceitou a consulta e depois travou | Mantido, mas agora só depois de a consulta ter respondido "sim"; fora do construtor. |
| `g_volume_monitor_get()` / `_get_volumes()` / `_get_mounts()` | libfm-qt `placesmodel.cpp` (construtor), `explorercomputersource.cpp:275` | Não (lista em memória do monitor local + daemons de volumes, que não são o `gvfsd-trash`; não faz `stat` do ponto de montagem) | Documentado. Não verificado ao vivo com CIFS morto (sem `sudo` nem montagem de teste). |
| `g_file_query_filesystem_info_async` (espaço de cada unidade) | `explorercomputersource.cpp:134` | Não (assíncrono, com `GCancellable`) | Já correto. |
| `QStorageInfo` (espaço livre da barra de status) | `explorerfreespace.cpp:89` | Não (thread de trabalho com vigia que abandona a thread presa; teste `statusinfo-*`) | Já correto. |
| `lstat`/`realpath`/`stat`/`opendir` do breadcrumb | `explorerbreadcrumb.cpp:365,399,409` | Não (worker + vigia + tabela de montagens: não toca montagem remota) | Já correto. |
| `QFileInfo(path).isFile()` das dimensões de imagem | `explorerdetailspane.cpp` (`imageDimensions`, chamado na linha 844 numa thread de trabalho) | Não | Já correto. |
| `QFileInfo::exists` + `canonicalFilePath` (ícone da barra de endereço, a cada navegação) | `exploreraddressicon.cpp:138` (`kindFor`) | **Sim**: abrir/restaurar uma aba dentro de `/mnt/<morto>/...` parava a GUI no `stat` | Corrigido: só roda fora de montagem remota e com a tabela conhecida. |
| `QDir(g).exists()` por entrada de `dir-settings.conf` | `application.cpp:549` (`cleanPerFolderConfig`, ação "Limpar configurações de pastas", confirmada pelo usuário) | **Sim**, na hora da ação | Corrigido: pula montagem remota/tabela desconhecida e mantém a entrada. |
| `FileInfoJob` + `QEventLoop::exec()` do `BasicFileLauncher::launchPaths` | libfm-qt (usado por `Launcher::launchPaths`, que `doLaunchFiles` chama) | A janela só aparece depois que **todos** os caminhos respondem | Abas da sessão anterior: corrigido (`StartupGuard`). Argumentos explícitos da linha de comando (e o cwd, quando é um destino morto): **não alterado** — é o pedido do usuário; ver "Lacunas". |
| `QFileInfo(absolute).exists()` | `application.cpp:716` (`validateCliPaths`, só no processo da linha de comando) | Só se o usuário passou um caminho em montagem morta | Documentado (o shell faz o mesmo `stat`). |
| `QFileInfo::exists(literal)` | `application.cpp:778` (`normalizeTypedPath`, só quando o texto digitado tem espaços nas pontas) | Só para um caminho digitado em montagem morta | Documentado. |
| `QFileInfo(pathStr).isDir()` | `launcher.cpp:475` (`launchedPaths`, só com "arquivos recentes" ligado, depois de abrir um arquivo) | Só para um caminho em montagem morta que o usuário acabou de abrir | Documentado. |
| `Fm::uriExists("admin:///")` + `MountOperation::wait()` | `tabpage.cpp:1385,1390` (`canOpenAdmin`, ação "Abrir como administrador") | Sim, de propósito: espera a senha (polkit) do usuário | Documentado; não depende de `/mnt` nem do `gvfsd-trash`. A ação é explícita; o comentário original do trecho explica por que a consulta é síncrona. |
| `g_file_query_info(...)` da raiz de uma montagem local ("Propriedades" em Este Computador) | `tabpage.cpp:1454` | Só por ação explícita e só em unidade local (as de rede não oferecem Propriedades) | Documentado. |
| `mountOnStartup_`, `autoRun_`, `mountRemovable_` | `settings.cpp`; `application.cpp` (`initVolumeManager`, `autoMountVolume`, `onVolumeAdded`) | Não: são só chaves de configuração; as funções do gerenciador de volumes estão vazias | Documentado. |
| `QFileSystemWatcher` | `application.cpp` (`initWatch`) | Não: só existe sob LXQt e vigia `user-dirs.dirs` em `~/.config` | Documentado. |
| `g_unix_mount_points` / `g_unix_mounts_get` / `QStorageInfo::mountedVolumes()` | — | Não são chamados pelo aplicativo | — |
| `ExplorerFilePrompts::trashSupport` (`access::can-trash`) | `explorerfileprompts.cpp:556` | Não (thread de trabalho, orçamento; resposta que não veio = `Unknown`) | Já correto; é a rede de segurança do valor provisório. |
| `Fm::Folder` / `FolderModel` (listagem das pastas) | libfm-qt (`DirListJob`, thread de trabalho) | Não | Já correto. |

## Teste

`tests/startup/tst_startupblock.cpp` (CTest `startup-block`). O `gvfsd-trash` preso é simulado definindo `g_file_query_exists`/`g_file_query_info`
no próprio executável (as chamadas do libfm-qt e do aplicativo resolvem para elas): uma consulta a `trash:///` fica numa `QSemaphore` que o teste
libera (um vigia de 3,5 s a solta sozinha, para que a regressão apareça como atraso medido, não como CTest pendurado). Sem busy-wait.

- a `Application` é construída com o daemon preso: tem de levar < 1 s, `supportTrash()` provisório `true`, nenhuma consulta na thread da GUI;
- uma `MainWindow` abre e aparece em < 1 s; a Lixeira ainda não está no painel lateral; a resposta tardia "não" esconde `actionTrash`, troca o texto
  de Delete e emite o sinal;
- o `PlacesModel` é construído sem esperar, ganha a linha da Lixeira com a resposta "sim", não quebra se destruído com a consulta pendente e ignora uma
  resposta quando `setShowTrash(false)` veio antes;
- a sonda de `Settings` por gancho: orçamento vencido mantém o provisório e cancela a consulta; resposta tardia é aplicada; `Settings` destruído antes da
  resposta não deixa nada para trás; "Unknown" não muda nada;
- aba salva em montagem que não responde: a janela abre em < 3 s sem ela.

RED/GREEN medidos no w19-trash (o vigia é de 3,5 s; "ms" = tempo até o aplicativo estar de pé):

| Variante | Resultado |
|---|---|
| RED 1: `supportTrash_ = Fm::uriExists("trash:///")` de volta no construtor de `Settings` | `Application` levou **3513 ms** (vigia de 3,5 s da primeira versão do teste) para ser construída; os slots seguintes falham em cascata |
| RED 2: overlay sem o patch 0004 (o do `p6-integration`) | `MainWindow` levou **8047 ms** para abrir (= o vigia); `PlacesModel` levou **8001 ms** |
| RED 4 (daemon **real** preso, abaixo): o mesmo RED 1 | `Application` levou **25049 ms** (o timeout padrão de 25 s das chamadas D-Bus; o `poll(-1)` do diagnóstico original era a espera por esse timeout) e **terminou com `supportTrash_ = false`**: a Lixeira ficava desligada em silêncio e Delete virava exclusão permanente |
| RED 3: guarda das abas salvas desligada (`if(false && ...)`) | a aba da montagem morta é reaberta (`tabs` contém o caminho) |
| GREEN, daemon real preso | `Application` em 15 ms, `MainWindow` aberta em 350-780 ms depois do aquecimento, `gio info trash:///` confirmado preso (> 4 s) no mesmo processo de teste |
| GREEN | 9 slots (+1 que só roda no modo real), ~5 s no total; construção de `Application` e `MainWindow` em milissegundos, nenhuma consulta na thread da GUI |

### Reprodução com daemon real (sem root)

`tests/startup/hung_fuse_ns.py` entra num namespace de usuário e de montagem (`unshare -Urm`) e monta um FUSE cujo servidor **nunca responde**, nem
o `FUSE_INIT` (basta abrir `/dev/fuse` e montar com `fd=`; sem libfuse). Qualquer `stat()` no ponto de montagem trava, como num CIFS morto. O barramento de
sessão (e com ele o `gvfsd-trash`, que varre as montagens) é iniciado **dentro** do namespace: `gio info trash:///` passa a travar de verdade (confirmado:
`rc=124` com `timeout 8`). O CTest `startup-block-real-fuse` (`tests/startup/run_real_hung_fuse.sh`) roda o mesmo executável com `STARTUP_BLOCK_REAL=1` (sem a
simulação; só os slots que não precisam liberar o daemon) e sai com 77 (pulado) onde não há namespace de usuário ou `/dev/fuse`.

## Lacunas conhecidas

- Argumentos explícitos da linha de comando e o diretório atual apontando para uma montagem morta ainda esperam o `FileInfoJob` do libfm (sem janela até
  a resposta). Corrigir exigiria mudar `BasicFileLauncher::launchPaths` (libfm), fora do escopo.
- A primeira janela de uma sessão nova de D-Bus faz o GIO ativar os monitores de volume (udisks, goa, mtp...) de forma síncrona na thread da GUI
  (`g_volume_monitor_get()` no `PlacesModel`/Este Computador): 0,3 a 5 s conforme a carga, sem relação com a Lixeira (medido também sem o FUSE preso).
  Num login normal esses daemons já existem. O teste aquece a sessão antes de medir.
- `PlacesModel` cria o monitor de arquivos de `trash:///` (`g_file_monitor_directory`) na thread da GUI depois da resposta "sim"; se o daemon aceitar a
  consulta e travar em seguida, esse trecho ainda pode esperar.
- A consulta de `trash:///` não é refeita depois de um tempo esgotado (o valor provisório `true` vale até um aplicativo novo); a resposta tardia é aplicada.

## Recomendação (sistema, fora do código)

No `/etc/fstab`, `x-gvfs-show` faz o GVfs listar e vigiar o ponto de montagem (Lixeira por volume incluída). Para uma montagem de rede que fica
fora do ar: `x-gvfs-hide` (ou sem `x-gvfs-show`), `x-systemd.automount` + `x-systemd.idle-timeout=60` e `soft`/`echo_interval`/`nofail` nas opções do
CIFS, de modo que o kernel devolva erro em vez de esperar para sempre. Depois, `killall gvfsd-trash` (ou sair e entrar na sessão).
