# Temas de ícones: Fluent (padrão) | Windows (Hayden → nosso redesenho → Fluent)

Onda 16 (pedido do usuário: «onde houver equivalência, utilize o pacote do hayden; onde não houver equivalente, utilize nosso redesenho»). O app tem dois temas, escolhidos em tempo de execução:

| Tema | O que é | Onde estão os arquivos |
|---|---|---|
| **Fluent** (padrão) | **Só** Fluent UI System Icons, MIT, © Microsoft Corporation, recoloridos por `scripts/build_fluent_theme.py`. Não usa nada do redesenho nem do Hayden. | embutidos no executável (Qt resource `fluent_icons`); atribuição em `icons/fluent/LICENSE`, `icons/fluent/NOTICE`, `packaging/THIRD_PARTY_NOTICES.md` (`LICENSE.Fluent-MIT` nos pacotes) |
| **Windows** (opcional, depois do aviso e do download validado) | **três camadas por papel**, nesta ordem: **(1) Hayden**: o `.ico` do repositório de terceiros [HaydenReeve/WindowsIcons](https://github.com/HaydenReeve/WindowsIcons), se o papel está no manifesto; **(2) Redesenho**: o SVG desenhado à mão do projeto (`icons/clean`, a arte do antigo tema «clean»), se o papel foi redesenhado; **(3) Fluent**: só se o papel não tem nem 1 nem 2 | (1) **só** no computador do usuário, em `<AppDataLocation>/icons-windows` (modo 0700); (2) embutido no executável (Qt resource `redrawn_icons`, sempre compilado, **só é consultado com o tema Windows**); (3) como no Fluent. **Nenhum ícone do Windows está no repositório git, nos recursos do executável ou em qualquer pacote.** |

## As três camadas

* **Sem cache validado, o app fica em Fluent inteiro** (decisão de produto, mantida): o tema Windows só é ativado depois do download validado (40 sha256) e a cada início o cache é revalidado; falha, offline sem cache, hash inválido ou arquivo faltando = Fluent puro, **inclusive sem o redesenho** (o redesenho não aparece sozinho). Com o tema Windows ativo e o cache bom, sem rede, a cascata funciona normalmente.
* **Qual camada responde um papel**: `ExplorerIcons::icon(papel)` (motor `ThemedSvgEngine`, decide a cada pintura, por isso uma troca ao vivo vale para ícones já criados): `hasWindowsArt` (Hayden, escolhe o melhor quadro do `.ico` por tamanho/DPR) → `hasRedrawnArt` (SVG `win11-redrawn[-dark]`, variante `@16/@32/@48` exata do tamanho em pixels de dispositivo quando existe) → Fluent. Um papel que existe nas duas primeiras camadas (por exemplo `folder`, `trash`, `computer`) usa o **Hayden**; a unidade do sistema (`drive-system`) só existe na segunda: é o desenho do dono (seção abaixo).
* **Busca por nome de tema (visões de arquivos, libfm)**: tema `win11-windows` (gerado dos `.ico` verificados) → `win11-redrawn[-dark]` (`Inherits=win11-fluent[-dark]`) → Fluent; o tema do Qt e o tema de fallback são trocados por `ExplorerIcons::installTheme()`.
* **Pontos da interface que mantêm um painter próprio** (botões da janela, ordenação do cabeçalho, caixas de seleção, silhueta da barra de endereços, chevron do menu, `search-clear`, modos de exibição…) trocam o painter pelo SVG redesenhado **só quando** `ExplorerIcons::hasRedrawnArt(nome)` é verdadeiro, ou seja, só com o tema Windows ativo; em Fluent nada muda.
* **Cores**: o redesenho acompanha o esquema do app. Os monocromáticos (categoria `action`) são gerados por `tools/icons/build_clean_theme.py` com a tinta da paleta (`icons/clean/palette.json`: claro #424242/#202020, escuro #EBEBEB) e o gerador **recusa** contraste abaixo de 3:1 contra #FFFFFF / #202020; os coloridos têm gêmeo `.dark.svg` onde a cor muda. O teste `redrawnCommandGlyphsKeepContrastOfThreeToOneInBothSchemes` mede o contraste nos **pixels** que o motor desenha (16/24/32 px, claro e escuro): limiar 3:1, nunca baixado. Os ícones do Hayden são coloridos e iguais nos dois esquemas.
* **Natureza do redesenho**: obra própria do projeto (desenhada à mão a partir de capturas de tela do Explorer, sem traçado automático, sem arquivo do Windows; processo em [icon-cleanroom-process.md](icon-cleanroom-process.md), proveniência em `icons/clean/provenance.json`, validada por `tools/icons/cleanroom_check.py`), sob a licença do projeto (GPL-2.0-or-later). **O risco legal descrito em [icons-clean.md](icons-clean.md) continua valendo** (um desenho independente não impede que algo muito parecido com a arte da Microsoft seja considerado derivado): o dono do projeto decidiu, em 27/11/2026, usar o redesenho como camada 2 do tema Windows e assumiu esse risco, a mesma decisão que tomou para os `.ico` do Hayden.

Fatos do repositório de origem (medidos em 27/11/2026): arquivado, é um fork, **sem licença**, 521 `.ico` (83 MB) em `Icons/{applications,devices,emblems,files,folders,objects}`, e o README admite que os ícones vêm de `imageres.dll`, `shell32.dll` etc. do Windows. Os ícones são propriedade da Microsoft. O dono do projeto decidiu oferecer o tema como escolha do usuário, **assumindo o risco**; por isso o projeto não os distribui e o programa avisa o usuário antes de baixar.

## Interface

* **Preferências > Exibição** e **Opções de Pasta > Geral**: «Tema de ícones: Fluent (padrão) | Windows», a nota «Os ícones do Windows são baixados após sua confirmação.» e o botão **Remover ícones baixados** (habilitado só se há arquivos baixados). As duas páginas mostram o mesmo estado (`ExplorerIconTheme::changed`) e a troca vale **na hora**, em todas as janelas abertas, sem reiniciar: `Application::setWindowsIconTheme` troca o tema freedesktop gerado do conjunto verificado, reinstala o tema do app e envia `ThemeChange` às janelas. A escolha não espera OK/Aplicar (baixar não pode ser adiado), e «Restaurar Padrões» não a altera.
* Chave: `[Appearance] IconTheme=fluent|windows` no `settings.conf`; ausente ou desconhecida = **Fluent**. A chave antiga `IconSet` (tema clean) é ignorada e apagada no próximo salvamento: **nunca** aciona download. A variável `EXPLORER_ICON_SET=fluent|windows` (testes e capturas) vence a configuração e também **nunca** baixa nada.
* **Popup «Usar ícones do Windows»** (`ExplorerMessageBox`, perfil Confirm), **sempre** que o usuário seleciona Windows vindo de Fluent, mesmo com os arquivos já no disco. Conteúdo: (a) propriedade da Microsoft, não faz parte do software nem é distribuído por ele; (b) serão baixados agora da internet de um repositório de terceiros (nome, URL e commit), sem licença declarada e sem relação com o projeto nem com a Microsoft; (c) por conta e risco, uso pessoal, verificar os termos da Microsoft e a lei do país; (d) nada sobre o usuário é enviado; (e) pode voltar ao Fluent e apagar os arquivos quando quiser. Botões «Baixar e usar» / **Cancelar (padrão)**; Esc, o X e Alt+F4 = Cancelar; escudo de entrada de 400 ms (Enter/Espaço no início são descartados, Esc não). Textos em `tr()` (pt-BR, en e en_GB via `tools/i18n`). Contraste ≥ 4,5:1 medido nos pixels da janela real, claro e escuro.
* Falha em qualquer ponto (sem internet, hash divergente, arquivo sumiu do repositório arquivado, redirecionamento, tamanho, cabeçalho) = caixa do app com o motivo, **Fluent continua**, o diretório parcial é apagado. Nada é aplicado pela metade. Cancelar a barra de progresso volta ao Fluent sem erro.

## Download: o que garante a segurança

1. **Só o subconjunto usado**: 40 arquivos (≈ 2.7 MB; 2 673 814 bytes), listados em `pcmanfm/data/windows-icons-manifest.json` (compilado como recurso; **só nomes, tamanhos e sha256**, nenhum ícone). Gerado por `tools/icons/build_windows_manifest.py` a partir de `tools/icons/windows-icon-roles.json`; o programa nunca roda esse script.
2. **URL fixada no commit** `9442e3ef014520d4337409a24be10b970a36d66b`: `https://raw.githubusercontent.com/HaydenReeve/WindowsIcons/9442e3ef…/Icons/<categoria>/<nome>.ico` (caminhos codificados por segmento).
3. **HTTPS somente**, host na lista de permissão (`raw.githubusercontent.com`); qualquer outro esquema/host/porta é recusado **antes** de qualquer requisição. Redirecionamento: só dentro do mesmo esquema+host+porta, no máximo 3 saltos; para outro host é recusado.
4. **sha256 de cada arquivo fixado no código** (a tabela do manifesto), tamanho exato, no máximo 512 KB por arquivo e 8 MB no total, **cabeçalho ICO válido** (diretório e deslocamentos dentro do arquivo) conferido **antes** de gravar.
5. **Gravação**: staging 0700 ao lado do cache → arquivo temporário → `rename` atômico; o cache só é substituído quando **todos** os arquivos passam. Nada é executado; links simbólicos nunca são seguidos (`lstat`; diretório e arquivos precisam ser do usuário, regulares e sem escrita de outros).
6. **Tempo**: timeout por arquivo (30 s) e total (180 s); cancelável; `QNetworkAccessManager` no loop da GUI (a GUI não trava); verificação e geração do tema em thread auxiliar. Sem telemetria, sem outra requisição de rede, sem cookies.
7. **Offline**: depois de baixar uma vez, o tema Windows funciona sem rede (cache). Cada carga **revalida todos os hashes**; hash inválido, arquivo faltando/extra, link ou permissão suspeita = apaga o cache, volta ao Fluent e avisa (nunca baixa na inicialização).
8. **Remover ícones baixados**: Fluent + apaga o cache.

`Qt6::Network` entra no executável e nos pacotes (a biblioteca já estava nas listas de Qt do pacote). Os `.ico` são lidos por um leitor próprio (`ExplorerWindowsIcons`): escolhe o melhor quadro por tamanho/DPR e reduz o resto, sem depender do plugin `libqico` (que o pacote privado também inclui em `imageformats`).

## Ganchos de teste

`EXPLORER_TEST_HOOKS` (CMake `-DEXPLORER_TEST_HOOKS=ON`, padrão = `BUILD_TESTING`; **nunca** nos pacotes) troca a URL base e o manifesto por um servidor HTTP em `127.0.0.1` com ícones **sintéticos**. Os hashes continuam sendo verificados. Sem o define, o gancho não existe no binário.

* `tests/icons/tst_windowsicons.cpp` (`windows-icons`): manifesto, política, cache, downloader contra o servidor local: sucesso, hash divergente (inclusive no último arquivo), host fora da lista, redirecionamento para outro host/esquema, redirecionamento no mesmo host, arquivo acima do limite, resposta infinita, `Content-Length` mentiroso, total, ICO inválido, arquivo sumido (404), erro do servidor, offline, travado, timeout total, cancelamento, loop de eventos vivo, cache corrompido, link simbólico, cache gravável por outros, remoção, desenho do tema, DPR, modo desabilitado, escuro.
* `tests/icons/tst_windowstheme.cpp` (`windows-theme`): popup (textos pt/en, Cancelar padrão, Esc, X, Enter/Espaço no escudo, Enter após o escudo, sempre pergunta com cache), fluxo (cancelar, baixar, aplicar ao vivo em duas janelas, papel sem equivalente continua Fluent, falha, offline, cancelar o progresso, remover), chave do `settings.conf`, inicialização (sem cache, cache válido offline, cache corrompido), as duas páginas sincronizadas, tamanho medido da página, contraste e `textfit` claro/escuro.
* `tests/icons/test_windows_icons.py` (`windows-icons-contract`): nenhum `.ico` ou derivado do Windows rastreado (por extensão, caminho e sha256 do manifesto), `.gitignore`, política do manifesto, atribuição MIT do Fluent preservada e nota «não incluídos» em `THIRD_PARTY_NOTICES.md`, `icons/fluent/NOTICE` e README (seção «Ícones»).
* `tests/icons/tst_windowstheme.cpp` (w16), as três camadas: `eachRoleComesFromItsLayer` (Hayden: pixels da cor sintética do `.ico`; redesenho: **igual** ao SVG do recurso e diferente do Fluent; Fluent: igual ao Fluent), `aRoleWithoutAHaydenIconUsesTheRedrawnArtNotFluentInTheSameWindow` (também a busca por tema do libfm), `theFluentThemeNeverUsesTheRedrawnArt`, `anIconCreatedBeforeTheSwitchFollowsItBothWays`, `theRealWindowDrawsItsChromeFromTheRedrawnLayerAndBackToFluent`, `redrawnCommandGlyphsKeepContrastOfThreeToOneInBothSchemes`, `withoutAVerifiedCacheTheRedrawnArtIsNotUsedEither`; `windows-icons-contract` (`RedrawnLayer`) confere que a arte é nossa (`cleanroom_check.py`, `build_clean_theme.py --check`, só `hand-drawn`), que é sempre compilada, que nenhum seletor antigo voltou e que a tabela acima é a gerada.
* `tests/icons/tst_fluentapp.cpp`: o combo tem 2 itens e Fluent é o padrão; nenhum `QDialogButtonBox`/`QPushButton` do app tem ícone.

## Botões dos diálogos sem ícone

Os botões OK, Cancelar, Aplicar, Fechar, Ajuda… do Windows são só texto. Com um tema de plataforma GNOME/Cinnamon o Qt devolvia `SH_DialogButtonBox_ButtonsHaveIcons = 1` e vestia os botões de `QDialogButtonBox` com `dialog-ok`/`dialog-cancel`/`dialog-apply` (OK com check verde, Cancelar com X vermelho, Aplicar com check cinza em «Opções de Pasta»). `PCManFM::ProxyStyle::styleHint` agora responde 0, para todo o app (Opções de Pasta, Preferências, Sobre, Conectar, Renomear em lote, lançador…); as caixas do motor L1 já não tinham ícones nos botões. Teste RED (xcb, `QT_QPA_PLATFORMTHEME=gnome`): `tst_fluentapp dialogButtonBoxesOfTheAppHaveNoIcons` falhava com o hint em 1; GREEN depois do conserto; `tst_explorerfolderoptions everyButtonOfTheDialogIsTextOnly` confere tamanho 73×21, OK padrão e Aplicar desabilitado.

## Mapeamento papel → fonte

Gerado por `tools/icons/role_sources.py` (verificado por `windows-icons-contract`; a tabela local com as imagens fica em `.state/p8/final-shots-w16/`, fora do git). Os nomes entre crases são os papéis do app (nomes do mapeamento Fluent/redesenho; os sinônimos freedesktop de cada papel estão em `tools/icons/windows-icon-roles.json` e em `icons/clean/mapping.json`). Arquivos do Hayden relativos a `Icons/` do commit fixado. **Fluent** só aparece onde o papel não tem Hayden nem redesenho: `filter`, `link`, `new-folder`, `open` e `usb` (com SVG Fluent) e `give-access-to`, `history`, `send-to`, `stop`, `unpin` (nem o Fluent tem SVG: o app desenha com o próprio painter).

<!-- BEGIN role-sources (generated by tools/icons/role_sources.py) -->

Papéis: **167**. Fonte no tema Windows: **Hayden 47** · **Redesenho 110** · **Fluent 10** (5 com SVG Fluent, 5 sem SVG: o app usa o próprio painter).

#### Árvore e lugares (Este Computador, Rede, Lixeira, unidades): 43 papéis (Hayden 32, Redesenho 10, Fluent 1)

| Papel (nome do app) | Fonte | Arquivo |
|---|---|---|
| `add-to-favorites` | Redesenho | `icons/clean/svg/add-to-favorites.svg` |
| `collapse` | Redesenho | `icons/clean/svg/collapse.svg` |
| `computer` | Hayden | `Icons/devices/monitors/monitor.ico` (também redesenhado; o Hayden vence) |
| `desktop` | Hayden | `Icons/folders/desktop.ico` (também redesenhado; o Hayden vence) |
| `documents` | Hayden | `Icons/folders/documents.ico` (também redesenhado; o Hayden vence) |
| `downloads` | Hayden | `Icons/folders/downloads.ico` (também redesenhado; o Hayden vence) |
| `drive` | Hayden | `Icons/devices/drives/drive.ico` (também redesenhado; o Hayden vence) |
| `drive-network` | Hayden | `Icons/devices/drives/network.ico` (também redesenhado; o Hayden vence) |
| `drive-network-disconnected` | Hayden | `Icons/devices/drives/networkdelete.ico` (também redesenhado; o Hayden vence) |
| `drive-system` | Redesenho | `icons/clean/svg/drive-system.svg` — **fornecido pelo usuário** (`icons/clean/source/tux-drive-owner.svg`, os dois filtros de desfoque viraram formas: `tools/icons/derive_tux_drive.py`) |
| `expand` | Redesenho | `icons/clean/svg/expand.svg` |
| `favorites` | Hayden | `Icons/folders/favorites.ico` (também redesenhado; o Hayden vence) |
| `folder` | Hayden | `Icons/folders/folder.ico` (também redesenhado; o Hayden vence) |
| `folder-contacts` | Hayden | `Icons/folders/contacts.ico` (também redesenhado; o Hayden vence) |
| `folder-empty` | Hayden | `Icons/folders/folder.ico` (também redesenhado; o Hayden vence) |
| `folder-hidden` | Redesenho | `icons/clean/svg/folder-hidden.svg` |
| `folder-links` | Hayden | `Icons/folders/links.ico` (também redesenhado; o Hayden vence) |
| `folder-open` | Hayden | `Icons/folders/folder.ico` (também redesenhado; o Hayden vence) |
| `folder-saved-games` | Hayden | `Icons/folders/games.ico` (também redesenhado; o Hayden vence) |
| `folder-searches` | Hayden | `Icons/folders/search.ico` (também redesenhado; o Hayden vence) |
| `folder-with-items` | Hayden | `Icons/folders/filled.ico` (também redesenhado; o Hayden vence) |
| `folder-zip` | Hayden | `Icons/folders/zip.ico` (também redesenhado; o Hayden vence) |
| `home` | Redesenho | `icons/clean/svg/home.svg` |
| `library-documents` | Hayden | `Icons/objects/libraries/documents.ico` (também redesenhado; o Hayden vence) |
| `library-music` | Hayden | `Icons/objects/libraries/music.ico` (também redesenhado; o Hayden vence) |
| `library-pictures` | Hayden | `Icons/objects/libraries/pictures.ico` (também redesenhado; o Hayden vence) |
| `library-videos` | Hayden | `Icons/objects/libraries/videos.ico` (também redesenhado; o Hayden vence) |
| `music` | Hayden | `Icons/folders/music.ico` (também redesenhado; o Hayden vence) |
| `network` | Hayden | `Icons/folders/network.ico` (também redesenhado; o Hayden vence) |
| `onedrive` | Hayden | `Icons/folders/onedrive.ico` |
| `optical-drive` | Hayden | `Icons/devices/drives/disc.ico` (também redesenhado; o Hayden vence) |
| `pictures` | Hayden | `Icons/folders/pictures.ico` (também redesenhado; o Hayden vence) |
| `pin` | Redesenho | `icons/clean/svg/pin.svg` |
| `pin-nav` | Redesenho | `icons/clean/svg/pin-nav.svg` |
| `pin-to-quick-access` | Redesenho | `icons/clean/svg/pin-to-quick-access.svg` |
| `recycle-bin-empty` | Hayden | `Icons/objects/recyclebinempty.ico` (também redesenhado; o Hayden vence) |
| `recycle-bin-full` | Hayden | `Icons/objects/recyclebinfull.ico` (também redesenhado; o Hayden vence) |
| `shared-folder` | Hayden | `Icons/folders/share.ico` (também redesenhado; o Hayden vence) |
| `trash` | Hayden | `Icons/objects/recyclebinempty.ico` (também redesenhado; o Hayden vence) |
| `tree-expand` | Redesenho | `icons/clean/svg/tree-expand.svg` |
| `usb` | Fluent | `icons/fluent/svg/ic_fluent_usb_stick_24_filled.svg` |
| `user-home` | Hayden | `Icons/folders/user.ico` |
| `videos` | Hayden | `Icons/folders/videos.ico` (também redesenhado; o Hayden vence) |

#### Barra de comandos: 56 papéis (Hayden 0, Redesenho 47, Fluent 9)

| Papel (nome do app) | Fonte | Arquivo |
|---|---|---|
| `ai-actions` | Redesenho | `icons/clean/svg/ai-actions.svg` |
| `compress-to-zip` | Redesenho | `icons/clean/svg/compress-to-zip.svg` |
| `copy` | Redesenho | `icons/clean/svg/copy.svg` |
| `copy-as-path` | Redesenho | `icons/clean/svg/copy-as-path.svg` |
| `cut` | Redesenho | `icons/clean/svg/cut.svg` |
| `delete` | Redesenho | `icons/clean/svg/delete.svg` |
| `eject` | Redesenho | `icons/clean/svg/eject.svg` |
| `extract-all` | Redesenho | `icons/clean/svg/extract-all.svg` |
| `filter` | Fluent | `icons/fluent/svg/ic_fluent_filter_24_regular.svg` |
| `give-access-to` | Fluent (sem SVG: painter do app) | — (o app desenha com o próprio painter) |
| `group-by` | Redesenho | `icons/clean/svg/group-by.svg` |
| `history` | Fluent (sem SVG: painter do app) | — (o app desenha com o próprio painter) |
| `invert-selection` | Redesenho | `icons/clean/svg/invert-selection.svg` |
| `link` | Fluent | `icons/fluent/svg/ic_fluent_link_24_regular.svg` |
| `menu-view-details` | Redesenho | `icons/clean/svg/menu-view-details.svg` |
| `menu-view-large-icons` | Redesenho | `icons/clean/svg/menu-view-large-icons.svg` |
| `more` | Redesenho | `icons/clean/svg/more.svg` |
| `new` | Redesenho | `icons/clean/svg/new.svg` |
| `new-folder` | Fluent | `icons/fluent/svg/ic_fluent_folder_add_24_regular.svg` |
| `open` | Fluent | `icons/fluent/svg/ic_fluent_open_24_regular.svg` |
| `open-file-location` | Redesenho | `icons/clean/svg/open-file-location.svg` |
| `open-in-new-window` | Redesenho | `icons/clean/svg/open-in-new-window.svg` |
| `open-with` | Redesenho | `icons/clean/svg/open-with.svg` |
| `paste` | Redesenho | `icons/clean/svg/paste.svg` |
| `plus` | Redesenho | `icons/clean/svg/plus.svg` |
| `properties` | Redesenho | `icons/clean/svg/properties.svg` |
| `recycle-empty` | Redesenho | `icons/clean/svg/recycle-empty.svg` |
| `recycle-restore-all` | Redesenho | `icons/clean/svg/recycle-restore-all.svg` |
| `recycle-restore-selected` | Redesenho | `icons/clean/svg/recycle-restore-selected.svg` |
| `rename` | Redesenho | `icons/clean/svg/rename.svg` |
| `rotate-left` | Redesenho | `icons/clean/svg/rotate-left.svg` |
| `rotate-right` | Redesenho | `icons/clean/svg/rotate-right.svg` |
| `select-all` | Redesenho | `icons/clean/svg/select-all.svg` |
| `select-none` | Redesenho | `icons/clean/svg/select-none.svg` |
| `send-to` | Fluent (sem SVG: painter do app) | — (o app desenha com o próprio painter) |
| `send-to-phone` | Redesenho | `icons/clean/svg/send-to-phone.svg` |
| `set-as-wallpaper` | Redesenho | `icons/clean/svg/set-as-wallpaper.svg` |
| `settings` | Redesenho | `icons/clean/svg/settings.svg` — **fornecido pelo usuário** (`icons/clean/source/icone-engrenagem.svg`, recortado na caixa de tinta) |
| `share` | Redesenho | `icons/clean/svg/share.svg` |
| `show-file-extensions` | Redesenho | `icons/clean/svg/show-file-extensions.svg` |
| `show-hidden-items` | Redesenho | `icons/clean/svg/show-hidden-items.svg` |
| `show-item-checkboxes` | Redesenho | `icons/clean/svg/show-item-checkboxes.svg` |
| `sort` | Redesenho | `icons/clean/svg/sort.svg` |
| `stop` | Fluent (sem SVG: painter do app) | — (o app desenha com o próprio painter) |
| `terminal` | Redesenho | `icons/clean/svg/terminal.svg` |
| `unpin` | Fluent (sem SVG: painter do app) | — (o app desenha com o próprio painter) |
| `view` | Redesenho | `icons/clean/svg/view.svg` |
| `view-compact` | Redesenho | `icons/clean/svg/view-compact.svg` |
| `view-content` | Redesenho | `icons/clean/svg/view-content.svg` |
| `view-details` | Redesenho | `icons/clean/svg/view-details.svg` |
| `view-extra-large-icons` | Redesenho | `icons/clean/svg/view-extra-large-icons.svg` |
| `view-large-icons` | Redesenho | `icons/clean/svg/view-large-icons.svg` |
| `view-list` | Redesenho | `icons/clean/svg/view-list.svg` |
| `view-medium-icons` | Redesenho | `icons/clean/svg/view-medium-icons.svg` |
| `view-small-icons` | Redesenho | `icons/clean/svg/view-small-icons.svg` |
| `view-tiles` | Redesenho | `icons/clean/svg/view-tiles.svg` |

#### Janela e diálogos: 14 papéis (Hayden 2, Redesenho 12, Fluent 0)

| Papel (nome do app) | Fonte | Arquivo |
|---|---|---|
| `check` | Redesenho | `icons/clean/svg/check.svg` |
| `checkbox-checked` | Redesenho | `icons/clean/svg/checkbox-checked.svg` |
| `checkbox-unchecked` | Redesenho | `icons/clean/svg/checkbox-unchecked.svg` |
| `close` | Redesenho | `icons/clean/svg/close.svg` |
| `dialog-file-delete` | Hayden | `Icons/files/delete.ico` (também redesenhado; o Hayden vence) |
| `dialog-warning` | Hayden | `Icons/emblems/alert.ico` (também redesenhado; o Hayden vence) |
| `maximize` | Redesenho | `icons/clean/svg/maximize.svg` |
| `menu-check` | Redesenho | `icons/clean/svg/menu-check.svg` |
| `minimize` | Redesenho | `icons/clean/svg/minimize.svg` |
| `panel-details` | Redesenho | `icons/clean/svg/panel-details.svg` |
| `panel-nav` | Redesenho | `icons/clean/svg/panel-nav.svg` |
| `panel-preview` | Redesenho | `icons/clean/svg/panel-preview.svg` |
| `radio-bullet` | Redesenho | `icons/clean/svg/radio-bullet.svg` |
| `restore` | Redesenho | `icons/clean/svg/restore.svg` |

#### Navegação (barra de endereços, abas, setas, ordenação): 24 papéis (Hayden 0, Redesenho 24, Fluent 0)

| Papel (nome do app) | Fonte | Arquivo |
|---|---|---|
| `addressbar-computer` | Redesenho | `icons/clean/svg/addressbar-computer.svg` |
| `addressbar-gallery` | Redesenho | `icons/clean/svg/addressbar-gallery.svg` |
| `addressbar-home` | Redesenho | `icons/clean/svg/addressbar-home.svg` |
| `addressbar-network` | Redesenho | `icons/clean/svg/addressbar-network.svg` |
| `back` | Redesenho | `icons/clean/svg/back.svg` |
| `chevron-down` | Redesenho | `icons/clean/svg/chevron-down.svg` |
| `chevron-left` | Redesenho | `icons/clean/svg/chevron-left.svg` |
| `chevron-right` | Redesenho | `icons/clean/svg/chevron-right.svg` |
| `chevron-up` | Redesenho | `icons/clean/svg/chevron-up.svg` |
| `forward` | Redesenho | `icons/clean/svg/forward.svg` |
| `header-sort-asc` | Redesenho | `icons/clean/svg/header-sort-asc.svg` |
| `header-sort-desc` | Redesenho | `icons/clean/svg/header-sort-desc.svg` |
| `menu-chevron-right` | Redesenho | `icons/clean/svg/menu-chevron-right.svg` |
| `open-in-new-tab` | Redesenho | `icons/clean/svg/open-in-new-tab.svg` |
| `refresh` | Redesenho | `icons/clean/svg/refresh.svg` |
| `search` | Redesenho | `icons/clean/svg/search.svg` |
| `search-clear` | Redesenho | `icons/clean/svg/search-clear.svg` |
| `see-more` | Redesenho | `icons/clean/svg/see-more.svg` |
| `show-more-options` | Redesenho | `icons/clean/svg/show-more-options.svg` |
| `sort-asc` | Redesenho | `icons/clean/svg/sort-asc.svg` |
| `sort-desc` | Redesenho | `icons/clean/svg/sort-desc.svg` |
| `tab-close` | Redesenho | `icons/clean/svg/tab-close.svg` |
| `tab-new` | Redesenho | `icons/clean/svg/tab-new.svg` |
| `up` | Redesenho | `icons/clean/svg/up.svg` |

#### Tipos de arquivo: 30 papéis (Hayden 13, Redesenho 17, Fluent 0)

| Papel (nome do app) | Fonte | Arquivo |
|---|---|---|
| `archive` | Hayden | `Icons/folders/zip.ico` (também redesenhado; o Hayden vence) |
| `audio` | Hayden | `Icons/files/audio.ico` (também redesenhado; o Hayden vence) |
| `code` | Redesenho | `icons/clean/svg/code.svg` |
| `csv` | Redesenho | `icons/clean/svg/csv.svg` |
| `database` | Redesenho | `icons/clean/svg/database.svg` |
| `disk-image` | Redesenho | `icons/clean/svg/disk-image.svg` |
| `document-generic` | Hayden | `Icons/files/generic.ico` (também redesenhado; o Hayden vence) |
| `document-word` | Redesenho | `icons/clean/svg/document-word.svg` |
| `executable` | Hayden | `Icons/files/windowprogram.ico` (também redesenhado; o Hayden vence) |
| `file-bat` | Redesenho | `icons/clean/svg/file-bat.svg` |
| `file-config` | Hayden | `Icons/files/configuration.ico` (também redesenhado; o Hayden vence) |
| `file-css` | Redesenho | `icons/clean/svg/file-css.svg` |
| `file-dll` | Redesenho | `icons/clean/svg/file-dll.svg` |
| `file-hidden` | Redesenho | `icons/clean/svg/file-hidden.svg` |
| `file-lnk-overlay` | Hayden | `Icons/emblems/shortcutsmall.ico` (também redesenhado; o Hayden vence) |
| `file-msi` | Redesenho | `icons/clean/svg/file-msi.svg` |
| `file-ps1` | Redesenho | `icons/clean/svg/file-ps1.svg` |
| `file-unknown` | Hayden | `Icons/files/generic.ico` (também redesenhado; o Hayden vence) |
| `file-url` | Redesenho | `icons/clean/svg/file-url.svg` |
| `file-web` | Redesenho | `icons/clean/svg/file-web.svg` |
| `file-zero` | Hayden | `Icons/files/generic.ico` (também redesenhado; o Hayden vence) |
| `font` | Hayden | `Icons/files/font.ico` (também redesenhado; o Hayden vence) |
| `image` | Hayden | `Icons/files/image.ico` (também redesenhado; o Hayden vence) |
| `pdf` | Redesenho | `icons/clean/svg/pdf.svg` |
| `presentation` | Redesenho | `icons/clean/svg/presentation.svg` |
| `shortcut` | Redesenho | `icons/clean/svg/shortcut.svg` |
| `spreadsheet` | Redesenho | `icons/clean/svg/spreadsheet.svg` |
| `text-document` | Hayden | `Icons/files/text.ico` (também redesenhado; o Hayden vence) |
| `unknown` | Hayden | `Icons/files/generic.ico` (também redesenhado; o Hayden vence) |
| `video` | Hayden | `Icons/files/video.ico` (também redesenhado; o Hayden vence) |

<!-- END role-sources -->


## Unidade do sistema = o Tux do dono (onda 41)

**Pedido do dono:** «um svg pra substituir esses dois ícones que usam o logo do windows», corrigido depois: o Tux (que ele gerou) **só** substitui o disco rígido com o
logotipo do Windows (`Icons/devices/drives/windows.ico`, papel `drive-system`, o «Windows (C:)» de Este Computador); o ícone do OneDrive **não muda**.

* **Arquivo e proveniência:** `icons/clean/source/tux-drive-owner.svg` (cópia byte a byte, sha256 `ead53fb5…3994711`, 4,1 KB, `viewBox 0 0 1254 1254`) → `icons/clean/svg/drive-system.svg`
  (camada 2, a mesma arte nos dois esquemas, sem `drive-system@16`/`.dark`). Papel `user-supplied` em `icons/clean/provenance.json`; licença do projeto (GPL-2.0-or-later);
  crédito cortesia «O mascote Tux foi criado por Larry Ewing» em `packaging/THIRD_PARTY_NOTICES.md` e `icons/clean/source/README.md`.
* **O que o app desenhava antes:** com o tema Windows e o cache baixado, o papel `drive-system` era do Hayden (o `.ico` com o logotipo); sem o `.ico`, o redesenho medido da
  unidade C: das capturas (e o `drive-system@16.svg` hintado). Os dois saíram: o primeiro do manifesto, o segundo do repositório. Fluent nunca mostrou o logotipo
  (`drive-system` não existe nele e cai em `drive`, o disco genérico) e **não mudou**.
* **O `windows.ico` saiu do download:** o manifesto passou de 41 para **40 arquivos** (`pcmanfm/data/windows-icons-manifest.json`, `tools/icons/windows-icon-roles.json`; a soma dos
  tamanhos de 2 728 288 para 2 673 814 bytes; os limites de 512 KB por arquivo e 8 MB no total não mudaram). O disclaimer do tema não cita contagem nem tamanho (nenhum texto mudou).
  `tools/icons/build_windows_manifest.py` recusa um papel que aponte para um arquivo aposentado (`RETIRED`) e `parseManifest` recusa um manifesto que o nomeie
  (`kRetiredFiles`/`retiredFiles()` em `explorerwindowsicons.cpp`): o logotipo nunca é baixado.
* **Cache de quem já baixou (41 arquivos):** a verificação olha só os arquivos do manifesto, então o cache antigo continua **válido** (nada é baixado de novo, nenhum aviso) e custa **uma**
  verificação completa no primeiro início (o carimbo era amarrado ao manifesto antigo); `load()` apaga o `windows.ico` que sobrou, o tema `win11-windows` gerado é refeito
  sem `drive-system.png`, e o papel nunca mais vem do `.ico` (a camada nova vence porque o `.ico` já não é papel de ninguém). `loadReadOnly` (o `--file-dialog` de outros programas) não apaga
  nada: se o tema gerado ainda é o antigo, fica em Fluent até o app iniciar uma vez (regra que já valia para qualquer mudança do manifesto).
* **Onde aparece:** só a página **Este Computador** (e o painel de detalhes dela) pede `drive-system` (`ExplorerComputerPage::iconForEntry`, volume `Sistema de arquivos`,
  todas as visualizações e tamanhos, passando pelo quadro «Equipamento» de `explorericonframe.cpp`). Painel de navegação, diálogo Abrir/Salvar, barra de endereço e propriedades usam os papéis
  `drive`/`usb`/`computer` (nunca `drive-system`): não mostravam o logotipo e não mudam. Busca por nome de tema (`QIcon::fromTheme("drive-system")`): `win11-windows` (sem o papel) →
  `win11-redrawn[-dark]` → o Tux.
* **Renderização no Qt (medida):** o QtSvg 6.8.3 **renderiza** `feGaussianBlur` (a suposição de que desenharia blocos duros não vale para o Qt empacotado: o original com filtros fica a
  0,3 a 2,2 de diferença média por canal do rsvg, 16 a 256 px, claro e escuro). O que mudou na cópia entregue ao app é **só** o necessário para as regras do projeto, não para este Qt:
  o verificador de clean room não aceita `<filter>` e o projeto pede Qt >= 6.6 (QtSvg < 6.7 ignora o filtro: sombra preta dura e halo verde chapado). Os dois desfoques viraram formas
  (gradiente radial para o halo, 14 elipses translúcidas para a sombra), `white` virou `#ffffff`; mesmo desenho, mesmas cores. Derivação reproduzível:
  `tools/icons/derive_tux_drive.py` (`--check` no teste). Contra o rsvg do ORIGINAL: derivado no rsvg 0,06 a 0,17; derivado no QtSvg 0,28 a 2,18 (16, 20, 24, 32, 48, 64, 256 px; claro e escuro);
  região do halo a 256 px 0,26 (um disco chapado: 2,28) e da sombra 1,82 (elipse dura: 4,64).
* **16 a 20 px:** sem variante simplificada: a 16 px o Tux (corpo preto, barriga branca, bico e pés amarelos) e o LED (pixel `#48AA1F`, glow ao redor) continuam distinguíveis; o teste confere LED e pés a 16, 20, 24, 32, 48, 64 e 256 px,
  claro e escuro, DPR 1, 1,5 e 2, pelo motor real.
* **Testes:** `tests/icons/tst_tuxdrive.cpp` (`tux-drive`): manifesto de 40 arquivos sem o `.ico`; cache sintético de 40 e de 41 arquivos (o «logotipo» é uma cor sólida sintética), o ícone resolvido é a arte
  entregue (igual, pixel a pixel, a `IconFrame::normalize` do SVG do recurso), com LED e pés, nunca a cor do arquivo aposentado; QtSvg x referência rsvg (`tests/icons/data/tux-reference/`, gerada com
  `rsvg-convert -w N` do original). `tests/icons/test_windows_icons.py` (`SystemDriveIsTheOwnersTux`): 40 arquivos, soma e limites, o arquivo aposentado recusado, nada no repositório com o hash dele,
  original intacto + derivação, proveniência, crédito.

## Histórico

Os documentos de ondas anteriores (`bars-alignment.md`, `hover-states.md`, `lists-wave6.md`, `details-pane.md`, `this-computer-page.md`, `window-corners.md`, `test-sigterm-segfaults.md`, `transient-menus.md`…) citam o tema «clean» e os sabores de build `clean|fluent` (`EXPLORER_ICON_THEME`, CTest `*-clean*`). Isso é **histórico**: a onda 15 removeu o tema como escolha, a opção de build, a caixa «redesenhados» e esses testes; existe um único sabor de build e o `.state/gate.sh` roda um só. A onda 16 trouxe de volta **só a arte** (`icons/clean`, gerador e verificador de clean room) como camada 2 do tema Windows; nenhum seletor voltou (`EXPLORER_ICON_THEME`, `Appearance/IconSet`, `setCleanIconSet`). Os documentos de processo do clean (`icons-clean*.md`, `icon-cleanroom-process.md`) foram apagados com os SVGs.

## Engrenagem do item "Opções" do menu "···" (onda 23; substitui a da onda 21)

**Arte fornecida pelo usuário** (onda 22b, `/home/pedro/Downloads/icone-engrenagem.svg`; cópia byte a byte em `icons/clean/source/icone-engrenagem.svg`, sha256
`734fe1d3…da70b`): engrenagem de 8 dentes, contorno `#C6C6C6` com traço 2 (viewBox 64), anel central r = 6 em `#49B6EE` traço 2. O desenho não foi alterado; é usado nos
**dois** temas de ícones:

* Tema Windows (camada 2, redesenho): `icons/clean/svg/settings.svg` (claro) e `settings.dark.svg` (escuro). Fluent: o painter `more-options` de `pcmanfm/explorerchrome.cpp`
  agora só **renderiza esse mesmo SVG** (`ExplorerIcons::redrawnArtPath`, `QSvgRenderer`, no tamanho em pixels de dispositivo, sem repintar à mão), então as duas camadas são
  idênticas pixel a pixel.
* **Recorte (declarado)**: o anexo tem 15 unidades de margem em volta da engrenagem (a tinta ocupa 34 de 64). Renderizado inteiro em 16 px o ícone sairia com 8,5 px e traço de
  0,5 px, bem menor que o glifo medido do Windows (caixa de tinta 16×16, traço 1 px, anel 6×6; w21). Por isso o `viewBox` dos SVG entregues é recortado na caixa da tinta
  (`14.21 14.21 35.58 35.58` = contorno + metade do traço): o desenho fica idêntico e o traço de 2 unidades vira 0,9 px (≈ o 1 px medido). Sem a escala −15 % da barra de comandos
  (é ícone de menu). Se o dono preferir o anexo inteiro (pequeno), basta trocar o `viewBox` dos dois SVG.
* **Escuro**: as cores do anexo (`#C6C6C6` / `#49B6EE`; contraste 8,2:1 e 6,1:1 contra o fundo do menu `#2C2C2C`, ≥ 3:1). **Claro (DERIVADO, INFERIDO)**: contorno `#3B3B3B`
  (10,6:1 contra o menu `#F9F9F9`) e anel `#0067C0` (5,4:1). O anexo só trazia o esquema escuro.
* Teste: `tests/chrome/tst_optionsicon.cpp` (`explorer-options-icon`): o pixel do menu = o SVG do anexo renderizado (verbatim, `QSvgRenderer`, cores trocadas no claro) em
  claro/escuro e DPR 1, 1,5, 2 e 4, nas duas camadas, mais contraste ≥ 3:1. RED com o ícone da onda 21: falha.


## Tamanho dos ícones (onda 25)

Os papéis de arquivo, pasta, unidade e sistema passam por um **quadro padrão por categoria** (`pcmanfm/explorericonframe.cpp`, ponto único a jusante das três camadas
e do Fluent, em tempo de execução; os `.ico` baixados não são tocados nem redistribuídos). A regra foi medida no Windows da VM e a tabela antes/depois está em
[icon-sizing.md](icon-sizing.md). Consequências para este documento: (1) um papel do Hayden é reescalado/centrado pelo quadro, usando o maior quadro embutido do `.ico`
reduzido com suavização (nunca ampliado além de 256 px sem aviso); (2) o redesenho e o Fluent passam pelo mesmo normalizador para ficarem na mesma escala; (3) as visões
de arquivos do libfm deixam de usar o tema freedesktop gerado (onde um quadro de 64 px ficava em 64 px numa caixa de 106) e usam `ExplorerFileIcon::fromInfo`.


## O diálogo Abrir / Salvar segue o tema escolhido no app (W31-icons)

Regra: o diálogo comum (`ExplorerFileDialog`) usa **sempre** o tema de ícones (e o esquema claro/escuro) escolhido no app principal, por qualquer caminho:

* **Dentro do app** («Abrir com», editor de menu de contexto, entrada de desktop): já seguia, porque o processo é o próprio app (`Application::applyIconThemeAtStartup`, troca ao vivo por `setWindowsIconTheme`, que também chega a um diálogo aberto).
* **`explorerqt --file-dialog open|save|folder [--profile NOME]`** (o processo que o backend de portal inicia para OUTROS aplicativos): até a 0.2.0 **ignorava** o perfil e ficava sempre em Fluent claro. Agora, depois do parse e do `QApplication` (como o idioma, `ExplorerLanguage::effectiveForDialog`), `ExplorerTheme::savedForDialog` + `ExplorerIconTheme::applyForDialog` leem `[Appearance] Theme` e `IconTheme` do `settings.conf` do perfil padrão ou de `--profile NOME` (**somente leitura**: nenhum `Settings`, nada criado ou gravado; arquivo ausente ou que não é regular = nada salvo = Fluent / sistema; nome de perfil inseguro = perfil padrão). `EXPLORER_ICON_SET` vale como no app.
  **Quem passa o `--profile`:** o backend do portal (`explorerqt-portal --backend`) passa o perfil gravado no registro do opt-in, que a página das Preferências grava ao «Ativar» ou em «Usar o perfil atual (NOME)» (`file-dialog-portal.md` §11); sem registro / nome inválido o CLI lê o perfil padrão, como antes. Foi a causa dos ícones Fluent no diálogo do Chrome Flatpak de quem usa `--profile visual-preview`.
* **Cache validado**: `WindowsIcons::loadReadOnly` confere os 40 hashes (e o cabeçalho ICO) como o app, **sem** apagar o cache inválido, **sem** renovar o carimbo (`~/.cache/explorerqt/windows-icons.verified` é do app), **sem** regenerar o tema por nome e **sem rede**: cache ausente, inválido ou com tema gerado desatualizado (o app o regenera no próximo início) = Fluent inteiro, a mesma regra do app. O CLI nunca baixa nada nem abre popup.
* **Quem decide cada ícone**: painel de navegação, barra de endereço, barra de comandos e rodapé pedem o ícone por **papel** (`ExplorerIcons::icon`, decide a cada pintura: Hayden > redesenho > Fluent); a lista de arquivos (pastas, tipos) pede por **nome de tema** (win11-windows → win11-redrawn[-dark] → Fluent), instalado por `ExplorerIcons::installTheme()`, que o CLI agora chama.
* Teste: `tests/filedialog/tst_fdicons.cpp` (`fd-icons`): ícones SINTÉTICOS (uma cor sólida por `.ico`), pixels do diálogo real, no app (Abrir/Salvar, claro/escuro, troca ao vivo) e no processo `explorerqt --file-dialog` com HOME e `settings.conf` privados (ganchos `EXPLORERQT_FD_TEST_ICONMANIFEST`, `EXPLORERQT_FD_TEST_GRAB`; só com `EXPLORER_TEST_HOOKS`). Para capturas, `EXPLORERQT_TEST_OPEN_FILE_DIALOG=open|save|folder` abre o diálogo do app sobre a primeira janela.
* Fora do alcance: a posição/tamanho do diálogo, o idioma (ver `file-dialog-core.md`) e o divisor da barra lateral não mudam.
