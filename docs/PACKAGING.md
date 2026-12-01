# Empacotamento e publicação (Release, `.deb`, GitHub, instalação estável)

Esta página reúne a receita **Release**, o pacote `.deb`, o workflow do GitHub e a instalação estável sem worktree.
O que foi provado aqui e o que só o runner do GitHub pode provar está em «Prova e limites» no fim.

## 1. Receita Release

```bash
./scripts/build.sh Release \
    --overlay-prefix .state/libfm-overlay-release --build-dir .state/build-release --install-dir .state/install-release
# opções: --no-heavy-tests (já implícito em Release), --targets "explorerqt tst_a tst_b" (só estes alvos), --reuse-overlay
# EXPLORERQT_JOBS=N controla o paralelismo (padrão 2); no CI = nº de núcleos.
```

- **Flags:** `-O2 -DNDEBUG` e nada mais (sem `-g`), explícitos em `CMAKE_C/CXX_FLAGS_RELEASE` do app **e** da libfm-qt (não dependem do padrão `-O3` do CMake).
  O app não leva símbolos de depuração; o montador do prefixo ainda separa/remove o que sobrar (`strip --strip-unneeded`) e o `.deb` sai com `--without-debug`.
- **Sem ganchos de teste:** em `Release` o `build.sh` liga `-DEXPLORER_TEST_HOOKS=OFF` (o gancho do download dos ícones do Windows nunca vai num binário distribuído)
  e `-DENABLE_HEAVY_TRANSFER_TESTS=OFF` (o teste de 2 GiB que o script do overlay roda no fim também é pulado: `LIBFMQT_OVERLAY_SKIP_TESTS=1`).
  Consequência: os testes que usam os ganchos (`tests/icons` — `windows-icons`, `windows-theme`... —, `explorer-properties` e `explorer-w28perf`, que vêm com `if(EXPLORER_TEST_HOOKS)`)
  não existem num build Release e `ctest -N` do Release lista menos entradas; o gate completo continua sendo o Debug/RelWithDebInfo com ganchos. `build.sh Release` constrói `all` (provado).
- **Prefixo de instalação compilado:** o Release é configurado com `CMAKE_INSTALL_PREFIX=/opt/explorerqt` (o último caminho de dados do binário) e só é *instalado* em `--install-dir`
  (`cmake --install --prefix`): nenhum caminho de worktree/runner fica embutido (conferido em 8 bits e em UTF-16 por `verify-deb.sh`).
- **libfm-qt:** `scripts/fidelity/build-libfm-overlay.sh` compila o commit **4294f29** (hashes dos fontes conferidos) e aplica **todos** os
  `patches/libfm-qt/NNNN-*.patch`, em ordem de nome (um patch novo, como o 0006, não exige editar o script; o log lista cada patch aplicado).
  Libs privadas: `lib/libfm-qt6.so.17.0.0` com os dados em `share/libfm-qt6` (achados em tempo de execução, patch 0005).
- Os caminhos do build não vazam: `-ffile-prefix-map` na libfm; `scripts/fidelity/check-private-libfm-runtime.py` reprova caminho de host embutido.

## 2. Decisão de runtime: Qt e libfm-qt privados em `/opt/explorerqt`

| Item | Escolha | Por quê |
|---|---|---|
| **Qt** | **6.8.3 oficial empacotado** (as bibliotecas/plugins que o app usa, ICU 73) em `/opt/explorerqt/lib` e `plugins` | `CMakeLists.txt` exige Qt ≥ 6.6; o **Ubuntu 24.04 tem Qt 6.4.2** (não compila) e o Debian 13 tem 6.8.2 (compilaria, mas não é o que foi testado). A opção robusta é a que o app foi desenvolvido e testado com: um único Qt, igual em qualquer distribuição, sem depender de ABI/plugins do sistema. Custo: ≈ 45 MiB a mais; atualizações de segurança do Qt exigem um novo pacote. |
| **libfm-qt** | **privada e corrigida** (patches 0001..N) em `/opt/explorerqt/lib` | o app depende dos patches (diálogo opt-in, pausa cooperativa, dados seguros, Lixeira assíncrona, diretório de dados relocável, índice de hash). Não está no ldconfig: **não conflita** com uma `libfm-qt` do sistema (outro SONAME/diretório; o app não a carrega). |
| Localização | `/opt/explorerqt/{bin,libexec,lib,plugins,share}` + `/usr/bin/explorerqt` (link) | relocável por `DT_RPATH $ORIGIN/..` + `qt.conf` (mesmo prefixo da instalação de usuário, provado por `scripts/verify-relocation.py`). `/opt` é o lugar FHS de um pacote que traz as próprias bibliotecas; os testes (`user-packaging-contract`) e a prova de relocação foram escritos para esse layout, por isso **não** foi para `/usr/lib/explorerqt`. |
| glib, libxcb, GL, fontconfig, freetype, harfbuzz, dbus, libmenu-cache, GTK3 (plugin de tema) | **do sistema** (`Depends:`) | bibliotecas de sistema com ABI estável; o glib/gio **tem** de ser o do sistema (módulos GIO/GVfs). |

## 3. O `.deb`

```bash
./scripts/make-portable-prefix.sh --prefix /tmp/prefix/explorerqt --install-dir .state/install-release --overlay .state/libfm-overlay-release
./scripts/make-deb.sh --prefix /tmp/prefix/explorerqt --out dist --without-debug     # explorerqt_0.2.0_amd64.deb
./scripts/verify-deb.sh dist/explorerqt_0.2.0_amd64.deb [--xserver Xephyr|Xvfb]       # sem instalar, sem root
```

- **Metadados:** `Package: explorerqt`, `Version: 1:0.2.0` (a época `1:` já existia nas revisões anteriores; o nome do arquivo não a leva), `Architecture: amd64`,
  `Replaces:` e `Conflicts:` com o pacote do nome anterior (ver `docs/INSTALL.md`), `Homepage`, sem scripts de manutenção (nada de MIME padrão, autostart, `update-alternatives`).
- **Depends:** `libc6 (>= X)`/`libstdc++6 (>= Y)` **derivados dos símbolos** dos ELF (`scripts/elf_requirements.py`), mais as bibliotecas de sistema
  que o ELF/plugins pedem (`libglib2.0-0t64 (>= 2.80)`, `libmenu-cache3`, `libxcb-*`, `libxkbcommon*`, `libgl1`, `libegl1`, `libopengl0`, `libgssapi-krb5-2`, `libfontconfig1`, `libfreetype6`, `libharfbuzz0b`, `libpng16-16t64`, `zlib1g`, `libdbus-1-3`).
  `dpkg-shlibdeps` não serve (as `.so` privadas não são de nenhum pacote): a lista é explícita e **conferida**: `verify-deb.sh` extrai o pacote, roda `ldd` limpo em cada ELF,
  mapeia cada biblioteca de sistema ao pacote (`dpkg -S`) e exige que esteja na **união recursiva** de `Depends` (`apt-cache depends --recurse`);
  o teste `DebPackage` confere que todo nome existe no `apt-cache`. `Recommends: libgtk-3-0t64, libjpeg-turbo8, gvfs`.
- **Backend de portal (opt-in do usuário):** `/opt/explorerqt/libexec/explorerqt-portal` + dois arquivos **inertes** `/usr/share/xdg-desktop-portal/portals/explorerqt.portal` e
  `/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` (`Exec=/opt/explorerqt/libexec/explorerqt-portal --backend`), **sem** scripts de manutenção, `portals.conf`, `/etc` ou unit do systemd:
  só o usuário os liga (`explorerqt-portal --enable`). `verify-deb.sh` confere o conteúdo e a ausência do resto. O `.deb` mantém também `/opt/explorerqt/share/explorerqt/portal/` (`portal-system-files.sh` executável + os dois modelos): `install-stable.sh --from-deb` só desempacota `/opt/explorerqt`, e sem essa pasta a cópia rootless não teria o comando de `sudo` das Preferências («Outros aplicativos») nem como copiar os dois arquivos para `/usr/share` (o botão «Instalar arquivos do sistema» das Preferências, via polkit, **nunca** executa o script nem lê os modelos desta pasta: o `sh -c` constante que o root roda já carrega o texto dos dois arquivos, que um teste compara byte a byte com estes modelos; ver `docs/fidelity/file-dialog-portal.md` §10.1). `verify-deb.sh` confere os três arquivos em `/opt` e que os modelos batem com os de `/usr/share`; `tests/test_user_packaging.py` (`RootlessInstallFromDeb`) roda o script A PARTIR da cópia rootless. Detalhes: `docs/fidelity/file-dialog-portal.md`.
- **Conteúdo extra:** `.desktop` (`Exec=/opt/explorerqt/bin/explorerqt %U`, `MimeType=inode/directory;` só para «Abrir com», **não** vira padrão), ícone SVG original do projeto,
  **man page** `explorerqt.1.gz` (gerada de `explorerqt.1.in`), `copyright` no formato Debian (`packaging/debian-copyright`) e os textos de licença em `/usr/share/doc/explorerqt/`:
  GPL-2 do app, LGPL-2.1 da libfm-qt, LGPL-3/GPL-3 do Qt, ICU, **Fluent UI System Icons (MIT)**, **Selawik (SIL OFL 1.1)**, BSD-3 das traduções do Qt e `THIRD_PARTY_NOTICES.md`.
- **O que NÃO entra:** nenhum ícone do Windows (`.ico`) nem fonte Segoe/proprietária; **o pacote de ícones Hayden/WindowsIcons não é empacotado**: o usuário o baixa sob demanda, depois de um aviso, com
  sha256 de cada arquivo conferido (`docs/fidelity/icon-themes.md`); no binário só existe a tabela de hashes. Selawik e Fluent (ambos da Microsoft, mas livres: OFL e MIT) vão com as licenças, embutidos no binário como recursos Qt.
- Fonte correspondente do Qt (LGPL-3): <https://download.qt.io/archive/qt/6.8/6.8.3/single/qt-everywhere-src-6.8.3.tar.xz>; a do app e da libfm-qt corrigida está no tarball do código da release.

## 4. Workflow do GitHub (`.github/workflows/build-deb.yml`)

Disparos: `push` de tag `v*.*.*` e `workflow_dispatch` (campos `tag` e `publish`). Runner `ubuntu-24.04`, `timeout-minutes: 150`, `permissions: contents: write` (só para criar a release),
sem segredos além do `GITHUB_TOKEN`, ações fixadas por SHA (checkout v7.0.1, cache v6.1.0, upload-artifact v7.0.2). Passos:

1. confere que a tag é `v<EXPLORERQT_VERSION>` (`CMakeLists.txt`); 2. dependências via `apt` (ação composta `.github/actions/setup-build`, que o `ci.yml` também usa);
3. `scripts/ci/setup-deps.sh`: Qt 6.8.3 por `aqtinstall==3.3.0` (requisitos com **hash**, cache do `.deps/Qt`), lxqt-build-tools/menu-data e libfm-qt nos commits exatos (conferidos), `.deps/env.sh` de CI;
4. **assets com verificação de hash:** `fetch_fluent_icons.py --check`/`fetch_selawik.py --check` e depois **baixa de novo** dos commits fixados (hash por arquivo) e exige `git diff --exit-code` (o que está no repositório = o que o upstream serve);
5. `scripts/build.sh Release` (libfm-qt fixada + patches e o app + todos os testes que existem sem ganchos; `--targets` seria parcial e quebra `i18n-catalogues`, que instala a árvore); 6. **smoke** offscreen (`--version` e 15 s de execução numa sessão D-Bus própria);
7. **CTest** do subconjunto (`CTEST_SUBSET`: 28 testes de GUI offscreen + 10 de contrato + `private-libfm-*`; `explorer-properties` só existe com ganchos); 8. prefixo + `.deb`; 9. `verify-deb.sh --xserver Xvfb`, **instala o `.deb` de verdade** (`apt-get install ./…deb`), `explorerqt --version`;
10. tarball do código (`git archive`), `SHA256SUMS`, artefato do workflow, e `gh release create`/`upload --clobber` (notas de `docs/RELEASE_NOTES_<versão>.md` se existir, senão geradas; versões com `-` são *pre-release*).

`ci.yml`: a cada push/PR, build **Debug** só do app e de 8 alvos de teste rápidos, mais os testes de contrato (sem `user-packaging-contract`, que precisa do prefixo completo).

## 5. Instalação estável sem worktree (`scripts/install-stable.sh`)

```bash
./scripts/install-stable.sh                       # a partir de .state/install-release + .state/libfm-overlay-release
./scripts/install-stable.sh --from-deb explorerqt_0.2.0_amd64.deb     # ou do .deb (dpkg-deb -x; sem root)
./scripts/install-stable.sh --from-prefix DIR     # ou de um prefixo de make-portable-prefix.sh
./scripts/install-stable.sh --dry-run             # só mostra o plano
./scripts/install-stable.sh --rollback            # volta para `previous`
# opções: --profile NOME  --keep N  --dest-root DIR  --applications-dir DIR  --version V  --git-sha S
```

Layout em `~/.local/opt/explorerqt/`: `<versão>-<sha>/` (prefixo relocável + `SHA256SUMS` + `STABLE-INSTALL.json`), `current` e `previous` (links), `bin/explorerqt` (launcher que executa `current/bin/explorerqt`),
`backups/` (os `.desktop` substituídos). Escreve `~/.local/share/applications/explorerqt.desktop` por troca atômica (`rename`), com `Exec="<launcher>" [--profile P] %U`, `Icon=<svg do current>`;
**preserva o `--profile` do `.desktop` atual** (ou usa `--profile NOME`). Idempotente (mesmo conteúdo = nada a fazer; mesmo nome com conteúdo diferente = `<nome>.2`), com `flock`, mantém as `N` versões mais novas (≥ 2).
**Não toca** `~/.local/bin`, MIME, `mimeapps.list`, nem o `.desktop` de nenhum outro programa; recusa destinos dentro do repositório/worktrees. Valida: `desktop-file-validate`, `SHA256SUMS`, ausência de caminho de host nos ELF (`check-private-libfm-runtime`),
`ldd` sob `env -i` (libfm-qt6 e Qt dentro do prefixo), `--version` offscreen com HOME privado.

Ver também: `SHA256SUMS` (arquivos regulares, `sha256sum -c`) e `SYMLINKS` dentro de cada versão. `--fetch-missing-libs`: se o *host* não tem uma biblioteca de `Depends`
(aqui: `libmenu-cache3`, sem root), o script baixa o pacote (`apt-get download`), extrai com `dpkg-deb -x` e copia a `.so` para `<versão>/lib` (o binário já a procura em `$ORIGIN/../lib`),
registrando em `STABLE-INSTALL.json`. Sem a opção, a instalação falha **antes** de escrever qualquer coisa, dizendo o que falta.

## 6. Limpeza dos worktrees

Plano interno, fora do repositório: `.state/w29-cleanup-plan.sh` (dry-run por padrão) e `.state/w29-cleanup-plan.md`. A remoção real exige a instalação estável ativa.

## 7. Prova e limites

Ver o relatório da entrega (w29-pack) e `.state/w29p-progress.md`. O que **só** o runner prova: o `apt-get install` da lista exata, o `aqtinstall` em 24.04, o `cmake` 3.28 do runner,
os SHAs das ações e as permissões do `GITHUB_TOKEN`, o tempo total e o envio dos assets à release.
