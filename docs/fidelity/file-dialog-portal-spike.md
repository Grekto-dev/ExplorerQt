# Spike: backend de portal `FileChooser` do ExplorerQt — viabilidade medida

Data: 2026-11-30. Máquina: Linux Mint / Cinnamon (`XDG_CURRENT_DESKTOP=X-Cinnamon`), `xdg-desktop-portal 1.20.0+ds-2ubuntu1`, backends `xapp` e `gtk`, `dbus-daemon 1.14.10`.
Tudo foi medido numa **sessão privada** (HOME/XDG_*/TMPDIR/XDG_RUNTIME_DIR em `~/.hermes/cache/scratch/w31-portal-xPgB`, `dbus-daemon` próprio em socket próprio, barramento de sistema apontado para um socket inexistente, Xephyr em `:77`).
Nada foi escrito em `~/.config`, `~/.local` ou `/usr`; o `xdg-desktop-portal` da sessão real não foi tocado nem reiniciado. Scripts em `tools/portal-spike/`.

**Respostas curtas**

| # | Pergunta | Resposta medida |
|---|---|---|
| 1 | `.portal` em `~/.local/share/xdg-desktop-portal/portals/` é descoberto? | **NÃO** no 1.20.0 (lê só `/usr/share/xdg-desktop-portal/portals`). O §4.3 do projeto estava errado. Funciona via **`XDG_DESKTOP_PORTAL_DIR`** (variável de ambiente do serviço) |
| 1 | `~/.config/xdg-desktop-portal/portals.conf` vence o `x-cinnamon-portals.conf` do sistema? | **SIM**, e **substitui** (não mescla): é preciso copiar as chaves do arquivo do sistema |
| 2 | rota completa cliente → portal → backend → cliente | **FUNCIONA** (Python-Gio, `zenity` com `GTK_USE_PORTAL=1`, Qt 6.8.3 com `QT_QPA_PLATFORMTHEME=xdgdesktopportal`), com 1 armadilha séria (corrida no Qt, §2.4) |
| 3 | `~/.local/share/dbus-1/services/*.service` ativa o backend? | **SIM** no dbus-daemon privado; no real (`dbus-daemon` 1.14, não é dbus-broker) a doc do `dbus-daemon(1)` lista esse diretório (não alterei o real) |
| 4 | reversível? | **SIM**: poucos arquivos (+ symlinks gerados); o portal só relê a configuração **na partida** |
| 4 | quem faz o fallback se o backend falhar? | **NINGUÉM no portal**: usa **um só** backend por interface; falha = erro/`response 2` ou travamento. Fallback só se **o nosso backend** o fizer (delegar ao `gtk`) |
| 5 | apps que usam o portal sem configuração | **só Flatpak** com certeza; GTK3 só com `GTK_USE_PORTAL=1`; Firefox/Electron INCERTO |
| 6 | plugin `QPlatformTheme` | **desnecessário**: o tema `xdgdesktopportal` do Qt 6.8.3 chega ao backend; Qt 6.4.2/5.15 do sistema não têm esse plugin nem cabeçalhos privados |

---

## 1. Descoberta e escolha do backend (xdg-desktop-portal 1.20.0 instalado)

### 1.1 Ordem de busca do `portals.conf`: documentada vs. observada
Doc (`portals.conf(5)`, baixada de `flatpak.github.io/xdg-desktop-portal/docs/portals.conf.html`): por local (maior precedência primeiro) `$XDG_CONFIG_HOME`, `$XDG_CONFIG_DIRS`, `sysconfdir`, `$XDG_DATA_HOME`, `$XDG_DATA_DIRS`, `datadir`; em cada local procura `xdg-desktop-portal/<desktop>-portals.conf` e, se não houver, `portals.conf`.
Observado (`G_MESSAGES_DEBUG=all xdg-desktop-portal -v`, baseline sem nenhum arquivo meu):

```
XDP: Looking for portals configuration in '$XDG_CONFIG_HOME/xdg-desktop-portal/x-cinnamon-portals.conf'
XDP: Looking for portals configuration in '$XDG_CONFIG_HOME/xdg-desktop-portal/portals.conf'
XDP: Looking for portals configuration in '/etc/xdg/xdg-desktop-portal/x-cinnamon-portals.conf'   (… /etc/xdg-desktop-portal/…, $XDG_DATA_HOME/…, /usr/local/share/…)
XDP: Looking for portals configuration in '/usr/share/xdg-desktop-portal/x-cinnamon-portals.conf'
XDP: Preferred portals for interface 'default': xapp, gtk
XDP: Using portal configuration file '/usr/share/xdg-desktop-portal/x-cinnamon-portals.conf' for desktop 'x-cinnamon'
XDP: load portals from /usr/share/xdg-desktop-portal/portals
```
Com o meu `portals.conf` do usuário (`FileChooser=explorerqt;gtk;`): `Using portal configuration file '<cfg>/xdg-desktop-portal/portals.conf' for non-specific desktop`. **O arquivo do usuário vence o `x-cinnamon-portals.conf` do sistema** (a precedência é por *local* antes do nome específico do desktop). **O primeiro arquivo achado vence, sem mesclar**: com um `portals.conf` contendo só a linha do FileChooser, o `default=` some e o portal cai no mecanismo antigo `UseIn` (`Choosing xapp.portal for …Settings via the deprecated UseIn key`, `Choosing gtk.portal … as a last-resort fallback`). Logo o conf do usuário **tem de copiar** `default=xapp;gtk;` e `Secret=gnome-keyring;` do sistema.

### 1.2 Onde fica o `.portal`: o que **não** funciona e o que funciona
Cenário T1 (`explorerqt.portal` em `$XDG_DATA_HOME/xdg-desktop-portal/portals/` + `portals.conf` do usuário):
```
XDP: Preferred portals for interface 'org.freedesktop.impl.portal.FileChooser': explorerqt, gtk
XDP: load portals from /usr/share/xdg-desktop-portal/portals         <- só este diretório
XDP: Found 'explorerqt' in configuration for org.freedesktop.impl.portal.FileChooser
XDP: Requested explorerqt.portal is unrecognized
XDP: Found 'gtk' in configuration for org.freedesktop.impl.portal.FileChooser
XDP: Using gtk.portal for org.freedesktop.impl.portal.FileChooser (config)
```
T2 (`.portal` em outro diretório de `XDG_DATA_DIRS`): idêntico, **não descoberto**. Um `.portal` desconhecido é ignorado e o portal usa o **próximo** da lista (`gtk`), sem erro visível.
T3/T4 (`XDG_DESKTOP_PORTAL_DIR=<pasta>`, variável de teste do próprio portal; `strings /usr/libexec/xdg-desktop-portal` mostra `XDG_DESKTOP_PORTAL_DIR`): o portal passa a ler **`.portal` e `portals.conf` somente dessa pasta** (os `.conf` de `$XDG_CONFIG_HOME` e do sistema deixam de ser vistos; T3 sem conf na pasta caiu no `UseIn`):
```
XDP: Looking for portals configuration in '<pasta>/x-cinnamon-portals.conf'
XDP: Looking for portals configuration in '<pasta>/portals.conf'
XDP: load portals from <pasta>
XDP: Found 'explorerqt' in configuration for org.freedesktop.impl.portal.FileChooser
XDP: Using explorerqt.portal for org.freedesktop.impl.portal.FileChooser (config)
```
Conclusão: **sem root, a única forma achada de registrar um backend novo é definir `XDG_DESKTOP_PORTAL_DIR` no ambiente do serviço `xdg-desktop-portal`** (drop-in de usuário do systemd, §7) e popular essa pasta com symlinks dos `.portal` do sistema + o nosso + um `portals.conf`. Efeito colateral: enquanto a variável existir, `.portal` novos instalados por apt só aparecem após `refresh` (por isso o `ExecStartPre=-… refresh`).
Só o primeiro item da lista é usado: `explorerqt;gtk;` → `Using explorerqt.portal …`; o `gtk` **não** vira reserva em tempo de execução (provado em §4).

## 2. Backend fake + rota completa

`tools/portal-spike/fake_filechooser_backend.py` (Python3 + `gi`/Gio do sistema: `/usr/bin/python3 -c 'import gi'` → 3.48.2; `python3-dbus` 1.3.2 também existe; o `python3` do PATH é outro e **não** tem `gi`). Exporta em `/org/freedesktop/portal/desktop` a interface `org.freedesktop.impl.portal.FileChooser` (`OpenFile/SaveFile/SaveFiles` + propriedade `version`) e `org.freedesktop.impl.portal.Request.Close` no `handle`. A versão do **frontend** instalado é 4 (`gdbus … Properties.Get org.freedesktop.portal.FileChooser version` → `<uint32 4>`); a do backend (`impl`) exporto `1` (INCERTO se o gtk backend exporta outra: não introspectei).
Modos (arquivo `mode` lido a cada chamada): `ok`, `cancel`, `other`, `hang`, `slow:N`, `dbuserror`, `crash`, `delegate:<nome-dbus>`.
Cliente: `tools/portal-spike/portal_client.py` (assina `Response` no handle previsto antes de chamar, como o GTK).

### 2.1 Chamada completa com todas as opções (cliente Python)
```
CALLED handle=/org/freedesktop/portal/desktop/request/1_25/spike1796042604136
RESULT response=0 results={'uris': ['file:///tmp/portal-spike/x.txt']} elapsed=0.00
```
O que o backend registrou (JSON-lines; o portal acrescenta `modal`, `multiple`, `directory` e o `current_folder` chega com NUL):
```
OpenFile app_id='' parent_window='x11:0x4a00007' title='Abrir arquivo do spike'
 options: accept_label='Escolher' modal=true multiple=true directory=false
  filters=[['Texto',[[0,'*.txt'],[0,'*.[mM][dD]']]],['Imagens',[[1,'image/png']]]]
  current_filter=['Texto',[[0,'*.txt'],[0,'*.[mM][dD]']]]
  choices=[['enc','Codificação',[['utf8','UTF-8'],['l1','Latin-1']],'utf8']]
  current_folder=[47,104,111,109,101,…,115,0]  (= "/home/pedro/Documentos\0")
SaveFile  options: accept_label='Salvar' current_name='relatório.txt' current_file="/home/pedro/velho.txt\0" current_folder="/home/pedro\0"
SaveFiles options: files=[b"a.txt\0", b"b.txt\0"] current_folder="/home/pedro\0"
OpenFile  options: {directory: true}
```
O **frontend valida** `filters` (`Expected type 'a(sa(us))' for option 'filters'`) e exige `current_filter` presente em `filters` (`InvalidArgument: current_filter, if specified, must be present in filters list`): o backend nunca vê entrada inválida. `app_id` vem **vazio** para app não sandboxed (`Adding derived host app ''`).

### 2.2 Respostas e falhas (cliente → portal → backend)
| Modo do backend | O que o cliente recebeu |
|---|---|
| `ok` | `response=0 uris=[file://…/x.txt]` (SaveFile, SaveFiles e `directory` idem) |
| `cancel` | `response=1 results={'uris': []}` (o portal acrescenta `uris` vazio) |
| `other` | `response=2` |
| `dbuserror` (erro D-Bus no método) | `response=2`: o portal engole o erro |
| `slow:3` | `response=0` após 3,01 s (o portal não impõe prazo curto) |
| `hang` (nunca responde) | **sem resposta por 40,04 s** (limite do meu cliente); o portal não tem *timeout*; ao chamar `Request.Close` o backend recebeu `Request.Close`. **Sem fallback** para outro backend |
| `crash` (backend morre com a chamada pendente) | `response=2` imediato (`Backend call failed: Message recipient disconnected from message bus without replying`) |
| backend **ausente** (sem processo e sem `.service`) | `response=2` imediato (`The name …explorerqt was not provided by any .service files`) |
| `.service` com `Exec=/bin/false` ou binário inexistente | **a própria chamada `OpenFile` ao portal falha**: `DBUSERR …Spawn.ChildExited: Erro ao chamar StartServiceByName … exited with status 1` |
| `.service` com `Exec=/bin/sleep 300` (processo sobe e **nunca registra o nome**) | `OpenFile` ficou **sem retorno por >10 s** (prazo de método do meu cliente; `session.conf` tem `service_start_timeout=120000`). O portal **continuou respondendo** outras interfaces (`Settings.Read` em 7 ms). Tempo exato até o erro: **INCERTO** (medi >10 s; 120 s é o valor da config, não observado até o fim) |

### 2.3 Clientes reais
* **GTK3 (`zenity 3.44.2`) com `GTK_USE_PORTAL=1`**: `zenity --file-selection` → saída `/tmp/portal-spike/x.txt`, exit 0; `--save` idem (`current_name='novo.txt'`, `current_folder`); cancelar → exit 1. O backend recebeu `OpenFile title='Zenity via portal' options: accept_label='_OK' modal=false multiple=false directory=false filters=[['Texto',[[0,'*.txt'],[0,'*.md']]],['Todos',[[0,'*']]]]`. **Sem `GTK_USE_PORTAL=1` o zenity abriu o diálogo GTK próprio** (ficou aberto até o `timeout 5`, 0 chamadas ao backend).
* **Qt 6.8.3 (SDK do repo) com `QT_QPA_PLATFORMTHEME=xdgdesktopportal`** (`qt_open_test.cpp`): `QFileDialog::getOpenFileName/getOpenFileNames/getSaveFileName/getExistingDirectory` → o backend fake recebeu `OpenFile title='Abrir (Qt spike)' options: modal=true multiple=false directory=false filters=[['Texto ',[[0,'*.txt'],[0,'*.md']]],['Todos ',[[0,'*']]]] current_folder="/home/pedro\0"` e o app imprimiu `RESULT <x.txt>`; `SaveFile current_name='novo.txt'`; `directory=true`; `multiple=true`; cancelar → string vazia. (O Qt manda o nome do filtro com espaço final: `'Texto '`.)

### 2.4 ARMADILHA: corrida de `Response` no Qt 6.8, backend rápido demais trava o app
O `QXdgDesktopPortalFileDialog` do Qt (fonte `qxdgdesktopportalfiledialog.cpp`, v6.8.3) só assina `Response` **depois** de receber o handle da chamada. Com o backend respondendo em ~1 ms o sinal chega antes da assinatura e o app fica pendurado. Medido (8 execuções, `timeout 6 s`):

| latência do backend | respondeu | travou |
|---|---|---|
| instantânea (`ok`) | 1/8 | 7/8 |
| `cancel` instantâneo | 2/8 | 6/8 |
| 50 ms | 8/8 | 0 |
| 300 ms | 8/8 | 0 |
| `--min-reply-ms 150` (`ok` e `cancel`) | 8/8 e 8/8 | 0 |

O GTK3 (zenity) não sofre (assina antes). **Regra de projeto: nunca responder antes de ~150 ms**, inclusive nos caminhos de erro/cancelar (um diálogo real demora segundos; o risco é dos caminhos "falha rápida").
Outras duas peculiaridades do Qt: (a) ele lê `FileChooser.version` de forma **assíncrona** na partida; se o app abrir um diálogo antes do primeiro ciclo do event loop, cai no tema base (GTK3): o `qt_open_test` gira o loop 600 ms antes (`SPIKE_NO_WARMUP=1` desliga); (b) se a **chamada** `OpenFile` ao portal retornar erro D-Bus (ex.: `.service` quebrado), o Qt **cai para o diálogo do tema base** (código `failedToOpen`); se vier `response 2`, ele só rejeita.

## 3. Ativação por `.service`

**Sessão privada** (dbus-daemon próprio com o `session.conf` do sistema, `<standard_session_servicedirs/>`): com o backend parado, `$XDG_DATA_HOME/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` (`Exec=` com argumentos) foi usado pela primeira chamada:
```
RESULT response=0 results={'uris': ['file:///…/x.txt']} elapsed=0.05        # 1ª chamada: ativou o backend (0,05 s)
org.freedesktop.impl.portal.desktop.explorerqt  37746 fake_filechoose …      # processo ativado (busctl --user list)
RESULT response=0 … elapsed=0.00                                              # 2ª chamada, já ativo
… (idle-exit) …  busctl: explorerqt   (activatable)                           # voltou a "ativável"
```
O diretório `dbus-1/services` **não existia** quando o daemon subiu e foi criado depois: a ativação funcionou mesmo assim. `Exec` não passa por shell: caminho absoluto + argumentos separados por espaço.
**Sessão real (somente leitura)**:
* `dbus-daemon 1.14.10` (**não** é dbus-broker): `/usr/bin/dbus-daemon --session --address=systemd: --nofork --nopidfile --systemd-activation --syslog-only` (pid 1371).
* `man dbus-daemon`: diretórios padrão do barramento de sessão = `$XDG_RUNTIME_DIR/dbus-1/services`, **`$XDG_DATA_HOME/dbus-1/services` (padrão `~/.local/share`)**, `$XDG_DATA_DIRS/dbus-1/services`, `${datadir}`; "se achado em mais de um, **vence o primeiro**": um `.service` do usuário com o mesmo nome **sobrepõe** o do sistema (nunca usar o nome `…desktop.gtk`).
* O daemon real tem `XDG_DATA_DIRS=/home/pedro/.local/share/flatpak/exports/share:/var/lib/flatpak/exports/share:/usr/local/share/:/usr/share/:/var/lib/snapd/desktop` e **sem** `XDG_DATA_HOME` ⇒ vale o padrão `~/.local/share`. Hoje `~/.local/share/dbus-1` **não existe**.
* Com `--systemd-activation`, serviços **com** `SystemdService=` são iniciados pelo systemd; os sem esse campo (o nosso) são executados diretamente pelo dbus-daemon, **herdando o ambiente do daemon**, que (chaves lidas em `/proc/1371/environ`) só tem `XDG_DATA_DIRS`, `XDG_RUNTIME_DIR`, `DBUS_SESSION_BUS_ADDRESS`: **sem `DISPLAY`/`XAUTHORITY`**. O ambiente do gerenciador (`systemctl --user show-environment`) **tem** `DISPLAY`, `XAUTHORITY`, `XDG_CURRENT_DESKTOP`. Um backend com UI Qt/xcb precisa de `DISPLAY`: ou o `.service` usa `SystemdService=` com uma unit do usuário (como o gtk: `xdg-desktop-portal-gtk.service`), ou o backend importa o ambiente do systemd na partida. **INCERTO/NÃO TESTADO no sistema real.** (Meu teste privado funcionou porque o dbus-daemon privado herdou `DISPLAY=:77`.)
* `~/.config/systemd/user/` **já existe** (há units do usuário): o drop-in não cria diretório de topo novo.

## 4. Reversibilidade, reinício e coexistência

**Releitura**: o `xdg-desktop-portal` lê `portals.conf`/`.portal` **só na partida**. Teste: com o portal rodando em `explorerqt`, troquei a linha para `FileChooser=fakegtk;` **sem reiniciar**: a chamada seguinte ainda foi ao `explorerqt` (`…/x.txt`). Depois de reiniciar o portal (`xdg-desktop-portal -v -r`, equivalente privado do `systemctl --user restart`) foi ao `fakegtk` (`…/gtk.txt`; `Using fakegtk.portal for …FileChooser (config)`). `FileChooser=none` + reinício: a interface `org.freedesktop.portal.FileChooser` **desaparece** (`UnknownMethod`; `gdbus introspect | grep -c` → 0), então **`none` não serve de "desligar"**.
**Comando de reinício seguro (documentado, NÃO executado no sistema real)**: `systemctl --user daemon-reload && systemctl --user restart xdg-desktop-portal` (unit real: `Type=dbus`, `BusName=org.freedesktop.portal.Desktop`, `FragmentPath=/usr/lib/systemd/user/xdg-desktop-portal.service`, sem drop-ins). Um diálogo aberto naquele instante é abortado.

**Quem faz o fallback se o nosso falhar?** Medido: ninguém, no portal. Lista `explorerqt;gtk` ⇒ o portal usa **só o 1º que existe**; o `gtk` só entra se o `.portal` do 1º for **desconhecido** (arquivo ausente), nunca por falha/travamento em tempo de execução. Para apps GTK/Electron/Flatpak via portal: `crash`/ausente → `response 2` (o app mostra erro/cancelado); `hang` → o app **fica esperando sem prazo**; `.service` quebrado → erro ao abrir o diálogo. Só o Qt tem fallback próprio (§2.4b).

**Modo de falha seguro (implementado e testado no fake): wrapper que delega.** O `explorerqt --portal-backend` deve, ao receber `OpenFile/SaveFile/SaveFiles`:
1. tentar abrir o diálogo do ExplorerQt (processo-filho com prazo de partida, ex. 3 s);
2. se não conseguir (sem display, crash do filho, versão incompatível), **repassar a mesma chamada** ao `org.freedesktop.impl.portal.desktop.gtk` e devolver a resposta dele;
3. se nem isso, responder `response 1` (cancelar), **nunca ficar mudo**, sempre com ≥150 ms (§2.4);
4. repassar `Request.Close` ao filho/repasse.

Testes (modo `delegate:`): alvo `…fakegtk` → `response=0 uris=[…/gtk.txt] elapsed=0.16` (cliente Python) e via Qt `RESULT …/gtk.txt`; alvo inexistente `…nope` → `response=1` em 0,15 s, log `delegate-failed … ServiceUnknown`, e o Qt 8/8 sem travar. **Limites**: o delegado real (gtk) não foi exercitado; o repasse de `Close` ao alvo não está no protótipo; delegar ao `gtk` pressupõe `xdg-desktop-portal-gtk` instalado (hoje é; é o padrão do `x-cinnamon-portals.conf`).
Interruptor sem apagar arquivos: `portal-optin.sh off` (regera o `portals.conf` **sem** a linha do FileChooser ⇒ volta ao padrão do sistema, `gtk`) + reinício do portal.

## 5. Quais apps usam o portal nesta máquina sem configuração (fatos de pacote/ambiente)

Lido (somente leitura):
* `systemctl --user show-environment`: **`QT_QPA_PLATFORMTHEME=kde`** (+ `plasma-integration 5.27.11`, `KDEPlasmaPlatformTheme.so` no Qt5); `GTK_USE_PORTAL`/`GDK_DEBUG` **não** definidos.
* Qt do sistema: `libqt6gui6t64 6.4.2`, `libqt5gui5t64 5.15.13`; `platformthemes/` do Qt6 só tem `libqgtk3.so`; do Qt5, `KDEPlasmaPlatformTheme.so`, `libqgtk2.so`, `libqgtk3.so`; **nenhum `libqxdgdesktopportal.so`**. Teste: `qt_open_test_qt5` (Qt 5.15.13) com tema `xdgdesktopportal`/`kde`/`gtk3` → **0 chamadas** ao backend. O SDK 6.8.3 do repo **tem** `libqxdgdesktopportal.so`.
* Flatpak instalados (`flatpak list`): **Google Chrome**, Emote, Bottles, Packet, PeaZip, Mission Center. O metadado do Chrome Flatpak declara `QT_QPA_PLATFORMTHEME=xdgdesktopportal`. Que todo app Flatpak (GTK/Chromium) use o portal: **INCERTO** por app (de memória; é o desenho do Flatpak).
* **Firefox** 160.0.1 (deb Mint): `libxul.so` contém as preferências `widget.use-xdg-desktop-portal.file-picker`/`…open-uri` e `GTK_USE_PORTAL`; o **valor padrão** **INCERTO** (não achei no `omni.ja`; de memória, "auto: só em sandbox"). Não executei o navegador.
* **Electron**: `claude-desktop 6.28899.6` (deb) e `/opt/Antigravity`; uso do portal depende da versão do Electron e de flags (`--ozone-platform`, `GTK_USE_PORTAL`): **INCERTO**. (Incidente: ao tentar `antigravity --version` o app *abriu* sob o HOME privado e foi encerrado pelo timeout; nada foi escrito fora do scratch.)
* GTK3: **só com `GTK_USE_PORTAL=1`** (medido). GTK4: **INCERTO** (sem app de teste).
* Resumo: **sem configuração, só os apps Flatpak passam com certeza pelo portal** (talvez Firefox/Electron). Apps GTK/Qt nativos usam seus próprios diálogos. O backend de portal **sozinho não muda** o dia a dia do Cinnamon; cobre Flatpak e o que o usuário configurar (`GTK_USE_PORTAL=1`, `QT_QPA_PLATFORMTHEME=xdgdesktopportal` num Qt que tenha o plugin).

## 6. Qt: plugin `QPlatformTheme` (opção b) vs. portal

Números medidos: Qt6 do sistema **6.4.2** (`libQt6Gui.so.6.4.2`; **sem** `qt6-base-dev`/`qt6-base-private-dev`: `/usr/include/x86_64-linux-gnu/qt6` não existe), Qt5 do sistema **5.15.13** (`qtbase5-dev` instalado, **sem** `qtbase5-private-dev`: `find /usr/include -name qplatformtheme.h` vazio), SDK do ExplorerQt **6.8.3** (`.deps/Qt/6.8.3/gcc_64`, com cabeçalhos QPA em `include/QtGui/6.8.3/QtGui/qpa/`). A ABI do QPA muda por versão menor (doc `qpa.html`), logo um plugin compilado contra 6.8.3 não serve ao 6.4.2/5.15.13, e para estes faltam os cabeçalhos privados (não compila sem root). **Não existe plugin único.**
**Recomendação**: o portal **já cobre** os apps Qt **cujo Qt tem `libqxdgdesktopportal.so`** (provado com 6.8.3: `getOpenFileName` caiu no backend fake com filtros/pasta/título, §2.3). Os Qt 6.4.2/5.15 do sistema não têm o plugin nesta distribuição: não chegam ao portal e o plugin `QPlatformTheme` também não os alcançaria sem cabeçalhos privados. Conclusão: **plugin desnecessário** (descartar); apps Qt do sistema ficam fora de alcance (INCERTO se existe pacote que traga o plugin para 6.4.2/5.15: não consultei `apt-cache`).

## 7. Desenho recomendado do instalador opt-in (protótipo testado só em sandbox de arquivos)

`tools/portal-spike/portal-optin.sh` — comandos `status | install --exec "<cmd>" | refresh | off | on | uninstall`; **não** chama `systemctl` a menos que `PORTAL_OPTIN_SYSTEMCTL=1`. Arquivos criados (todos do usuário, exatamente estes):

| Arquivo | Conteúdo |
|---|---|
| `~/.local/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` | `[D-BUS Service]` `Name=org.freedesktop.impl.portal.desktop.explorerqt` `Exec=<abs>/explorerqt --portal-backend` (ver §3 sobre `DISPLAY`/`SystemdService`) |
| `~/.local/share/explorerqt/portal/explorerqt.portal` | `[portal]` `DBusName=org.freedesktop.impl.portal.desktop.explorerqt` `Interfaces=org.freedesktop.impl.portal.FileChooser;` `UseIn=none-explorerqt` (sem `UseIn` real, para o portal nunca escolher o nosso por herança) |
| `~/.local/share/explorerqt/portal/portals.conf` | cópia do `/usr/share/xdg-desktop-portal/<desktop>-portals.conf` (hoje `default=xapp;gtk;` e `Secret=gnome-keyring;`) **+** `org.freedesktop.impl.portal.FileChooser=explorerqt;gtk;` (o 2º item é só documentação: o portal usa 1) |
| `~/.local/share/explorerqt/portal/*.portal` (symlinks) | um por `/usr/share/xdg-desktop-portal/portals/*.portal` (4 hoje) |
| `~/.local/share/explorerqt/portal-state` | `on`/`off` + linha `Exec=` |
| `~/.config/systemd/user/xdg-desktop-portal.service.d/explorerqt.conf` | `[Service]` `Environment=XDG_DESKTOP_PORTAL_DIR=%h/.local/share/explorerqt/portal` `ExecStartPre=-<abs>/portal-optin.sh refresh` (o `-` ignora falha: se o ExplorerQt sumir o portal sobe do mesmo jeito; o `refresh` relê os `.portal` e o conf do sistema a cada partida) |

Fluxo: `install` cria os arquivos e regenera a pasta → o usuário (ou o instalador, **com confirmação**) roda `systemctl --user daemon-reload && systemctl --user restart xdg-desktop-portal`. `uninstall` remove exatamente esses arquivos (+ `rmdir` dos diretórios vazios) e pede o mesmo reinício. `off` = interruptor sem apagar. `status` lista `[x]/[ ]` por arquivo + estado.
Teste do protótipo (sandbox de arquivos, `HOME/XDG_*` privados): 0 arquivos → `install` criou 4 arquivos + 4 symlinks; `off` tirou a linha do FileChooser do conf gerado; `on` a devolveu; `uninstall` → **0 arquivos restantes**. A parte `systemctl`/drop-in **não foi exercitada** (não há systemd privado): **INCERTO** que o `Environment=` do drop-in chegue ao processo ativado (a unit do sistema é ativada via `SystemdService=`, então drop-ins valem: comportamento documentado do systemd, não testado aqui).
**O que o usuário vê**: nada muda até ligar; ligado, o diálogo de arquivo de Flatpak/apps com portal passa a ser o do ExplorerQt; desligar (`off` ou `uninstall` + reinício do portal) devolve o diálogo GTK. Se o ExplorerQt for desinstalado sem `uninstall`, o `.service` aponta para binário inexistente ⇒ `OpenFile` falha com `Spawn.ChildExited` (apps sem fallback ficam sem diálogo) ⇒ o pacote deve chamar `portal-optin.sh uninstall` no pós-remoção.

## 8. Riscos
1. **Serviço residente = ponto único de falha** para todos os apps via portal (hang sem prazo, §2.2). Mitigação: wrapper que delega ao `gtk`, prazo de 3 s de partida, resposta ≥150 ms, sonda de saúde no `status`.
2. **`XDG_DESKTOP_PORTAL_DIR` é uma variável de teste do portal** (não documentada para usuários): pode mudar em versão futura; ela **substitui toda** a configuração (o conf do sistema e do usuário deixam de valer) ⇒ o `refresh` precisa recopiar o conf do sistema a cada partida.
3. Corrida do Qt (§2.4) e `DISPLAY` no ambiente de ativação (§3).
4. O diálogo enxerga o disco inteiro e serve apps sandboxed: devolver só `file://`; para Flatpak, o portal precisa traduzir via `xdg-document-portal` (**INCERTO**, não testei Flatpak real).
5. Reiniciar o portal derruba diálogos em curso.
6. Atualização do sistema que troque `x-cinnamon-portals.conf`: o `refresh` recopia na próxima partida.

## 9. INCERTO / não provado
* Tempo exato do erro quando o processo ativado nunca registra o nome (medi >10 s; 120 s só pela config).
* Drop-in/`systemctl --user` reais (nada executado no sistema real).
* `DISPLAY` do backend ativado diretamente pelo dbus-daemon real; escolha entre `SystemdService=` e exec direto.
* Versão da interface `impl.FileChooser` exportada pelo `xdg-desktop-portal-gtk` (usei `1`).
* Uso do portal por Firefox/Electron/Chromium/GTK4 (só fatos de pacote).
* Flatpak real (document portal/`file://`); `parent_window` `x11:<XID>`/`wayland:` (não li «Window Identifiers»: só repassei `x11:0x4a00007`, que o backend recebeu intacto).
* Delegação ao `xdg-desktop-portal-gtk` real e repasse de `Close`.
* Pacote com `libqxdgdesktopportal.so` para o Qt 6.4.2/5.15 da distribuição.

## 10. Reprodução
`tools/portal-spike/`: `session.sh start|stop|env <scratch>` (Xephyr `:77` + dbus privado), `helper-startportal.sh`, `helper-startbackend.sh`, `fake_filechooser_backend.py`, `portal_client.py`, `qt_open_test.cpp`, `helper-qt-loop.sh`, `helper-mon.sh`, `helper-shot-during.sh`, `portal-optin.sh`. Os `helper-*` esperam `$S` (scratch) e uma cópia sem o prefixo `helper-` em `$S/bin`.
Fontes: `flatpak.github.io/xdg-desktop-portal/docs/` (`portals.conf`, `writing-a-new-backend`, `doc-org.freedesktop.impl.portal.FileChooser`, `doc-org.freedesktop.portal.FileChooser`), qtbase v6.8.3 (`qxdgdesktopportaltheme.cpp`, `qxdgdesktopportalfiledialog.cpp`, via raw.githubusercontent.com), `man dbus-daemon` local, logs `G_MESSAGES_DEBUG=all xdg-desktop-portal -v`.
