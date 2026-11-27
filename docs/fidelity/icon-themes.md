# Temas de ícones: Fluent (padrão) | Windows (opcional, baixado)

Onda 15. O tema «clean» (SVGs redesenhados à mão) **foi removido**. O app tem dois temas, escolhidos em tempo de execução:

| Tema | O que é | Onde estão os arquivos |
|---|---|---|
| **Fluent** (padrão) | Fluent UI System Icons, MIT, © Microsoft Corporation, recoloridos por `scripts/build_fluent_theme.py` | embutidos no executável (Qt resource); atribuição em `icons/fluent/LICENSE`, `icons/fluent/NOTICE`, `packaging/THIRD_PARTY_NOTICES.md` (`LICENSE.Fluent-MIT` nos pacotes) |
| **Windows** (opcional) | `.ico` do repositório de terceiros [HaydenReeve/WindowsIcons](https://github.com/HaydenReeve/WindowsIcons) | **só** no computador do usuário, em `<AppDataLocation>/icons-windows` (modo 0700), depois que ele aceitar o aviso. **Nenhum ícone do Windows está no repositório git, nos recursos do executável ou em qualquer pacote.** |

Fatos do repositório de origem (medidos em 27/11/2026): arquivado, é um fork, **sem licença**, 521 `.ico` (83 MB) em `Icons/{applications,devices,emblems,files,folders,objects}`, e o README admite que os ícones vêm de `imageres.dll`, `shell32.dll` etc. do Windows. Os ícones são propriedade da Microsoft. O dono do projeto decidiu oferecer o tema como escolha do usuário, **assumindo o risco**; por isso o projeto não os distribui e o programa avisa o usuário antes de baixar.

## Interface

* **Preferências > Exibição** e **Opções de Pasta > Geral**: «Tema de ícones: Fluent (padrão) | Windows», a nota «Os ícones do Windows são baixados após sua confirmação.» e o botão **Remover ícones baixados** (habilitado só se há arquivos baixados). As duas páginas mostram o mesmo estado (`ExplorerIconTheme::changed`) e a troca vale **na hora**, em todas as janelas abertas, sem reiniciar: `Application::setWindowsIconTheme` troca o tema freedesktop gerado do conjunto verificado, reinstala o tema do app e envia `ThemeChange` às janelas. A escolha não espera OK/Aplicar (baixar não pode ser adiado), e «Restaurar Padrões» não a altera.
* Chave: `[Appearance] IconTheme=fluent|windows` no `settings.conf`; ausente ou desconhecida = **Fluent**. A chave antiga `IconSet` (tema clean) é ignorada e apagada no próximo salvamento: **nunca** aciona download. A variável `EXPLORER_ICON_SET=fluent|windows` (testes e capturas) vence a configuração e também **nunca** baixa nada.
* **Popup «Usar ícones do Windows»** (`ExplorerMessageBox`, perfil Confirm), **sempre** que o usuário seleciona Windows vindo de Fluent, mesmo com os arquivos já no disco. Conteúdo: (a) propriedade da Microsoft, não faz parte do software nem é distribuído por ele; (b) serão baixados agora da internet de um repositório de terceiros (nome, URL e commit), sem licença declarada e sem relação com o projeto nem com a Microsoft; (c) por conta e risco, uso pessoal, verificar os termos da Microsoft e a lei do país; (d) nada sobre o usuário é enviado; (e) pode voltar ao Fluent e apagar os arquivos quando quiser. Botões «Baixar e usar» / **Cancelar (padrão)**; Esc, o X e Alt+F4 = Cancelar; escudo de entrada de 400 ms (Enter/Espaço no início são descartados, Esc não). Textos em `tr()` (pt-BR, en e en_GB via `tools/i18n`). Contraste ≥ 4,5:1 medido nos pixels da janela real, claro e escuro.
* Falha em qualquer ponto (sem internet, hash divergente, arquivo sumiu do repositório arquivado, redirecionamento, tamanho, cabeçalho) = caixa do app com o motivo, **Fluent continua**, o diretório parcial é apagado. Nada é aplicado pela metade. Cancelar a barra de progresso volta ao Fluent sem erro.

## Download: o que garante a segurança

1. **Só o subconjunto usado**: 41 arquivos (≈ 2.7 MB), listados em `pcmanfm/data/windows-icons-manifest.json` (compilado como recurso; **só nomes, tamanhos e sha256**, nenhum ícone). Gerado por `tools/icons/build_windows_manifest.py` a partir de `tools/icons/windows-icon-roles.json`; o programa nunca roda esse script.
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
* `tests/icons/tst_fluentapp.cpp`: o combo tem 2 itens e Fluent é o padrão; nenhum `QDialogButtonBox`/`QPushButton` do app tem ícone.

## Botões dos diálogos sem ícone

Os botões OK, Cancelar, Aplicar, Fechar, Ajuda… do Windows são só texto. Com um tema de plataforma GNOME/Cinnamon o Qt devolvia `SH_DialogButtonBox_ButtonsHaveIcons = 1` e vestia os botões de `QDialogButtonBox` com `dialog-ok`/`dialog-cancel`/`dialog-apply` (OK com check verde, Cancelar com X vermelho, Aplicar com check cinza em «Opções de Pasta»). `PCManFM::ProxyStyle::styleHint` agora responde 0, para todo o app (Opções de Pasta, Preferências, Sobre, Conectar, Renomear em lote, lançador…); as caixas do motor L1 já não tinham ícones nos botões. Teste RED (xcb, `QT_QPA_PLATFORMTHEME=gnome`): `tst_fluentapp dialogButtonBoxesOfTheAppHaveNoIcons` falhava com o hint em 1; GREEN depois do conserto; `tst_explorerfolderoptions everyButtonOfTheDialogIsTextOnly` confere tamanho 73×21, OK padrão e Aplicar desabilitado.

## Mapeamento papel → arquivo

O tema Windows cobre **lugares, unidades e tipos de arquivo**: o repositório só tem ícones de objetos coloridos (pastas, unidades, tipos de arquivo, emblemas, aplicativos), **não glifos de comando**. Cada papel do app sem arquivo equivalente usa o ícone **Fluent do mesmo papel** (por papel, sem quebrar nada). Total de papéis do app: 167; com equivalente Windows: 48; só Fluent: 119. Os nomes entre crases são os papéis do app (nomes do mapeamento Fluent; os sinônimos freedesktop de cada papel estão em `tools/icons/windows-icon-roles.json`). Caminhos relativos a `Icons/` do commit fixado.

### Árvore e lugares (Este Computador, Rede, Lixeira, unidades): 33 de 43 papéis com ícone do Windows

| Papel (nome do app) | Arquivo no repositório (`Icons/…`) |
|---|---|
| `expand` | — (fica em **Fluent**) |
| `collapse` | — (fica em **Fluent**) |
| `home` | — (fica em **Fluent**) |
| `desktop` | `folders/desktop.ico` |
| `downloads` | `folders/downloads.ico` |
| `documents` | `folders/documents.ico` |
| `pictures` | `folders/pictures.ico` |
| `music` | `folders/music.ico` |
| `videos` | `folders/videos.ico` |
| `computer` | `devices/monitors/monitor.ico` |
| `drive` | `devices/drives/drive.ico` |
| `usb` | — (fica em **Fluent**) |
| `optical-drive` | `devices/drives/disc.ico` |
| `network` | `folders/network.ico` |
| `trash` | `objects/recyclebinempty.ico` |
| `onedrive` | `folders/onedrive.ico` |
| `favorites` | `folders/favorites.ico` |
| `shared-folder` | `folders/share.ico` |
| `folder` | `folders/folder.ico` |
| `folder-open` | `folders/folder.ico` |
| `folder-empty` | `folders/folder.ico` |
| `folder-with-items` | `folders/filled.ico` |
| `folder-zip` | `folders/zip.ico` |
| `drive-system` | `devices/drives/windows.ico` |
| `drive-network` | `devices/drives/network.ico` |
| `drive-network-disconnected` | `devices/drives/networkdelete.ico` |
| `recycle-bin-empty` | `objects/recyclebinempty.ico` |
| `recycle-bin-full` | `objects/recyclebinfull.ico` |
| `pin` | — (fica em **Fluent**) |
| `folder-hidden` | — (fica em **Fluent**) |
| `folder-contacts` | `folders/contacts.ico` |
| `folder-saved-games` | `folders/games.ico` |
| `folder-links` | `folders/links.ico` |
| `folder-searches` | `folders/search.ico` |
| `library-documents` | `objects/libraries/documents.ico` |
| `library-pictures` | `objects/libraries/pictures.ico` |
| `library-music` | `objects/libraries/music.ico` |
| `library-videos` | `objects/libraries/videos.ico` |
| `tree-expand` | — (fica em **Fluent**) |
| `pin-nav` | — (fica em **Fluent**) |
| `pin-to-quick-access` | — (fica em **Fluent**) |
| `add-to-favorites` | — (fica em **Fluent**) |
| `user-home` | `folders/user.ico` |

### Tipos de arquivo: 13 de 30 papéis com ícone do Windows

| Papel (nome do app) | Arquivo no repositório (`Icons/…`) |
|---|---|
| `document-generic` | `files/generic.ico` |
| `text-document` | `files/text.ico` |
| `document-word` | — (fica em **Fluent**) |
| `spreadsheet` | — (fica em **Fluent**) |
| `presentation` | — (fica em **Fluent**) |
| `pdf` | — (fica em **Fluent**) |
| `image` | `files/image.ico` |
| `audio` | `files/audio.ico` |
| `video` | `files/video.ico` |
| `archive` | `folders/zip.ico` |
| `code` | — (fica em **Fluent**) |
| `executable` | `files/windowprogram.ico` |
| `csv` | — (fica em **Fluent**) |
| `shortcut` | — (fica em **Fluent**) |
| `font` | `files/font.ico` |
| `database` | — (fica em **Fluent**) |
| `disk-image` | — (fica em **Fluent**) |
| `unknown` | `files/generic.ico` |
| `file-unknown` | `files/generic.ico` |
| `file-lnk-overlay` | `emblems/shortcutsmall.ico` |
| `file-bat` | — (fica em **Fluent**) |
| `file-config` | `files/configuration.ico` |
| `file-css` | — (fica em **Fluent**) |
| `file-dll` | — (fica em **Fluent**) |
| `file-hidden` | — (fica em **Fluent**) |
| `file-msi` | — (fica em **Fluent**) |
| `file-ps1` | — (fica em **Fluent**) |
| `file-url` | — (fica em **Fluent**) |
| `file-web` | — (fica em **Fluent**) |
| `file-zero` | `files/generic.ico` |

### Barra de comandos: 0 de 56 papéis com ícone do Windows

| Papel (nome do app) | Arquivo no repositório (`Icons/…`) |
|---|---|
| `plus` | — (fica em **Fluent**) |
| `new` | — (fica em **Fluent**) |
| `cut` | — (fica em **Fluent**) |
| `copy` | — (fica em **Fluent**) |
| `paste` | — (fica em **Fluent**) |
| `rename` | — (fica em **Fluent**) |
| `share` | — (fica em **Fluent**) |
| `delete` | — (fica em **Fluent**) |
| `sort` | — (fica em **Fluent**) |
| `view` | — (fica em **Fluent**) |
| `more` | — (fica em **Fluent**) |
| `properties` | — (fica em **Fluent**) |
| `open` | — (fica em **Fluent**) |
| `filter` | — (fica em **Fluent**) |
| `new-folder` | — (fica em **Fluent**) |
| `link` | — (fica em **Fluent**) |
| `select-all` | — (fica em **Fluent**) |
| `select-none` | — (fica em **Fluent**) |
| `invert-selection` | — (fica em **Fluent**) |
| `view-details` | — (fica em **Fluent**) |
| `view-list` | — (fica em **Fluent**) |
| `view-tiles` | — (fica em **Fluent**) |
| `view-content` | — (fica em **Fluent**) |
| `view-large-icons` | — (fica em **Fluent**) |
| `view-medium-icons` | — (fica em **Fluent**) |
| `view-small-icons` | — (fica em **Fluent**) |
| `compress-to-zip` | — (fica em **Fluent**) |
| `extract-all` | — (fica em **Fluent**) |
| `unpin` | — (fica em **Fluent**) |
| `stop` | — (fica em **Fluent**) |
| `history` | — (fica em **Fluent**) |
| `open-with` | — (fica em **Fluent**) |
| `send-to` | — (fica em **Fluent**) |
| `open-in-new-window` | — (fica em **Fluent**) |
| `copy-as-path` | — (fica em **Fluent**) |
| `give-access-to` | — (fica em **Fluent**) |
| `send-to-phone` | — (fica em **Fluent**) |
| `open-file-location` | — (fica em **Fluent**) |
| `ai-actions` | — (fica em **Fluent**) |
| `set-as-wallpaper` | — (fica em **Fluent**) |
| `rotate-right` | — (fica em **Fluent**) |
| `rotate-left` | — (fica em **Fluent**) |
| `group-by` | — (fica em **Fluent**) |
| `view-extra-large-icons` | — (fica em **Fluent**) |
| `menu-view-large-icons` | — (fica em **Fluent**) |
| `menu-view-details` | — (fica em **Fluent**) |
| `view-compact` | — (fica em **Fluent**) |
| `show-item-checkboxes` | — (fica em **Fluent**) |
| `show-file-extensions` | — (fica em **Fluent**) |
| `show-hidden-items` | — (fica em **Fluent**) |
| `settings` | — (fica em **Fluent**) |
| `recycle-restore-all` | — (fica em **Fluent**) |
| `recycle-restore-selected` | — (fica em **Fluent**) |
| `eject` | — (fica em **Fluent**) |
| `recycle-empty` | — (fica em **Fluent**) |
| `terminal` | — (fica em **Fluent**) |

### Navegação: 0 de 24 papéis com ícone do Windows

| Papel (nome do app) | Arquivo no repositório (`Icons/…`) |
|---|---|
| `back` | — (fica em **Fluent**) |
| `forward` | — (fica em **Fluent**) |
| `up` | — (fica em **Fluent**) |
| `refresh` | — (fica em **Fluent**) |
| `search` | — (fica em **Fluent**) |
| `tab-close` | — (fica em **Fluent**) |
| `tab-new` | — (fica em **Fluent**) |
| `chevron-right` | — (fica em **Fluent**) |
| `chevron-left` | — (fica em **Fluent**) |
| `chevron-down` | — (fica em **Fluent**) |
| `chevron-up` | — (fica em **Fluent**) |
| `sort-asc` | — (fica em **Fluent**) |
| `sort-desc` | — (fica em **Fluent**) |
| `see-more` | — (fica em **Fluent**) |
| `search-clear` | — (fica em **Fluent**) |
| `header-sort-asc` | — (fica em **Fluent**) |
| `header-sort-desc` | — (fica em **Fluent**) |
| `open-in-new-tab` | — (fica em **Fluent**) |
| `show-more-options` | — (fica em **Fluent**) |
| `menu-chevron-right` | — (fica em **Fluent**) |
| `addressbar-home` | — (fica em **Fluent**) |
| `addressbar-gallery` | — (fica em **Fluent**) |
| `addressbar-computer` | — (fica em **Fluent**) |
| `addressbar-network` | — (fica em **Fluent**) |

### Janela e diálogos: 2 de 14 papéis com ícone do Windows

| Papel (nome do app) | Arquivo no repositório (`Icons/…`) |
|---|---|
| `minimize` | — (fica em **Fluent**) |
| `maximize` | — (fica em **Fluent**) |
| `restore` | — (fica em **Fluent**) |
| `close` | — (fica em **Fluent**) |
| `panel-nav` | — (fica em **Fluent**) |
| `panel-details` | — (fica em **Fluent**) |
| `panel-preview` | — (fica em **Fluent**) |
| `check` | — (fica em **Fluent**) |
| `radio-bullet` | — (fica em **Fluent**) |
| `checkbox-unchecked` | — (fica em **Fluent**) |
| `checkbox-checked` | — (fica em **Fluent**) |
| `menu-check` | — (fica em **Fluent**) |
| `dialog-warning` | `emblems/alert.ico` |
| `dialog-file-delete` | `files/delete.ico` |

### O que ficou sem equivalente, em resumo

* **Barra de comandos (56), navegação (24) e janela/diálogos (12 de 14)**: o repositório não tem glifos monocromáticos de comando (Voltar, Novo, Recortar, Copiar, Colar, Renomear, Compartilhar, Excluir, Classificar, Exibir, Detalhes, chevrons, botões de janela, caixas de seleção). Há objetos coloridos que lembram alguns (`objects/scissors`, `files/copy`, `objects/clipboard`, `emblems/share`, `emblems/refresh`, `objects/pin`, `objects/magnifier`), mas misturar esses ícones coloridos de 32+ px num glifo de 16–20 px quebraria a barra; **não foram usados**.
* **Lugares e tipos de arquivo**: sem arquivo no repositório para papéis como `usb`, `pdf`, `spreadsheet`, `presentation`, `code`, `csv`, `database`, `disk-image`, `shortcut`: ficam em Fluent.
* Mistura no mesmo painel (ícone Windows para pastas, Fluent para o resto) é esperada e documentada na interface pela nota do combo.

## Histórico

Os documentos de ondas anteriores (`bars-alignment.md`, `hover-states.md`, `lists-wave6.md`, `details-pane.md`, `this-computer-page.md`, `window-corners.md`, `test-sigterm-segfaults.md`, `transient-menus.md`…) citam o tema «clean» e os sabores de build `clean|fluent` (`EXPLORER_ICON_THEME`, CTest `*-clean*`). Isso é **histórico**: a onda 15 removeu o tema, a opção de build e esses testes; existe um único sabor de build (Fluent) e o `.state/gate.sh` roda um só. Os documentos de processo do clean (`icons-clean*.md`, `icon-cleanroom-process.md`) foram apagados com os SVGs.
