# Testes dos ícones (Fluent UI System Icons, MIT)

Os ícones do app são um subconjunto dos **Fluent UI System Icons** (`microsoft/fluentui-system-icons`, MIT,
© 2020 Microsoft Corporation, tag 1.1.346, commit `67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44`), fixado em
`icons/fluent/manifest.json` (sha256 de cada SVG e do `LICENSE`). As cores (`icons/fluent/palette.json`) são nossas,
inspiradas nos tokens Fluent; a pasta clara é composta por `scripts/build_fluent_theme.py`. Nenhum arquivo do
Windows (Segoe, `imageres.dll`, ícones de shell) faz parte do repositório; as capturas do Windows só servem de medida.
Atribuição completa: `icons/fluent/NOTICE`, `packaging/THIRD_PARTY_NOTICES.md`, `docs/fidelity/icons.md`.

## O que cada teste cobre

| Teste | Cobertura |
| --- | --- |
| `test_fluent_icons.py` (Python, CTest `fluent-icons-contract`) | mapeamento, manifesto/sha256, licença (hash literal), paleta e contraste ≥ 3:1 em todas as superfícies, composição da pasta, tema gerado e determinístico, `fetch_fluent_icons.py` (path traversal, tamanho, redirects), varredura do repositório inteiro contra afirmações falsas de originalidade ou de ausência de recursos de terceiros, `debian-copyright` |
| `tst_explorericons.cpp` (CTest `explorer-icons`) | tema embutido, aliases, todos os nomes em claro/escuro, contraste renderizado a 48 e 16 px nas superfícies reais, Disabled = Normal a 0,36 (razão de gap ±10 %) e legível no claro, modo × tamanho (16/20/24/32) × esquema, `scaledPixmap` (DPR uma vez) |
| `tst_fluentapp.cpp` (CTest `fluent-app`) | `Application::init()` + `parseCommandLineArgs()` reais com tema do sistema vazio/`hicolor`: o tema continua `win11-fluent`; PreferencesDialog não troca/grava tema; `MainWindow` listando uma pasta com os pixels da pasta Fluent |

`FLUENT_APP_LIST_DIR=<pasta> FLUENT_APP_SHOT_DIR=<saida>` faz o `tst_fluentapp` salvar capturas da janela real em
claro/escuro (evidência, não gate). `EXPLORER_ICONS_CONTACT_SHEET=<png>` salva uma folha de contato.

## Tema «Windows» (opcional, baixado)

O tema clean foi removido; o app tem Fluent (padrão) e Windows (baixado depois de um aviso, `docs/fidelity/icon-themes.md`). Testes com **ícones sintéticos** e um servidor HTTP local (`tests/common/fake_server.h`, `synthetic_windows_set.h`; precisam de `-DEXPLORER_TEST_HOOKS=ON`): `tst_windowsicons.cpp` (CTest `windows-icons`: manifesto, cache, downloader, segurança, tema), `tst_windowstheme.cpp` (CTest `windows-theme`: popup, fluxo, ao vivo, páginas, chave, início) e `test_windows_icons.py` (CTest `windows-icons-contract`: nenhum ícone do Windows rastreado, política do manifesto, atribuição MIT do Fluent, nota «não incluídos»). Os botões dos diálogos sem ícone: `tst_fluentapp.cpp` (`dialogButtonBoxesOfTheAppHaveNoIcons`; `FLUENT_APP_PLATFORMTHEME=gnome` sob xcb reproduz o tema de plataforma que liga os ícones).

## Execução reproduzível

Na raiz do worktree, com o SDK somente leitura e build privado:

```sh
source /home/pedro/win11-explorer-qt/.deps/env.sh
cmake -S tests/icons -B .state/icons-build -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA_BIN"
cmake --build .state/icons-build --parallel 2
cmake --build .state/icons-build --target test --parallel 2
python3 scripts/fetch_fluent_icons.py --check      # offline: confere os SVGs e o LICENSE contra o manifesto
```

O `tst_fluentapp` precisa do `pcmanfm-core`: use `./scripts/build.sh Debug` e o CTest do build principal, com
`QT_QPA_PLATFORM=offscreen`, HOME/XDG temporários e `dbus-run-session` (nunca exporte HOME/XDG no shell).

## Limites

Não se reivindica paridade pixel a pixel com o Explorer: só o amarelo do corpo da pasta foi medido
(`light-20261114T193431Z/crops/A03.png`); as demais cores são nossas. O contraste 3:1 é regra do projeto, não do Windows.
