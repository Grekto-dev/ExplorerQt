# Portal `FileChooser` do ExplorerQt (opt-in) — desenho final, comandos, limites

Autor: Grekto · lote FD-8 · ramo `phase8/w31-portal` · base: `docs/fidelity/file-dialog-portal-spike.md` (spike medido) e `docs/fidelity/file-dialog-design.md` §4.3/§6.
Convenção: **PROVADO** = há teste que roda e passa (nome entre crases) · **INFERIDO** = dedução minha · **INCERTO** = não verifiquei.

## 1. O que é e a decisão do usuário («A»)

Outros apps (Flatpak, GTK com `GTK_USE_PORTAL=1`, Qt 6.8 com o tema `xdgdesktopportal`, …) pedem o diálogo de abrir/salvar ao `xdg-desktop-portal`, e hoje quem responde é o backend GTK.
O ExplorerQt traz um backend que responde com o **diálogo do próprio ExplorerQt** (`explorerqt --file-dialog …`, contrato do §4.1 do projeto). Isto é **opt-in, desligado por padrão e reversível**:

| Quem | O quê | Onde |
|---|---|---|
| pacote `.deb`, ou `scripts/portal-system-files.sh` (`sudo` do usuário), ou os botões das Preferências (polkit, §10.1) | 2 arquivos **inertes** | `/usr/share/xdg-desktop-portal/portals/explorerqt.portal` e `/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` |
| pacote `.deb` | o backend | `/opt/explorerqt/libexec/explorerqt-portal` (ao lado de `libexec/explorerqt`) |
| **o usuário**, ao ativar (`explorerqt-portal --enable`) | **um** arquivo | `~/.config/xdg-desktop-portal/portals.conf` (ou `<desktop>-portals.conf`) com a linha `org.freedesktop.impl.portal.FileChooser=explorerqt;…` |

O pacote **não** tem script de manutenção, **não** instala `portals.conf`, nada em `/etc`, nenhuma unit do systemd (`verify-deb.sh` confere, §8).
Por que os 2 arquivos são inertes: o `xdg-desktop-portal` só usa um backend para uma interface quando um `portals.conf` o cita (ou, no mecanismo antigo, quando `UseIn=` casa com o desktop; veja §7.1). **PROVADO** `test_the_package_files_alone_are_inert_without_the_opt_in`: com os dois arquivos instalados e **sem** `portals.conf`, o `OpenFile` vai ao backend de referência e o nosso backend nem é ativado.

## 2. Uso (comandos)

```bash
# .deb: os arquivos de sistema já estão no lugar.
explorerqt-portal --status           # (o executável está em /opt/explorerqt/libexec/; use o caminho completo ou ponha-o no PATH)
/opt/explorerqt/libexec/explorerqt-portal --enable
systemctl --user restart xdg-desktop-portal   # ou encerre e inicie a sessão: o portal só lê a configuração na partida
/opt/explorerqt/libexec/explorerqt-portal --disable   # desfaz; depois, o mesmo reinício

# cópia rootless (~/.local/opt/explorerqt): um `sudo` SEU copia os 2 arquivos
~/.local/opt/explorerqt/current/share/explorerqt/portal/portal-system-files.sh install --prefix ~/.local/opt/explorerqt/current
~/.local/opt/explorerqt/current/libexec/explorerqt-portal --enable
```

* `--status [--json]` · `--enable` · `--disable` · `--forget` (apaga só o **nosso registro**, sem tocar no `portals.conf`) · `--backend` (o serviço; é o que o `.service` executa; padrão sem argumentos) · `--version`. `--json` para scripts. Códigos de saída: 0 feito/sem mudança, 1 recusado/erro, 2 uso.
* **Nada é reiniciado** pelo programa: a saída diz «encerre a sessão ou rode `systemctl --user restart xdg-desktop-portal`» (um diálogo aberto naquele instante é fechado). **PROVADO** `test_nothing_is_restarted_and_the_text_says_how` e `test_enable_restart_route_disable_restart_route` (sem reinício o portal em execução continua usando o backend antigo: o teste mede isso).
* `portal-system-files.sh install|remove|status [--prefix P] [--destdir D] [--yes]`: **imprime** o plano (comandos exatos), pergunta, e só então chama `sudo install -D -m 0644 -o root -g root …` / `sudo rm -f …`. Recusa sobrescrever/remover arquivo que não seja nosso (marca «Installed by ExplorerQt») ou que pertença a um pacote (`dpkg -S`), recusa links simbólicos e prefixos com espaço/aspas/`..`/`$`/`%`. Para a cópia rootless use o caminho **estável** `…/explorerqt/current` (as atualizações trocam o diretório atrás de `current`, não o caminho do `Exec=`).
  **PROVADO** (`portal/tests/test_system_files.py`, 10 casos) só com `--destdir` e com um programa que apenas registra argumentos no lugar do `sudo`. **Nunca rodei `sudo`.**
* API usada pela página das Preferências (§10): `pcmanfm/explorerportaloptin.h` — `Dirs::fromEnvironment()`, `status()`, `enable()`, `disable()`, `forget()`, `Result{outcome, code, detail, restartNeeded}` (códigos estáveis, nenhuma frase traduzível; `codeText()` só serve à linha de comando). QtCore apenas.

## 3. O que o usuário vê

* Antes de ativar: nada muda (nenhum processo novo, nenhum arquivo em `~`).
* Ativado + portal reiniciado: o diálogo de abrir/salvar dos apps que usam o portal passa a ser o do ExplorerQt. O backend sobe **junto com o portal** (o portal cria o proxy da interface na partida e isso ativa o serviço: **medido**, `test_activation_by_the_bus_without_display_in_the_environment`), fica residente e sai sozinho após 2 min sem pedidos; a próxima chamada o reativa.
* Se o diálogo do ExplorerQt não puder aparecer (§5), o usuário vê o diálogo do **GTK** (como antes de ativar) e, se nem esse existir, o app recebe «cancelado». Nunca silêncio.
* Desativado + portal reiniciado: o diálogo GTK volta; `~/.config/xdg-desktop-portal/portals.conf` volta **byte a byte** ao que era (ou desaparece, se fomos nós que o criamos).
* Pacote removido sem desativar: o `.portal` some e o portal usa o **próximo nome da lista** (`gtk`) — **PROVADO** `test_without_the_package_files_the_portal_falls_back_to_the_next_name`. Para desfazer à mão: apague a linha `…FileChooser=explorerqt;…` ou restaure `~/.local/state/explorerqt/portal-optin/original-portals.conf` sobre o `portals.conf`.

## 4. Opt-in: o que escreve, o que recusa

Fatos medidos (spike) que o código respeita: o `portals.conf` do usuário **substitui** o do sistema (não mescla); o portal só relê na partida; um `.portal` desconhecido faz o portal usar o próximo da lista.

1. **Qual arquivo o portal usa hoje** — ordem de busca de `portals.conf(5)`, confirmada aqui com 3 desktops (`Foo:X-Cinnamon:Bar`) lendo o log `xdg-desktop-portal -v`: para cada local `[$XDG_CONFIG_HOME, $XDG_CONFIG_DIRS…, /etc, $XDG_DATA_HOME, $XDG_DATA_DIRS…, /usr/share]`, primeiro `<desktop>-portals.conf` de cada desktop **na ordem de `XDG_CURRENT_DESKTOP`** (minúsculas), depois `portals.conf`; vale o primeiro que existe. **PROVADO** `test_search_order_of_the_module_equals_the_one_the_real_portal_logs` (a lista do módulo é igual à do portal real, e o arquivo escolhido é o mesmo).
2. **Alvo**: se o arquivo efetivo está no diretório do usuário, é **ele** que editamos (um `x-cinnamon-portals.conf` do usuário esconde o `portals.conf`: editar este não adiantaria); senão `…/xdg-desktop-portal/portals.conf`. **PROVADO** `test_user_desktop_specific_conf_is_the_target…`.
3. **Conteúdo novo** = cópia do arquivo efetivo do sistema (com `default=` e `Secret=`) + só a linha do FileChooser, que vira `explorerqt;<lista anterior>` (a anterior é a do próprio `FileChooser=`, ou a de `default=`, ou `gtk`): o 2º nome é a rede de segurança medida no spike. Arquivo que o usuário já tinha: editado **no lugar** (só a linha; comentários, ordem e outras seções intactos).
4. **Cópia de segurança antes de qualquer escrita** num arquivo que já existia: `~/.local/state/explorerqt/portal-optin/original-portals.conf` (modo 0600), relida e conferida por SHA-256 **antes** de gravar o novo; se não confere, nada é alterado. Registro `state.json` (0600): alvo, se existia, hash do original, **hash do que gravamos**, arquivo-base copiado e seu hash.
5. **Recusas** (nada é alterado): arquivos de sistema ausentes (`.portal`, `.service` ou o executável do `Exec=`), alvo é **link simbólico** (dotfiles gerenciados: substituir o link quebraria o esquema), alvo > 64 KiB ou ilegível, `FileChooser=none` (o usuário desligou o seletor), diretório `xdg-desktop-portal` que não é pasta, outra operação em curso (trava de arquivo), registro ilegível, e — o pedido principal — **arquivo alterado por outra pessoa depois da nossa gravação** (SHA-256 diferente do gravado: nem `--disable` nem `--enable` o tocam; `--forget` esquece o registro).
6. **Desligar** = devolver o original conferido (modo restaurado) ou apagar o arquivo/diretório que criamos; limpa o registro e a cópia. Registro obsoleto (o arquivo já voltou ao que era ou sumiu) é limpo sem tocar em nada.
7. Tudo é atômico (`QSaveFile`); o registro é gravado **antes** do arquivo (uma queda no meio vira «registro obsoleto», nunca uma mudança sem explicação). Uma operação que não muda nada não deixa nem diretório vazio.

**PROVADO** em sandbox de arquivos (`portal/tests/test_optin.py`, 30 casos): ciclo completo sem sobrar nada; conf pré-existente (restauração byte a byte e modo); conf alterada por terceiros (1 byte basta); dois desktops; conf do desktop do usuário que esconde o `portals.conf`; link simbólico; arquivo grande; `none`; sem conf de sistema; `.service` apontando para binário inexistente; cópia adulterada; idempotência; e que o `--status` não escreve. Sob `XDG_CURRENT_DESKTOP` com 2 valores os testes usam o arquivo do sistema do 2º.

## 5. O backend (`explorerqt-portal --backend`)

QtCore + QtDBus (sem widgets, sem libfm-qt): sobe em poucos ms e funciona sem display. Exporta `org.freedesktop.impl.portal.FileChooser` em `/org/freedesktop/portal/desktop` (métodos `OpenFile`, `SaveFile`, `SaveFiles`; **sem** a propriedade `version`: o backend GTK instalado também não a exporta — conferido com `busctl introspect`, somente leitura) e `org.freedesktop.impl.portal.Request.Close` no `handle` enquanto o pedido durar. Nome no barramento: `org.freedesktop.impl.portal.desktop.explorerqt`.

### 5.1 Mapeamento portal → `explorerqt --file-dialog` (por `argv`, nunca por shell)

| Portal | CLI | Notas |
|---|---|---|
| `OpenFile` / `directory` / `multiple` | `open` / `folder` / `open-multiple` | o cabeçalho `explorerfdcli.h` define o modo `open-multiple`; o enunciado deste lote falava em `--multiple`: **segui o cabeçalho** (muda numa linha em `buildArguments`) |
| `SaveFile` | `save` | |
| `title` | `--title` | controles/bidi viram espaço, máx. 512 caracteres |
| `current_name` | `--name` | só se for **um** componente válido (sem `/`, `.`/`..`, ≤ 255 bytes) |
| `current_folder` (`ay` + NUL) | `--dir` | só UTF-8 válido e absoluto |
| `current_file` (SaveFile) | `--dir` + `--name` | como o backend GTK, vence `current_folder`/`current_name` |
| `filters` `a(sa(us))` | `--filter "Nome (*.a *.b);;Outro (*)"` | glob → direto (descartados os com espaço, `;`, `(`, `)`); MIME → globs do `QMimeDatabase` (inclusive `image/*`); `;` no nome vira `,`; filtro sem nenhum padrão sai |
| `current_filter` | `--selected-filter` | pelo rótulo gerado |
| `accept_label` | `--accept-label` | máx. 64 |
| `parent_window` `x11:<hex>` | `--parent-xid N` **previsto, NÃO passado** | `kPassParentWindow=false` em `portalservice.h`: o CLI desta etapa não o implementa (o stub só reporta «não implementado»); troque para `true` quando o FD-5 o aceitar. Sob `EXPLORER_TEST_HOOKS` o teste liga com `EXPLORERQT_PORTAL_PASS_PARENT=1`. `wayland:` → nada. **PROVADO** `test_parent_window_is_passed_only_when_the_flag_is_flipped` |
| `modal` | — | o diálogo do CLI não tem como ser modal de outro processo sem o pai |
| `choices` | **delegado ao GTK** | fase 1: o diálogo não mostra combos/caixas. Qualquer `choices` não vazio delega (o portal não diz o que é «obrigatório»; devolver o valor inicial calado seria perder a escolha do usuário) |
| `SaveFiles` | **delegado ao GTK** | pasta + nomes: o fluxo não existe no diálogo, e sem confirmação de sobrescrever (nomes prontos) seria arriscado |

Resposta: `0` + `uris` (todas `file://`, percent-encoding de **todo** byte fora de `[A-Za-z0-9-._~/]`; vazias/ inseguras são recusadas), `current_filter` (a estrutura original do app, achada pelo rótulo devolvido) e `choices` vazio; `1` cancelar (com `uris: []`); `2` erro (excesso de diálogos, handle repetido). **PROVADO** `test_gio_open_file_full_route_with_every_option_mapped`, `test_save_file_maps…`, `test_directory_and_multiple_modes`, `test_current_filter_answer_follows_what_the_dialog_reports`, `test_hostile_file_names_are_percent_encoded_and_round_trip` (16 nomes: espaço, aspas, `#`, `%`, `?&`, `\n`, tab, acentos, `[]{}()`, `\`, `;`, 100×`é`, `/`, `%2F%00` literal; ida e volta por `urllib` **e** por `Gio.File.new_for_uri().get_path()`), `test_unsafe_paths_from_the_dialog_are_refused_and_delegated` (relativo, NUL, U+FFFD, surrogate solto), `test_non_utf8_bytes_and_non_json_never_reach_the_app`, `test_only_file_uris_even_if_the_dialog_returns_urls`.

### 5.2 Modo de falha seguro (fato 4 do spike: o portal não cai para o GTK sozinho)

Falhou em mostrar o nosso diálogo → **repassa a mesma chamada** (mesmo método, mesmos 5 argumentos, `Close` incluído) a `org.freedesktop.impl.portal.desktop.gtk` e devolve a resposta dele **como veio**; se isso também falhar → **cancelar** (`1`). Razões que delegam (no log do backend, sem caminhos nem nomes): `dialog-missing` (binário ausente), `no-display`, `dialog-start-failed`, `dialog-crashed`, `dialog-exit-N` (inclusive 2 = erro de uso), `bad-output:*` (JSON inválido, sem arquivos, número errado de arquivos, caminho inseguro), `output-too-big` (> 4 MiB), `choices`, `save-files`. Prazo: um diálogo aberto há **30 min** é encerrado e **cancelado** (não delegado: o usuário teve o diálogo à vista).
**PROVADO** `portal/tests/test_session.py::SafeFailureTests` (`test_missing_dialog_binary_delegates…` confere que o GTK falso recebeu título, filtros, `current_filter`, `multiple`, pai e pasta; `test_dialog_failures_each_delegate`; `test_reference_backend_absent_too_means_cancel_never_silence`; `test_hung_dialog_is_cancelled_by_the_deadline_and_killed`).

**`DISPLAY`/`XAUTHORITY`/`WAYLAND_DISPLAY`** (fato 6: o `dbus-daemon` que nos ativa não os tem): ordem = ambiente próprio → `systemctl --user show-environment` (prazo 1,5 s) → `/proc/<pid do backend gtk>/environ` (somente se o dono é o mesmo usuário; só leitura) → desiste e delega. Valores validados (`DISPLAY` `[A-Za-z0-9_.:/-]`, `XAUTHORITY` absoluto sem controles). **PROVADO** `DisplayTests` (5 casos, inclusive valores hostis e a ativação pelo barramento sem `DISPLAY`). O filho **não** herda `QT_QPA_PLATFORMTHEME`, `GTK_USE_PORTAL`, `QT_PLUGIN_PATH`, `QT_QPA_PLATFORM_PLUGIN_PATH` (senão o diálogo mandaria seus seletores de volta ao portal = a nós mesmos).

### 5.3 Resposta mínima de 150 ms (fato 5: o Qt 6.8 só assina `Response` depois de receber o handle)

**Toda** resposta — aceitar, cancelar, erro, recusa, delegação, `Close` — sai só quando já passaram ≥ 150 ms do recebimento (`QElapsedTimer` no recebimento; a espera é só o que falta). **PROVADO** `TimingTests` (medido no **cliente**: ≥ 150 ms em ok, cancelar, delegado após `exit2`/`crash`/`garbage`, cancelar sem backend de referência, e a recusa por excesso), e `test_the_answer_is_not_later_than_needed_when_the_dialog_is_slow` (diálogo de 0,5 s responde em < 1,2 s: sem atraso extra).

### 5.4 Limites contra app malicioso/lento

Máx. **4** pedidos vivos (diálogo ou chamada delegada); o 5º recebe `2` (após 150 ms) sem processo novo; **um** por `handle` (repetido → `2`, o primeiro continua); `Request.Close` encerra o filho (`SIGTERM`, `SIGKILL` após 1,5 s; o filho nasce com `PR_SET_PDEATHSIG` e em sessão própria) e, se delegado, repassa o `Close` ao GTK; o backend sai se o barramento de sessão some (sem órfãos: **PROVADO** `test_backend_leaves_when_the_session_bus_goes_away` e a checagem de processos depois da suíte). Saída do filho limitada a 4 MiB; ≤ 4096 arquivos; ≤ 64 filtros × 256 padrões. **PROVADO** `CloseAndLimitTests` (5 casos).
Sai sozinho após 2 min ocioso: primeiro **larga o nome** no barramento, espera 300 ms e só sai se nenhum pedido chegou nesse intervalo (senão reassume o nome) — **PROVADO** `IdleTests` (volta sob demanda com outro PID; um diálogo pendente o mantém vivo).

### 5.5 Nada de histórico

O backend não grava nada (nem recentes, nem lista de nomes, nem log com caminhos/títulos): só eventos em `stderr` (`accepted`, `cancel`, `delegating (motivo)`, …). **PROVADO** `test_no_history_or_recent_files_are_written`. O diálogo do CLI tem a própria regra (design §6.4).

## 6. Arquivos e CMake

`portal/` (`main.cpp`, `portalservice.*`, `portalconvert.*`, `CMakeLists.txt`, `tests/`) + **uma** linha `add_subdirectory(portal)` no `CMakeLists.txt` raiz; `pcmanfm/explorerportaloptin.{h,cpp}` (+2 linhas em `pcmanfm/CMakeLists.txt`; o mesmo `.cpp` é compilado pelo executável do portal, que não liga `pcmanfm-core`); `packaging/portal/{explorerqt.portal, …service.in}`; `scripts/portal-system-files.sh`; `scripts/{make-deb.sh, verify-deb.sh, portable_prefix.py}` (incluem o binário e os 2 arquivos).
`install(TARGETS explorerqt-portal)` → `libexec/`; `portable_prefix.py` o coloca em `<prefix>/libexec/explorerqt-portal` (RPATH `$ORIGIN/../lib`, símbolos separados, como o `explorerqt`) e os dois modelos + o script em `<prefix>/share/explorerqt/portal/`; `make-deb.sh` os põe em `/usr/share/…` (com `Exec=/opt/explorerqt/libexec/explorerqt-portal --backend`).

## 7. Decisões que tomei (confira)

1. **`UseIn=x-explorerqt-optin`** no `.portal`. O `UseIn` é o mecanismo **antigo**, usado só quando não existe nenhum `portals.conf` para o desktop. Com `UseIn=gnome` (como o gtk) o nosso backend **concorreria** com o gtk em desktops sem `portals.conf` e deixaria de ser inerte; sem a chave, não sei se o portal 1.20 aceita (INCERTO). Um nome que nenhum desktop usa mantém o arquivo inerte e aceito (o spike usou `none-explorerqt` e funcionou; aqui o portal real carregou este valor em todos os testes de sessão).
2. **Linha `explorerqt;<anterior>`** em vez de só `explorerqt`: se o pacote sumir, o portal usa o próximo (medido).
3. **`SaveFiles` e `choices` delegados** (acima). **`--multiple` do enunciado vs. `open-multiple` do cabeçalho**: segui o cabeçalho.
4. **Prazo**: 30 min → cancelar (não há protocolo de «janela apareceu» no CLI; um filho travado **antes** de abrir a janela deixa o app esperando até o prazo — INCERTO/limite, ver §9).
5. **Ativação**: sem `SystemdService=` e sem drop-in do systemd (o desenho do spike com `XDG_DESKTOP_PORTAL_DIR` foi **abandonado**: o `.portal` fica em `/usr/share`).
6. Não verifiquei quem chama o backend (qualquer cliente do barramento de sessão pode chamar o nosso nome, não só o portal): o pior caso é abrir ≤ 4 diálogos, o mesmo de qualquer app pelo portal.

## 8. Testes (todos em sandbox privado; nada de `~/.config`, `~/.local`, `/usr` ou D-Bus reais)

CTest (`.state/w31-run.sh '^portal-'`): `portal-optin` (30), `portal-system-files` (10), `portal-session` (53), e 4 de **mutação** (`portal-mutation-nodelay|nodelegate|nolimit|noclosekill`) que rodam a suíte de sessão com **uma** proteção desligada e exigem que os testes que a guardam **falhem** (`check_mutation.py`). Mais 3 testes novos em `tests/test_user_packaging.py` (conteúdo do `.deb`) e o `verify-deb.sh` com checagens novas (arquivos do pacote, conteúdo do `.portal`/`.service`, nenhum `portals.conf`/`/etc`/unit, nenhum arquivo fora do lugar, `explorerqt-portal --version/--status` do pacote extraído).
A sessão de teste (`portal/tests/portal_harness.py`): `dbus-daemon` com **config própria** (só o diretório de serviços do sandbox: nenhum backend real é ativado), o `xdg-desktop-portal` 1.20 **real** (`-v`), um backend de referência **falso** (`tools/portal-spike/fake_filechooser_backend.py`, nome `…desktop.gtk`), o diálogo **falso** (`portal/tests/fake_dialog.py`, parser estrito do contrato: opção desconhecida = saída 2), clientes Gio e `zenity` com `GTK_USE_PORTAL=1` (em Xephyr privado). Como o portal 1.20 só lê `.portal` em `/usr/share/xdg-desktop-portal`, o runner (`run_portal_tests.py`) entra num **namespace de usuário+montagem** (`unshare -Urm`) e faz `mount --bind` de uma pasta do sandbox sobre esse diretório: o mount morre com o namespace. Sem `unshare`/PyGObject/portal o teste termina **SKIPPED (77)**.
Ganchos de teste (`EXPLORERQT_PORTAL_DIALOG`, `…_MUTATE`, `…_MAX_DIALOG_MS`, `…_IDLE_MS`, `…_SYSTEMCTL`, `…_SYSROOT`, `…_PASS_PARENT`) só existem com `EXPLORER_TEST_HOOKS` (padrão em build de teste; `scripts/build.sh Release` desliga). **PROVADO** `test_a_release_build_ignores_every_test_switch`: um segundo alvo `explorerqt-portal-nohooks` não contém nenhuma dessas cadeias (`strings`) e, com as variáveis definidas, usa o caminho normal (delega ao GTK, ≥ 150 ms).
Mutação (suíte inteira, execuções reais): `nodelay` → 2 falhas (`test_every_kind_of_answer_waits_at_least_150_ms`, `test_at_most_four_dialogs…`); `nodelegate` → 14 falhas; `nolimit` → `test_at_most_four_dialogs_at_once_one_per_handle`; `noclosekill` → `test_close_escalates_to_sigkill_when_the_dialog_ignores_sigterm`. Mutação do opt-in (edição de uma linha no `.cpp`, depois restaurada): sem a comparação do hash, `test_modified_by_others_is_never_edited_by_disable_or_enable`, `test_modified_even_by_one_byte_is_detected_by_hash` e `test_stale_record_after_the_file_went_back…` falham (3 de 30).

## 9. INCERTO / não provado

* **Sessão real**: nada foi ativado, instalado ou reiniciado no sistema real; todas as medições são em sandbox com o portal 1.20 real e backends falsos. O **backend GTK real** nunca foi exercitado como destino da delegação (só o falso, que imita a assinatura confirmada por `busctl introspect`).
* **Qt 6.8 como cliente** (a razão dos 150 ms): `QtClientTests` (2) rodam o cliente do spike (`QFileDialog` estático, Qt 6.8.3 do SDK, tema `xdgdesktopportal`, plataforma `offscreen`) contra o portal real e o nosso backend: 8/8 respostas em abrir, cancelar e no caminho de falha rápida (sem display → resposta imediata do GTK falso), mais `getOpenFileNames`; nenhuma travada. **Mas** com a mutação `nodelay` esses dois testes **continuam passando** (8/8): neste PC a corrida do spike (7/8 travadas com um backend que responde em ~1 ms) não se reproduziu com o caminho delegado (alguns ms de ida e volta). Logo a regra dos 150 ms está provada pelos testes de tempo **no cliente** e pela medição do spike, **não** por um teste de Qt que falhe sem ela.
* **O diálogo real do CLI**: usei um falso. Não sei se o `explorerqt` aceitará `-style Fusion` (que o lançador `bin/explorerqt` antepõe) antes de `--file-dialog` — o `wantsFileDialog` varre o `argv`, mas o FD-5 não está pronto; valores que começam com `-` (`--title --json`) dependem de o parser do CLI tratar o próximo `argv` como valor (o falso trata). `--parent-xid`: ver §5.1.
* Filho **travado antes de mostrar a janela**: o app espera até 30 min (sem protocolo de prontidão); um `Close` do app o encerra.
* Padrões de filtro do portal são **sensíveis a maiúsculas** (`*.[iI][cC][oO]`); passamos o glob adiante, mas o diálogo compara sem diferenciar e **pode não entender colchetes**.
* Apps que realmente usam o portal sem configuração: só Flatpak/Snap com certeza (spike §5); Firefox/Electron/GTK4/Chromium **INCERTO**. Flatpak real e o `xdg-document-portal` (as `file://` que devolvemos viram caminhos do documento portal?) **não** foram testados.
* Sistema de arquivos do rootless sem o executável: o `.service` apontaria para o nada (o spike mediu que então a **chamada** ao portal falha com `Spawn.ChildExited`); `--status` avisa e `--enable` recusa, mas depois de ativado, apagar `~/.local/opt/explorerqt` sem `--disable` deixaria os diálogos via portal quebrados até `portal-system-files.sh remove`. Não repeti essa medição.
* Atualização do sistema que troque o `x-cinnamon-portals.conf` depois de ativar: nossa cópia fica velha (o `--status` avisa `baseSourceChanged`; desligar e ligar recopia).
* `XDG_CURRENT_DESKTOP` com valores em caixa mista é minusculado como o portal faz; outras convenções (`:` vazios) tratadas como ausentes — não testei contra o portal.

## 10. Página das Preferências «Usar este diálogo em outros aplicativos» (lote FD-9)

`pcmanfm/explorerportalpage.{h,cpp}` (classe `ExplorerPortalPage`), montada por `PreferencesDialog::initPortalPage()`; testes em `tests/portalprefs/tst_portalprefs.cpp` (CTest `portalprefs-dpr-1` e `portalprefs-textfit-dpr{1,1.5,2}-font{1,1.2,1.5}`).

**Onde fica e por quê.** Item próprio da lista, «Outros aplicativos», **logo depois de «Idioma / Language»** (a página de Idioma, da onda 29, é o modelo: escrita em código, age na hora, não passa por OK/Cancelar). Escolhi página própria e não uma seção da página «Avançado»: a opção tem estado (arquivos do sistema / programa / ligado), um comando para copiar e dois avisos que aparecem conforme o caso, e o «Avançado» já é uma lista de caixas soltas do libfm. O título do grupo é o pedido: «Usar este diálogo em outros aplicativos». A página é um `QScrollArea` (sem moldura): em fonte 150 % / DPR 2 ela rola em vez de alargar a janela (o conteúdo de área rolável é isento do corte por ancestral no `textfit`, mas **cada texto continua auditado contra o próprio retângulo**).

**O que a página mostra (tudo vem de `ExplorerPortalOptIn::status()`, lido na primeira vez que a página aparece e depois de cada ação):**

| Linha | Valores | Origem |
|---|---|---|
| Arquivos do sistema | `instalados` / `incompletos` / `não instalados` | `Health::portalFile` + `serviceFile` |
| Programa do portal | `encontrado` / `não encontrado` (o caminho vai no tooltip) | `Health::backendExecutable` |
| Estado | `desativado` / `ativado` / `ativado, mas o arquivo foi alterado por outro programa (…)` / `o registro … está ilegível` | `Status::mode` / `problem` |
| Arquivo que será alterado | caminho (LTR, texto simples, selecionável só com o mouse) | `Status::targetConf` |

Botão **Ativar** (habilitado só com os arquivos do sistema e o programa presentes) ou **Desativar** (sempre habilitado quando há opt-in nosso, mesmo com o pacote removido). A ação é na hora (como Idioma): `enable()` / `disable()` com `Dirs::fromEnvironment()`. **Nada** é gravado ao abrir a página, ao fechar, ao dar OK/Aplicar; **nada** vai para `Settings` (o estado é só o registro do módulo). Texto da página: opcional, reversível, vale só para apps que usam o portal de arquivos (Flatpak; apps GTK/Qt com o portal ativo), «não dá para garantir de antemão que um aplicativo específico use o portal»; sem promessa de Firefox/Electron/Chromium (INCERTO, §9).

**Arquivos do sistema ausentes** (instalação em `~/.local/opt/explorerqt` sem o `.deb`): aparece o grupo «Arquivos do sistema» com o **comando exato** `<prefixo>/share/explorerqt/portal/portal-system-files.sh install --prefix <prefixo>` (caminho real do script instalado, deduzido de `applicationDirPath()/..`; se existe `<pasta-pai>/current` apontando para o mesmo diretório usa-se o **caminho estável `current`**, como o §2 recomenda) e **Copiar comando**. O programa **nunca roda `sudo`** e nunca executa o script (que mora em `~/.local/opt`, gravável pelo usuário): mostra e copia o comando. Desde o §10.1 a página também tem os botões **Instalar/Remover arquivos do sistema**, que pedem a senha pela janela gráfica do sistema (polkit); o comando copiável continua como alternativa e plano B. Sem script ao lado do programa (build de desenvolvimento) ou com prefixo que o script recusa (espaço, aspas, `..`): texto honesto, **sem** comando inventado e sem botão de copiar. Arquivos presentes mas `Exec=` apontando para programa inexistente: «o programa do portal … não foi encontrado» + o mesmo comando (o script refaz o `.service` do caminho certo).

**Depois de ativar ou desativar:** grupo «Reinício do portal» com «encerre e inicie a sessão ou rode `systemctl --user restart xdg-desktop-portal`», **Copiar comando**, e a frase de que o ExplorerQt **não** reinicia o portal (um diálogo aberto naquele instante seria fechado). O aviso pertence à ação feita **naquela** janela: reabrir as Preferências o esconde (o estado «ativado» continua à vista).

**Recusas e erros** (`Result::outcome` Refused/Error/NoChange com aviso): `ExplorerMessageBox` do app (gravidade Aviso/Crítico/Informação, botão OK), título «Usar este diálogo em outros aplicativos», **`Qt::PlainText`** no texto e no detalhe, nomes de arquivo por `explorerSafeText` (linha a linha; RLO/controles viram U+FFFD); o rótulo do caminho também é texto simples sem interação com links. Cada código tem frase própria em linguagem simples e termina dizendo se algo foi alterado («Nada foi alterado.» / «o arquivo original não foi perdido»); `modified-by-others` e `state-corrupt` dizem o comando para esquecer o registro (`<backend> --forget`). Correção no módulo deste lote: um lock que **não pôde ser criado** (sem permissão na pasta de estado) agora é `state-write-failed` («não foi possível gravar o registro … nada foi alterado»), e não «busy» (que esperava 3 s e dizia «outro processo»).

**Teclado, tema, DPR, fonte, RTL.** Tab: o botão Ativar/Desativar, depois o Copiar comando de cada grupo visível (a `QScrollArea` não tem parada própria e rola até o botão focado; botão desabilitado é pulado, então com arquivos ausentes a primeira parada é o «Copiar comando»); Espaço ativa. Os textos de caminho/comando **não** são paradas de Tab (o botão copiar é o caminho acessível); eles quebram linha (não elidem) para mostrar sempre o texto exato. Claro/escuro: o teste mede contraste ≥ 4,5:1 de cada rótulo e botão em captura de pixels, nos 6 estados. DPR 1/1,5/2 × fonte 100/120/150 %: `textfit` (`Audit`) em cada estado, sem «limitado pela tela». RTL: a página espelha; caminho e comandos têm `layoutDirection=LeftToRight` (texto latino não é reordenado pelo parágrafo espelhado). **Capturas** em `.state/w31-shots/` (não commitar).

**Prova (RED→GREEN, mutações reais).** Ver o relatório do lote: cada proteção desligada por uma edição de uma linha derruba pelo menos um teste (verificação de SHA-256 do módulo, restauração, `PlainText`, `explorerSafeText`, texto copiado, botão habilitado sem arquivos, aviso de reinício, caminho `current`, quebra de linha do `textfit`, direção do comando em RTL, gravação ao abrir a página).

**INCERTO / não provado aqui:** textos em outros idiomas (`.ts` serão regenerados no FD-6; as frases estão em `tr()` com o português como fonte); o aspecto sob o tema nativo do desktop e o diálogo em sessão real (testei só offscreen, DPR 1–2); quem usa o comando no terminal só vê o estado novo ao reabrir as Preferências (com os botões do §10.1 a página se atualiza sozinha); em janela pequena a página rola e o comando fica abaixo da dobra no tamanho padrão do diálogo (rolável por teclado e mouse).


## 10.1 Instalar / remover os arquivos do sistema pela página, com a senha do polkit (lote FD-9b)

Pedido do usuário: «em vez de ter que rodar o comando manualmente, não dá pra ele chamar aquela tela pra eu digitar a senha, assim como pra acessar pastas root?». As pastas de administrador já abrem por `admin://` (gvfs + polkit); aqui o mesmo agente de senha do sistema (o Cinnamon registra o agente polkit na shell) é usado por `pkexec`.

**Código:** `pcmanfm/explorerportalelevate.{h,cpp}` (QtCore; `Job` = um `QProcess` assíncrono; `render()`, `contentIsAcceptable()`, `inspect()`), botões e estados em `explorerportalpage.cpp`. Testes: `tests/portalprefs/tst_portalprefs.cpp` (slots do polkit), `tests/test_portal_elevation.py` (CTest `portal-elevation-contract`).

### Desenho de segurança (o que foi decidido e por quê)

1. **Só binários do sistema, por caminho absoluto, nunca um arquivo que o usuário comum possa escrever.** O script `portal-system-files.sh` e o `explorerqt` da cópia rootless ficam em `~/.local/opt`: trocar um deles entre o clique e a senha daria root a qualquer processo do usuário (a janela do polkit só mostra o comando que foi pedido). Por isso o programa elevado é **`/usr/bin/sh`** com um texto **constante** (instalar) ou **`/usr/bin/rm`** (remover); o texto constante só chama `/usr/bin/{mktemp,install,grep,rm}`.
2. **Uma senha, não duas.** `pkexec` usa a ação `org.freedesktop.policykit.exec`, que a política padrão autentica a cada chamada (sem cache), então duas chamadas = duas senhas. Um `install` não grava em dois diretórios; logo, a instalação é **um** `pkexec /usr/bin/sh -c '<texto fixo>' …`. Avaliei as duas formas: (a) dois `pkexec install`: janela com comando curto e legível, porém duas senhas e `install` lê a origem **como root** num diretório do usuário; (b) um `sh -c` com texto constante e conferência no lado root: comando mais comprido na janela, **uma** senha e a conferência abaixo. Escolhi (b). Remover é `pkexec /usr/bin/rm -f -- <os 2 caminhos fixos>` (uma senha, comando curto).
3. **O conteúdo não é «inerte» até ser conferido por quem tem poder.** O app renderiza os 2 arquivos num diretório temporário `0700` (`QTemporaryDir`, arquivos `0600`, apagado ao fim) e os confere antes de pedir a senha. Mas o usuário (ou um processo dele) pode, **enquanto a janela de senha está aberta**, trocar um deles por um *link* para `/etc/shadow` (o root copiaria um segredo para um arquivo legível por todos em `/usr/share`) ou por um `.service` com outro `Exec=`. Por isso o texto constante: (i) copia cada origem **uma única vez** para um diretório `0700` do próprio root (`mktemp -d` + `install -m 0600`); (ii) só lê as **cópias**; (iii) exige o marcador `Installed by ExplorerQt`, que **toda** linha seja uma das esperadas (comentário; `[portal]`, `DBusName=…`, `Interfaces=…FileChooser;`, `UseIn=x-explorerqt-optin`; `[D-BUS Service]`, `Name=…`, `Exec=/… --backend`), que haja **uma só** linha `Exec=` e que ela seja **exatamente** `Exec=$3/libexec/explorerqt-portal --backend`, com `$3` = o prefixo que o app pôs no `argv` (revalidado em shell: `case` recusa tudo fora de `[A-Za-z0-9_./-]`, `..` e vazio); (iv) só então grava os 2 destinos **fixos** com `install -D -m 0644 -o root -g root`. Falhou qualquer passo: saída 3, **nada** gravado. O app aplica as mesmas regras (`contentIsAcceptable()`, mais estrita nos comentários) antes de pedir a senha; o teste `theRootScriptAndTheAppAgreeOnWhatAPrefixIs` roda o texto real contra 14 prefixos e confere que shell e app concordam.
4. **Prefixo** = a regra do script (absoluto, `[A-Za-z0-9_./-]`, sem `..`, sem espaço), com `\A…\z` (um `$` aceitaria `\n` no fim). Espaço, `..`, aspas, `$`, `;`, `%`, tab, quebra de linha, RLO, acento, relativo e vazio são recusados **antes** de elevar (a página nem mostra o botão) e de novo pelo shell do root. Para uma cópia atrás de `…/current` usa-se o caminho estável, como no comando copiável.
5. **O argv elevado**, exato (instalar): `pkexec --disable-internal-agent /usr/bin/sh -c '<kInstallScript>' explorerqt-system-files <tmp 0700>/explorerqt.portal <tmp 0700>/org.freedesktop.impl.portal.desktop.explorerqt.service <prefixo>`; remover: `pkexec --disable-internal-agent /usr/bin/rm -f -- /usr/share/xdg-desktop-portal/portals/explorerqt.portal /usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service`. `--disable-internal-agent`: sem agente gráfico o `pkexec` **falha** (127) em vez de abrir um prompt de texto no terminal que lançou o app. Nenhuma ação polkit própria (uma instalação rootless não pode instalar política em `/usr`); nada do ambiente entra no comando; o app nunca vê nem guarda a senha.
6. **Confirmação antes de elevar** (`ExplorerMessageBox`, texto simples, **Cancelar é o padrão** e Esc): lista exatamente os 2 arquivos de `/usr/share`, diz que são inertes e não ligam nada sozinhos, que Ativar continua um clique, e avisa que a janela de senha mostrará o comando fixo do sistema (`/usr/bin/sh`). Cancelar na caixa = `pkexec` não é chamado e nem o diretório temporário é criado.
7. **Remover** só remove arquivo com o marcador `Installed by ExplorerQt` que **não** esteja na lista do pacote (`/var/lib/dpkg/info/explorerqt.list`; os arquivos do `.deb` têm o mesmo marcador) e não seja *link*; se algum dos dois é de outro, link ou do pacote, o botão nem aparece e um clique forçado não chama o `pkexec`. Só aparece quando algum dos dois existe. Se a opção está **ativada**, a página recusa remover: avisa que os outros aplicativos ficam sem diálogo (o spike mediu: o portal procura o ExplorerQt, não o encontra e não cai para outro backend) e oferece **Desativar primeiro** (Cancelar é o padrão); depois de desativar, o usuário clica Remover de novo.
8. **Ativar continua do usuário.** Depois de instalar o app **não liga a opção**: o botão Ativar (sem root, grava só o `portals.conf` do usuário) e o aviso «encerre a sessão ou rode `systemctl --user restart xdg-desktop-portal`» continuam; o app **não** reinicia o portal.

### Ciclo de vida

Um `QProcess` por vez (`Job`), nunca no fio da interface; Instalar/Remover/Ativar ficam desabilitados enquanto a caixa de confirmação está aberta ou o processo roda, e o próprio *slot* recusa uma segunda execução (clique duplo, botão reabilitado à força). Enquanto espera a senha aparece **Cancelar o pedido** (SIGTERM no `pkexec`: ele é *setuid*, mas o uid **real** é o do usuário, então o usuário pode sinalizá-lo, como Ctrl-C no terminal); sem resposta em 10 min o pedido é cancelado. Fechar a página/Preferências com o processo rodando para o `pkexec` (SIGTERM, depois SIGKILL em 1,5 s) sem emitir sinais e apaga o diretório temporário: sem processo órfão nem ponteiro solto. Se o texto constante já tinha começado no root quando o pedido foi interrompido, ele termina sozinho (milissegundos); a página relê o estado e mostra o que existe.

| Resultado | Texto da página |
|---|---|
| 0 | «Concluído: os arquivos do sistema foram instalados/removidos…» (confere o estado relido; se não bate: «Falhou: … não aparecem como esperado») |
| 126 (cancelou / não autorizado) | «Cancelado: a senha não foi dada ou o sistema não autorizou. Nada foi alterado.» |
| 127 (sem agente de autenticação) | «Falhou: o sistema não abriu a janela de senha …» + o comando copiável |
| `pkexec` ausente | botões escondidos + texto + comando copiável; se não inicia: «Falhou: não foi possível iniciar o pkexec…» |
| 3 (conteúdo trocado) | «Falhou: o conteúdo dos arquivos mudou antes de ser gravado; … o administrador não gravou nada.» |
| outro | «Falhou (código N). O estado acima mostra o que existe agora.» + 1ª linha do stderr (texto limpo) |
| Cancelar o pedido / 10 min | «Cancelado: o pedido foi interrompido / ninguém respondeu a tempo…» |

Depois de qualquer resultado a página relê o estado **sozinha** (Arquivos do sistema, Programa do portal, botões); o grupo «Arquivos do sistema» fica visível enquanto houver texto de resultado. Os textos de andamento usam `...` e não `…` (o `textfit` trata `…` no meio do texto como elisão não declarada).

### Provas (nenhum `pkexec`/`sudo` real foi executado)

`Environment::elevator` (só com `EXPLORER_TEST_HOOKS`; `explorerportalpage.cpp` o lê em **um** lugar, dentro de `#ifdef`, e nada lê o ambiente: `tests/test_portal_elevation.py`) troca o `pkexec` por um **substituto** que grava o `argv` completo, o modo do diretório temporário e o conteúdo dos 2 arquivos; no modo «run» ele roda o **mesmo** texto constante / `rm` contra uma raiz de sandbox (`/usr/share` → `<raiz>/usr/share`, sem `-o root -g root`), e com um «swap» troca um arquivo depois da confirmação. Cobrem: argv exato e só binários do sistema (nenhum `.local/opt`), diretório `0700`, conteúdo certo sem `@`, estado relido sozinho, árvore antes/depois idêntica fora dos 2 destinos, Ativar não é acionado, Cancelar/Esc/Enter na confirmação não chamam o `pkexec`, clique duplo = 1 chamada, cancelar o pedido, fechar a página com o processo rodando, 126/127/outro/falha ao iniciar, `pkexec` ausente, prefixo hostil recusado antes de elevar, modelo adulterado recusado, 6 trocas depois da confirmação (link para segredo, outro prefixo, linha extra, `UseIn=gnome`, sem marcador) sem nada gravado, remover só o que é nosso, opção ativada → aviso. As mutações rodadas estão no relatório do lote (programa elevado em `~/.local/opt`, prefixo hostil aceito, sem conferência no app, sem conferência no root, sem guarda de reentrância, remover qualquer arquivo, sem aviso com a opção ligada, confirmação com «Instalar» como padrão, diretório temporário legível por outros, sem releitura do estado, arquivos do pacote removíveis, instalar por cima de arquivo de outro, fechar a página deixa o processo).

**INCERTO / não provado:** o agente polkit do Cinnamon **não foi exercitado** (nenhum `pkexec` real foi rodado): que a janela apareça, o texto exato que ela mostra para `/usr/bin/sh`, e o que o agente faz quando o pedido é interrompido com a janela aberta; os códigos 126/127 do `pkexec` real seguem o enunciado e o `man pkexec`; que a ação `org.freedesktop.policykit.exec` peça a senha a cada vez (sem `auth_admin_keep`) é a política padrão, não foi lida aqui; a política local pode negar `pkexec` a quem não é administrador. Plano B sempre à vista: o comando copiável.
