# Ícones clean room (fase 7): ferramental e tema `win11-clean`

Estado de `phase7/wired2` (D1–D6 + app + ligação da UI nas três frentes: moldura/comandos, superfícies, diálogos): 151 de 162 nomes têm desenho
(284 SVG em `icons/clean/svg/`, incluindo variantes de tamanho e `.dark`). Dos 11 nomes sem desenho,
seis têm fallback Fluent e cinco não têm arte nos dois conjuntos. O app compila **os dois** conjuntos no mesmo binário e escolhe em execução (secção
"Como funciona"). **Risco legal: ver o fim deste arquivo. Não publicar (release/.deb) com `clean` sem decisão do dono.**
As regras do processo (fonte = só a tela da VM, sem traçado automático, capturas fora do repositório, SVG limpo) estão em
`docs/fidelity/icon-cleanroom-process.md` e são validadas por código, não só por convenção.

## Como funciona (integração no app)

| Peça | Detalhe |
|---|---|
| Compilação | `-DEXPLORER_ICON_THEME=clean` (**padrão nesta branch**) embute `clean_icons` (`:/icons/win11-clean[-dark]/…`, `:/icons/clean-names.json`, `:/icons/clean-aliases.json`) **ao lado** do `fluent_icons`, e define `EXPLORER_ICON_THEME_CLEAN` só em `explorericons.cpp`. `=fluent`: o qrc clean não entra no binário e tudo é Fluent. A opção **não** escolhe o que o usuário vê: só se o conjunto existe. |
| Escolha em execução | `EXPLORER_ICON_SET=clean\|fluent` (ambiente, vence tudo; valor desconhecido é ignorado) > `Appearance/IconSet` em `settings.conf` (`clean` \| `fluent`; ausente ou inválido = `clean`) > `clean`. Sem o qrc clean (`=fluent`) é sempre Fluent. |
| Interface | Opções de Pasta ▸ Geral: caixa **"Usar ícones estilo Windows (redesenhados)"** (`cleanIconSet`). Aplicar/OK troca **ao vivo** em todas as janelas abertas; Cancelar descarta; **Restaurar Padrões** marca a caixa (padrão = clean) e só vale ao aplicar. Se `EXPLORER_ICON_SET` estiver definida a caixa avisa no tooltip que o ambiente tem precedência. |
| Troca ao vivo | `Application::setCleanIconSet(bool)` (mesmo mecanismo da troca claro/escuro): guarda a preferência, `ExplorerIcons::installTheme()` (tema e fallback do Qt = `win11-clean[-dark]` ou `win11-fluent[-dark]`), `Fm::IconInfo::updateQIcons()` (ícones do libfm), `QEvent::ThemeChange` em cada janela → `MainWindow::applyExplorerTheme()` refaz a folha de estilo (chevron/fechar aba/lupa são arquivos de ícone), a barra lateral e a barra de comandos. |
| Fallback Fluent | Um nome só tem arte clean se o mapeamento tem `file`. Senão: a busca por tema do Qt cai no Fluent pelo `Inherits=win11-fluent[-dark]`; `ExplorerIcons::resourcePath()/icon()` consultam o registro Fluent e, para aliases novos que o Fluent não conhece (`drive-removable`, por exemplo), o `clean-aliases.json` (alias de nome não redesenhado → nome canônico → Fluent). |
| Variantes por tamanho | `ExplorerIcons::icon()` virou um motor (`ThemedSvgEngine`) que guarda só o **nome** e resolve o arquivo na hora de pintar: tamanho pedido em **pixels de dispositivo** (tamanho lógico × DPR); se existir `<nome>@N.svg` com N = esse tamanho exato, usa-o (`NxN/<contexto>/`), senão o `scalable`. 16 px → arte `@16`, 32 → `@32`, 48 → `@48` onde existe (as quatro `library-*`), outros → base. Com DPR 2 um ícone de 16 lógicos usa o `@32`. O cache do motor inclui tamanho, DPR, modo, estado, esquema **e conjunto**; por isso um ícone criado antes (barra de comandos) segue a troca de conjunto/claro-escuro sem ser recriado. A busca por tema do Qt (`QIcon::fromTheme`, usada pelo libfm) prefere a variante exata no tema (comprovado a 1× para `@16`, `@32` e `@48`). Em DPR fracionário não há equivalência: o `pixmap` do Qt/libfm pode escolher o escalável onde o motor próprio usa `@N` (ver [icons-clean-dpr.md](icons-clean-dpr.md)). |
| Claro/escuro | Colorido sem `.dark.svg`: o mesmo arquivo nos dois esquemas (sem recolorir arte desenhada). Monocromático: `currentColor`/`{{ink}}` viram a cor da paleta (`palette.json`, `fill_light/fill_dark`) em cada tema gerado. Fluent sem arquivo dark continua passando por `recolorForDark`. |
| Estados | Disabled = Normal a 0,36 de opacidade, como no Fluent. |

Como alternar sem recompilar: `EXPLORER_ICON_SET=fluent win11-explorer-qt` (só neste processo), ou desmarcar a caixa em
Opções de Pasta, ou `Appearance/IconSet=fluent` em `settings.conf`. A caixa está na aba Geral, que tem altura fixa de 487 px:
para caber (uma linha de 18 px) o espaçamento vertical da metade de baixo foi apertado (espaço entre blocos 8→3 px, margem
inferior 7→2, bloco "Privacidade" 5/7→4/4), a primeira pasta sobe 5 px e a linha do menu clássico (2 linhas + Restaurar
Padrões) ficou intacta, logo abaixo da nova linha; conferido por captura offscreen e por teste (nada fora da página, nenhum
rótulo com quebra de linha cortado).

### Pontos de uso (auditados)

- **Via `ExplorerIcons::icon()`** (seguem o conjunto, o esquema e o tamanho): barra de navegação, barra de comandos (`CommandToolBar`, `AccentIcon`),
  painel lateral (`explorerstyle_nav`), menu "Mais", ícone da janela/abas do cromo, setas e lupa da folha de estilo (arquivos).
- **Via tema do Qt/libfm** (seguem pelo `Inherits`/`ThemeChange`): lista de arquivos e pastas (nomes freedesktop/MIME → aliases do clean),
  Propriedades (ícone do arquivo, `Fm::IconInfo`), abas (`QIcon::fromTheme("folder")`), diálogos do libfm, menus do libfm.
- **Ilustrações das Opções de Pasta** (pasta, documento, Privacidade): agora `ExplorerIcons::icon("folder"/"text-document"/"documents")`
  (antes arquivos do tema legado `icons/explorer`) e são atualizadas ao aplicar a troca. O ícone do app (`win11-explorer-qt`) continua
  o legado de `icons/explorer` (é o ícone instalado, não parte do tema).
- **Sem desenho clean:** `open`, `filter`, `new-folder`, `link`, `usb` e `onedrive` herdam Fluent;
  `unpin`, `stop`, `history`, `send-to` e `give-access-to` não têm desenho nos dois conjuntos. O alias
  `drive-removable` resolve no wrapper `ExplorerIcons::icon()`, mas não por `QIcon::fromTheme()`; os aliases
  `window-*` têm arquivos no tema clean e a moldura os pinta (ver a seção D5/D6 abaixo).

### D5/D6: o que está ligado à UI e o que não está (`phase7/wired2`, código 78428a5)

Esta seção descreve a matriz **real** da branch `phase7/wired2` (frentes de moldura/comandos, superfícies e diálogos, mais as
correções das revisões: ✕ da busca, chevrons, realce de Mostrar, helper de ícone dos diálogos). Substitui o texto da base `962d191`.

Regra comum às superfícies ligadas: o SVG Clean só é usado se o conjunto Clean está ativo **e** o nome tem arte Clean nos dois
esquemas (`ExplorerIcons::hasCleanArt`, ou `cleanSetActive()` + `resourcePath(nome)` contendo `win11-clean`, ou o helper
`ExplorerCleanIcon::cleanArt()`, que ainda exige que o motor devolva um ícone não nulo), decidido **a cada pintura/abertura**;
senão vale o pintor/ícone anterior (Fluent, nomes sem arte). A troca Clean↔Fluent ao vivo repinta sem recriar widgets
(`SeamIcon` na moldura; reaplicação a cada abertura nos menus). Detalhes de status/cabeçalho/árvore/Visualizar em
[icons-clean-ws2.md](icons-clean-ws2.md). "Ligado" quer dizer que o pintor consome o SVG e que há teste (pixel, contraste,
troca ao vivo); **não** quer dizer paridade com o Windows, que só existe onde houver medida citada. Esta tabela não traz medida
nova da VM; contrastes citados são razões WCAG do raster do app.

**Ligado**

| Superfície | Nomes | Onde | Observação |
|---|---|---|---|
| Moldura (D5) | `minimize`, `maximize`, `restore`, `close` | `CaptionButton::paintEvent` (`explorerchrome.cpp`) | Mesmo botão 46×30; `restore` vem de `isMaximized()`; o SVG (canvas 16 px) é rasterizado no DPR do dispositivo, recolorido com a tinta do estado (desabilitado = cor de texto desabilitado, não o fade de 36 %; fechar em hover = branco sobre vermelho) e alinhado a pixel físico em qualquer DPR. |
| Busca / limpar (D5) | `search`, `search-clear` | `syncSearchActions`/`syncSearchClearVisibility` (`explorerchrome.cpp`) | **Só no Clean**: o limpar nativo do `QLineEdit` é desligado e entra uma `QAction` trailing `search-clear`, visível só com texto; a lupa (`search`) é sempre re-adicionada por último. O ✕ é sincronizado com o texto também quando o campo é alterado com sinais bloqueados (`updateExplorerSearch`: Esc, troca de aba, mudança de pasta). Mesma semântica do botão nativo (`clear()` + `textEdited("")` uma vez; nada em campo vazio). No Fluent segue o limpar nativo. |
| Barra de comandos (D5) | `cut`, `copy`, `rename`, `share` | `accentIcon` → `SeamIcon` + `AccentIcon` (`explorerchrome.cpp`) | O Clean devolve o SVG **duotônico** (tinta + acento, com gêmeo `.dark`); o `SourceIn` na cor de acento fica só no Fluent. Colar, Excluir e Novo seguem os `LineIcon` anteriores. |
| Menu Mais (D6) | `compress-to-zip`, `pin-to-quick-access`, `add-to-favorites` (continua desabilitada), `copy-as-path`, `select-all`, `select-none`, `invert-selection`, `properties`, `settings` | `moreIcon`/`SeamIcon` em `setupExplorerChrome` | Cada linha cai, por item, no `LineIcon`/ícone Fluent antigo quando não há arte Clean. |
| Botão Detalhes (D5/D6) | `panel-details` | `SeamIcon` em `setupExplorerChrome` | Continua desabilitado (sem painel). |
| Chevron do botão ⌄ (menu avançado) | `chevron-down` | `SeamIcon` com `kCleanChevronScale` = 1,5 (`explorerchrome.cpp`) | A arte Clean tem pouca tinta na caixa de 16 unidades; é desenhada 1,5× maior (recorte central) e a `QToolButton` de 20 px usa 16/20 disso para casar com o indicador QSS. O Fluent não é escalado. |
| QSS: chevrons dos botões Novo/Classificar/Visualizar | `chevron-down` | `QToolButton::menu-indicator` (`@chevronDown@`, `@chevronBox@`, `@chevronRight@`, `@chevronRightNew@`) | Clean: caixa do indicador 24 px (16 × 1,5) com o `right:` compensado para manter o mesmo centro; Fluent: 8×8 e `right:14/13px` inalterados (o teste confere o texto da folha de estilo). O indicador do botão Mais/⌄ é `image:none` (o ícone do botão é o chevron). O app exige no raster ≥ 5×3 px lógicos de tinta, ≤ 9 px de largura e ≥ 3:1 sobre a barra (`cleanDropdownChevronsHaveTheMeasuredSizeAndContrast`, 1×, 1,5× e 2×). |
| QSS: seta de submenu dos menus modernos | `menu-chevron-right` | `QMenu::right-arrow` na folha da janela (`explorerchrome.cpp`) | Só no Clean. O menu de contexto clássico tem a sua regra própria, mais específica (PNG medido), e não vê esta. Limite declarado abaixo. |
| Barra de status | `view-details`, `view-large-icons` | `ModeButton::paintEvent` (`statusbar.cpp`) | Ver ws2. |
| Cabeçalho da lista | `header-sort-asc`, `header-sort-desc` | `PE_IndicatorHeaderArrow` (`explorercontent.cpp`) | Duas artes distintas (não é espelho); posição pela tinta da crescente, deslocamento em pixels de dispositivo. Ver ws2 e o limite de contraste abaixo. |
| Árvore do painel lateral | `tree-expand` (recolhido; girado 90° e na tinta do texto quando expandido), `pin-nav` | `NavDelegate::paint` (`explorerstyle_nav.cpp`) | Ver ws2. Os chevrons só aparecem com o ponteiro sobre o painel. |
| Menu Visualizar | `view-extra-large-icons`, `menu-view-large-icons`, `view-medium-icons`, `view-small-icons`, `view-list`, `menu-view-details`, `view-tiles`, `view-content` (Blocos e Conteúdo **continuam desabilitados**), `show-hidden-items` (ação real Ctrl+H de Mostrar) | `MainWindow::setupExplorerViewMenu` (`mainwindow.cpp`) | Reaplicado a cada abertura. Como o ícone de `show-hidden-items` substitui a marca de seleção sob QSS, o submenu Mostrar (`menuViewShow`) recebe o realce `::item:checked:!selected` das linhas de modo: antes, marcado e desmarcado eram idênticos (0 px de diferença nos testes). O menu de contexto clássico (`fillContextViewMenu`) não leva ícones. |
| Opções de Pasta (D5) | `checkbox-unchecked`, `checkbox-checked` (13×13) | `OptionsCheckBox` + `OptionsStyle::drawPrimitive` (`explorerfolderoptions.cpp`), `ExplorerCleanIcon::checkboxArt` | A arte só substitui o **indicador**; rótulo, mnemônico e foco são os do estilo (`QCheckBox::paintEvent`), idênticos ao caminho Fluent. Se o motor devolve ícone nulo, volta ao pintor anterior. |
| Propriedades (D5) | `checkbox-unchecked`, `checkbox-checked` | `ClassicCheck` (`explorerproperties.cpp`) | Mesma regra, com o mesmo fallback do ícone nulo para o pintor. |
| Aviso de Propriedades (D6) | `dialog-warning` | `QMessageBox::setIconPixmap` no DPR da caixa (`explorerproperties.cpp`) | Só o ícone de **aviso**; sem arte/ícone nulo mantém o ícone Warning do estilo. |
| Menus de contexto modernos (D6) | `open-in-new-tab`, `open-in-new-window`, `terminal` | `menuIcon()` em `view.cpp`; `terminal` também no clássico (`explorercontextmenu.cpp`) | Cada um com fallback ao `QIcon::fromTheme`. |

**Lacunas declaradas (não ligado, ou ligado com limite)**

| Item | Estado |
|---|---|
| Filtro legado do `TabPage` (`FilterBar`, `tabpage.cpp`) | `QLineEdit::setClearButtonEnabled(true)` com o limpar **nativo**; `search-clear` vale só na busca do cabeçalho (`explorerSearch`). |
| Chevron de submenu do menu **clássico** | O menu clássico tem `QMenu::right-arrow` próprio só se `arrowImage()` (`explorercontextmenu.cpp`) consegue gravar o PNG no cache. Com o cache **não gravável** (`arrowImage()` vazio) ele não tem regra própria e herdaria a seta clean da folha da janela. Só há um comentário no código (`explorerchrome.cpp`, ~1402); **o comentário erra a justificativa**: diz que "QSS cannot unset an inherited image", mas o mesmo arquivo usa `image:none` (~1364) para o indicador dos botões Mais/⌄, então um `QMenu::right-arrow { image:none }` na folha do menu clássico seria possível. Não foi feito nem corrigido o comentário nesta rodada (o código compilado e testado é o 78428a5). Sem teste para o cenário. |
| Seta de ordenação **decrescente** a 1× | Abaixo do gate de 3:1 (2–3 px conectados; `QEXPECT_FAIL` só nesse caso em `sortArrowsStayLegibleInBothSchemes`, claro e escuro), mas **fiel à referência**: a própria referência da VM mede 3,69:1 (claro) e 4,70:1 (escuro) e 3 px conectados (ver [icons-clean-d5.md](icons-clean-d5.md), "Contraste da seta de ordenação"). Nosso SVG: 3,41 e 4,58. A 1,5× e 2× passa. Engrossar o traço piora a similaridade medida. |
| Menu Classificar | `sort-asc`/`sort-desc` chegam por `view-sort-ascending/descending` do `.ui` via tema, sem ligação nova: "Ascending" e "Descending" **não têm ícones distintos** (mesmo desenho de linhas, não indicam direção). |
| Caixas tri-state e desabilitadas | `OptionsCheckBox`/`ClassicCheck` mantêm o pintor próprio nesses estados; `checkbox-indeterminate` e as variantes desabilitadas não são consumidos. |
| Submenu Mostrar | A placa `:checked` (`QMenu#menuViewShow::item:checked:!selected`) está na folha do menu sem condição de conjunto: **também aparece no Fluent**. Os demais itens de Mostrar (`show-item-checkboxes`, `show-file-extensions`, `view-compact`, `panel-nav`, `panel-preview`, `radio-bullet`, `menu-check`) não têm operação no app; só `show-hidden-items` ganhou ícone. |
| Menu de contexto **clássico** | Continua sem ícones, exceto Terminal (`terminal`). |
| Diálogos de pergunta e erro | `QMessageBox` Question e Critical (e `dialog-question`/`dialog-error`) inalterados: só o Warning de Propriedades foi ligado. |
| Itens do menu moderno sem operação no app | `show-more-options`, `open-with`, `send-to-phone`, `open-file-location`, `extract-all`, `ai-actions`, `set-as-wallpaper`, `rotate-*`, `group-by`, `recycle-*`, `eject`: nenhuma ação os usa. |
| Nomes sem arte | Sem desenho Clean (herdam Fluent): `open`, `filter`, `new-folder`, `link`, `usb`, `onedrive`. Sem desenho em nenhum conjunto: `unpin`, `stop`, `history`, `send-to`, `give-access-to` (lista em `icons/clean/INVENTORY_TARGETS.md`). |
| Itens sem captura | O que o passe 2 não capturou (por exemplo 200/300 % de D5, ver `icons-clean-d5.md`) segue sem arte medida; nada foi inventado. |
| Pasta Clean escura em ícones grandes | Corrigido em 2026-11-23: o «corpo `#765313` a 2,53:1» era uma recoloração marrom do tema gerado (`product_paint`), não a referência. Agora aba `#FBBC19` sobre `#191919` ≈ 10:1 (a referência passa com 6,3–14,3:1 nos fundos escuros). A pasta clara continua com o lábio escurecido para o gate 3:1 (a referência chega a 1,5–2,3:1). Ver «Correção de cores 2026-11-23» em [icons-clean-d1.md](icons-clean-d1.md). |
| Qt 6.6/6.7 | **Não executados.** Só Qt 6.8.3 (build e testes). O ramo `< 6.8` de `SeamIcon::scaledPixmap` não foi exercitado. |
| Ícone de janela no X11 | Verificado só como `QWindow` offscreen; a propriedade nativa `_NET_WM_ICON` não é provada por teste. |
| Paridade com o Windows | Só onde há medida citada nos relatórios D1–D6/ws2; chevrons de menu, ✕ da busca e realce de Mostrar não têm medida da VM nesta rodada. |

**QSKIPs que contam como sucesso** (de `.state/ctest-clean.log` e `.state/ctest-fluent.log`, via `.state/parse.py`; ambos 100 % verdes,
56/56 no build duplo e 38/38 no só-Fluent, serial; um QSKIP **não** é execução):

| Teste CTest (build duplo) | QSKIPs |
|---|---|
| `explorer-ui` | 6: `paletteLuminanceDecidesDarkModeBeforeTheColourScheme` (plataforma offscreen ignora `setColorScheme`), `nativeQtRoutingRejectsOverrides`, `nativeOwnershipRejectsMismatches`, `nativeInputFailureCleanup` (exigem Xephyr próprio), `nativeXTestSelectionGestures`, `nativeExplorerGesturesMatchWindows` (exigem `EXPLORER_ENABLE_XTEST=1`) |
| `explorer-content` (roda com `EXPLORER_ICON_SET=fluent`) | 6: `sortArrowsMatchTheCleanArtPixelForPixelInBothSchemes` (4 linhas) e `sortArrowsAscendingAndDescendingAreNotMirrorsInTheCleanSet` (conjunto clean inativo; cobertos por `explorer-content-clean`), `saveEvidence` |
| `nav-ui` (Fluent) | 3: `saveScreenshots`, `treeChevronAndPinAreTheCleanArtAndLegibleOnEveryRowFill`, `statusAndTreeGlyphsFollowTheDevicePixelRatio` (clean inativo; cobertos por `nav-ui-clean`) |
| `explorer-content-clean`, `nav-ui-clean` | 1 cada: `saveEvidence` / `saveScreenshots` (evidência, não gate) |
| `explorer-chrome` (Fluent) | 1: `evidenceGrabsOfARealFixtureFolder` |
| `fluent-app`, `clean-app` | 1 cada: `savesWindowScreenshotsOfTheRequestedFolder` / `savesCleanVersusFluentScreenshots` (evidência) |
| `explorer-properties` | 1: `captureAll` |

No build só-Fluent (38/38): `explorer-ui` 6 (os mesmos), `explorer-content` 8 e `nav-ui` 4 (os do build duplo mais os de troca ao vivo, "o conjunto clean não faz parte deste binário"),
`explorer-chrome` **33** (todo o bloco Clean: botões da moldura, ✕ da busca, chevrons, menu Mais, Detalhes, chevrons dos menus modernos, troca ao vivo, legibilidade),
`explorer-folder-options` 3, `explorer-ctxmenu` 2, `explorer-properties` 9 (caixas, aviso, ícones dos rótulos) e `fluent-app` 1. Nesse build a cobertura do Clean é **nula por construção**: só
prova que o Fluent continua intacto e que o app compila sem o qrc Clean.

Os testes das superfícies Clean (`explorer-chrome-clean*`, `explorer-folder-options-clean-dpr*`, `explorer-properties-clean-dpr*`,
`explorer-ctxmenu-clean`, `explorer-content-clean*`, `nav-ui-clean*`) rodam sem nenhum QSKIP além dos de evidência; `explorer-content-clean` registra 2 XFAIL esperados (seta decrescente, ver acima), nenhum XPASS.

**Divergências vistas na integração** (capturas em Xephyr privado, claro/escuro × Clean/Fluent; as imagens ficam em `.state/`, ignorado pelo Git):

- Os chevrons de menu dos botões Classificar/Visualizar/Novo e do botão ⌄ eram 3×2 px a 1,78:1 (claro) no merge `phase7/wired`; foram corrigidos
  (escala 1,5 do glifo Clean, ver acima). A nota de 1,78/2,47 daquela versão **não vale mais**; o gate atual é o do teste de chevron (≥ 3:1).
- Setas de ordenação (Clean): pico 3,95 (cresc.) e 3,41 (decresc.) no claro, 5,03 e 4,58 no escuro; ver a lacuna acima.
- Busca com texto: no Clean a ordem é lupa e depois ✕ trailing, ambos finos; no Fluent o ✕ redondo nativo vem antes da lupa.
- Menu de contexto de pasta: no Clean os três itens "Abrir em nova guia/janela/terminal" têm ícone; no Fluent só "Abrir em nova guia" tem ícone (o "+" do tema). Os rótulos em inglês ("Open", "Create New", "Show Thumbnails") vêm do libfm/upstream.

## Ferramentas (`tools/icons/`, Python 3 + PIL; `rsvg-convert` do host; numpy é opcional)

| Ferramenta | Função |
|---|---|
| `cleanroom_check.py` | Valida `icons/clean/svg/*.svg` + `provenance.json` e varre `tools/` e `scripts/` (e `--scan-log` extra) atrás de traçadores. Sai com 1 se achar algo. |
| `render.py` | SVG → PNG em 16/20/24/32/48/64/96/128/256 px (`--sizes`), fundo transparente ou `--bg`, `--ink` para `currentColor`/`{{ink}}`, folha `--sheet`. |
| `compare.py` | SVG × recorte de referência (PNG RGB ou RGBA): alinha pela caixa de tinta, Lanczos, MAE por canal, SSIM, IoU, ΔE; saída JSON e folha `referência \| svg \| diff`. |
| `inventory_targets.py` | Gera `icons/clean/INVENTORY_TARGETS.md` a partir de `mapping.json` (família, arte limpa × sem arte, aliases). `--check` falha se o arquivo estiver desatualizado. |
| `merge_fragments.py` | Une os fragmentos por agente (`icons/clean/fragments/`) em `mapping.json`/`provenance.json`; `--check` compara com uma união nova. |
| `build_clean_theme.py` | Gera `win11-clean` e `win11-clean-dark` a partir de `icons/clean/{mapping,palette,provenance}.json` + `svg/`. `--check` offline; `--expect-digest`. |

### `cleanroom_check.py`

- Elementos permitidos: `svg g defs path rect circle ellipse line polyline polygon linearGradient radialGradient stop clipPath mask`.
  Rejeita `<image> <text> <style> <script> <use> <metadata> <foreignObject>`, qualquer `href`/`xlink`, DOCTYPE, entidades
  (`&`), CDATA, comentários, instruções de processamento (além de `<?xml ?>`), namespaces que não sejam o do SVG
  (`sodipodi`, `inkscape`, `rdf`…), atributos fora de uma lista permitida (`style`, `on*`…), texto não ASCII.
- Pintura: só hex (`#rgb`, `#rgba`, `#rrggbb`, `#rrggbbaa`), `none`, `currentColor`, o token `{{ink}}` ou `url(#id)` com
  `id` existente no arquivo. `d`/`points`/`transform` só com caracteres de geometria. `viewBox` obrigatório e positivo.
- Limites: 16 KiB, 400 elementos, profundidade 12.
- Nome do arquivo: `nome[@N][.dark].svg`; o *id* de proveniência é o nome sem `.svg` (`folder`, `folder.dark`, `folder@16`).
  Cada id precisa estar em `provenance.json` (`{"schema":1,"icons":[{id, family F1–F6, ref_sha256 (64 hex da captura
  usada), method:"hand-drawn", author, date ISO, notes}]}`); arquivo sem entrada, entrada sem arquivo, arquivos que não
  são `.svg` e subdiretórios falham. Com `--ref-dir .state/p7/ref` o `ref_sha256` tem de ser o sha256 de um arquivo
  daquela pasta (`--require-refs` falha se a pasta não existir).
- Varredura de ferramentas proibidas: `potrace`, `pypotrace`, `autotrace`, `vtracer`, `img2svg`, `imagetracer`,
  `inkscape … --trace`, `trace-bitmap`, `object-trace`… em `tools/` e `scripts/` (o próprio `cleanroom_check.py` é isento
  porque define os padrões). Um histórico de comandos pode ser verificado com `--scan-log arquivo`.

```sh
/usr/bin/python3 tools/icons/cleanroom_check.py                      # repositório (CI/ctest)
/usr/bin/python3 tools/icons/cleanroom_check.py --ref-dir .state/p7/ref --require-refs --scan-log meu-historico.log
```

### `compare.py` — método e como ler

```sh
/usr/bin/python3 tools/icons/compare.py icons/clean/svg/folder.svg .state/p7/ref/crops/folder-100.png \
    --bg '#FFFFFF' --ref-scale 1 --sheet /tmp/folder-100.png --json /tmp/folder-100.json
```

1. A referência é composta sobre `--bg` (fundo conhecido do tema); a máscara de tinta é o canal alfa (PNG RGBA) ou
   `max|pixel−fundo| > --ink-threshold` (padrão 32/255).
2. O SVG é renderizado quadrado (lado = maior lado do recorte, ×4 de supersampling), composto no mesmo fundo e
   mascarado da mesma forma.
3. **Alinhamento** (padrão): recorta as duas caixas de tinta (+`--pad` 2 px) e reescala a do SVG com Lanczos para a da
   referência. O que o alinhamento esconde é relatado: `ink_offset_px` (deslocamento do centro) e `ink_size_ratio`
   (largura/altura da tinta do SVG ÷ referência), além de `*_ink_size_logical` (px lógicos = px ÷ `--ref-scale`).
   `--no-align` compara as telas como estão.
4. Métricas (`metrics`): `mae_rgb` (0–255 por canal), `mae_mean`, `ssim` (janela uniforme 7×7 sobre luma, implementação
   própria; numpy quando disponível, senão PIL+Python puro — mesmos valores, testado), `iou` das máscaras,
   `delta_e_ink` (CIE76 entre a cor média do **núcleo** da tinta — pixels com contraste ≥ 75 % do percentil 90, sem a
   borda suavizada) e `delta_e_pixel_mean` (média por pixel onde as duas têm tinta), mais `ref_ink_rgb`/`svg_ink_rgb`.
5. Saída JSON (stdout, e `--json`); código de saída 2 com `{"error": …}` se a referência/SVG não tem tinta.

Limites conhecidos: a caixa de tinta da referência é inteira (pixel) e a do SVG é fracionária, então um desenho
**idêntico** não chega a SSIM 1 (≈0,96 num par sintético de 64 px); só compara um recorte por vez (um tamanho/escala).
Use as métricas para **comparar variantes entre si e acompanhar a evolução**, não como limiar absoluto de aceitação —
os limiares reais devem ser definidos quando houver referências da VM (`.state/p7/ref/`, ainda sendo capturadas).

### `build_clean_theme.py` e o mapeamento

`icons/clean/mapping.json` (mesmo esquema do Fluent) tem os 76 nomes originais com **os mesmos `category`, `context` e
`aliases`** (mais aliases novos: `drive-removable`→`usb`, `drive-fixed`→`drive`, `window-*`→`minimize/maximize/restore/close`,
`breadcrumb-separator`/`submenu-arrow`→`chevron-right`) e 33 nomes novos que o shell do Windows distingue (lista por
família em `icons/clean/INVENTORY_TARGETS.md`, F1 pastas, F2 arquivos, F3 unidades, F4 barra de comandos, F5 navegação
e moldura, F6 menus). Campos por entrada:

| Campo | Significado |
|---|---|
| `name`, `category`, `context`, `aliases` | como no Fluent; `context` ∈ `actions places mimetypes status` |
| `family` | F1–F6 (`INVENTORY_TARGETS.md`; testado) |
| `file` | `""` (não redesenhado → cai no Fluent) ou `<name>.svg` em `icons/clean/svg/` |
| `colored` | `true`: mantém as cores do SVG (arquivo `<name>.dark.svg` opcional para o escuro); `false`: monocromático, `currentColor` e `{{ink}}` viram a cor do tema |
| `sizes` | variantes por tamanho `[16, 20…]`, cada uma com `<name>@N.svg` (e `@N.dark.svg` se colorido) |
| `fill_light`/`fill_dark` | cor explícita (`#RRGGBB`) em vez da paleta |
| `fluent_fallback` | o Fluent atual já tem esse nome |

`palette.json`: mesmo formato da paleta Fluent (`categories`, `overrides`) + `ink` (cor de `currentColor` nos coloridos).
Os valores iniciais são os do Fluent (tokens do projeto, **não** medidos); devem ser substituídos pelas cores medidas por
amostragem das capturas (regra 6 do processo).

Saída: `clean-aliases.json` (alias de nome não redesenhado → nome canônico, usado pelo app) e `win11-clean[-dark]/index.theme` (`Inherits=win11-fluent[-dark]`, diretórios `NxN/<ctx>` `Type=Fixed` primeiro e
`scalable/<ctx>` por último, só os que existem), os SVG (uma cópia por alias) e `clean-names.json`
(nome → `<ctx>/<canônico>`, só nomes redesenhados). Determinístico: dois builds dão o mesmo sha256 por arquivo e
`--check` constrói duas vezes em diretórios temporários e compara (sem rede, não escreve fora de TMPDIR). O builder
roda `cleanroom_check` antes e se recusa a apagar um diretório de tema que não tenha o marcador de gerado.

## Opção de build `EXPLORER_ICON_THEME=clean|fluent` (padrão `clean` nesta branch)

Só controla se o qrc clean entra no binário (ver "Como funciona"). Com `fluent` nada do clean é compilado, `EXPLORER_ICON_THEME_CLEAN`
não é definido e o app é só Fluent (testado por `tst_explorericons::defaultBuildIsPureFluentAndKnowsNothingOfTheCleanTheme`, que roda sem a macro).
Antes de ir para `main`/release o padrão deve voltar a `fluent` (ou a decisão do dono deve ser tomada).

```sh
cmake -S . -B .state/build -DEXPLORER_ICON_THEME=clean ...   # padrão nesta branch
cmake -S . -B .state/build-fluent -DEXPLORER_ICON_THEME=fluent ...   # sem o conjunto redesenhado
```

## Testes

Python (`/usr/bin/python3`, CTest): `clean-icons-contract` (`test_clean_icons.py`: validador, `compare`, build determinístico, mapeamento real no **estado mesclado**),
`clean-merged` (`test_clean_merged.py`: ver abaixo) e as seis suítes `clean-d1` a `clean-d6`.

- `test_clean_icons.py` no estado mesclado: cobertura = nomes com `file`; todo nome Fluent do app ou tem arte limpa ou `fluent_fallback`; `clean-names.json`
  tem exatamente os nomes (e aliases) desenhados e `clean-aliases.json` os aliases dos não desenhados; todo alias do Fluent resolve para uma só entrada
  (o dono é o mesmo nome ou o decidido em `merge_fragments.ALIAS_OWNERS`); `INVENTORY_TARGETS.md` é **gerado** por `tools/icons/inventory_targets.py`
  a partir do mapeamento e o teste falha se estiver desatualizado (`inventory_targets.py --check`). Nenhuma validação de limpeza foi afrouxada.
- `test_clean_merged.py` (`clean-merged`, não cita nomes: vale para d5/d6 e refinamentos): `merge_fragments.py --check`, `inventory_targets.py --check`,
  `cleanroom_check` sem problemas, `build_clean_theme --check` determinístico, nenhum alias duplicado, toda entrada com `file` tem `svg/` (+`@N`, `.dark`) e
  proveniência, todo `svg` tem entrada no mapeamento, toda proveniência tem arquivo.
- `test_clean_d1..d6.py`: as seis famílias rodam na árvore mesclada. D5 verifica que `collapse` tem uma única
  proveniência, da D4; a comparação D5 usa o desenho D4 sem assumir sua propriedade.

C++ (QtTest, offscreen):

- `tst_cleanicons.cpp` (`clean-icons`): `explorericons.cpp` com `EXPLORER_ICON_THEME_CLEAN` contra o tema **sintético** de `tests/icons/fixtures/clean`
  (instalação do tema, cor da paleta por esquema, alias, `16x16` pela busca por tema, fallback, Disabled 0,36).
- `tst_cleanapp.cpp` (`clean-app`, só com `EXPLORER_ICON_THEME=clean`): `pcmanfm-core` de produção com o conjunto **real**: os dois conjuntos no binário e clean como padrão;
  escolha por preferência e por ambiente; todo nome do mapeamento tem arte ou fallback em claro/escuro; **pixels por tamanho** (16 → `@16`, 32 → `@32`, 48 → variante para as quatro bibliotecas / base quando não há variante, 1× e 2×,
  `paint()`, busca por tema e fallback MIME/aliases com Qt e libfm); tinta do esquema nos monocromáticos e contraste mínimo (3:1 no fundo da página da paleta, lista explícita e auto-expirável
  `kKnownLowContrast` para `pin`; secundários só relatados); colorido sem `.dark` igual no escuro; Disabled 0,36; ícone criado antes segue a troca de conjunto/esquema;
  chave `Appearance/IconSet` (padrão, ida e volta, valor inválido, ausente); inicialização lê a preferência e o ambiente vence; **troca ao vivo** de uma
  `MainWindow` real (barra e lista mudam, voltam aos mesmos pixels). `CLEAN_APP_LIST_DIR=<pasta> CLEAN_APP_SHOT_DIR=<saída>` salva capturas clean × fluent × claro/escuro × lista/ícones, Opções e menus Visualizar/Mais (evidência, não gate).
- `tst_explorerfolderoptions.cpp` (`explorer-folder-options`): a caixa (texto, padrão marcado, Cancelar descarta, Aplicar troca ao vivo e grava `Appearance/IconSet`,
  Restaurar Padrões, nada cortado/sobreposto, a linha do menu clássico inteira, rótulos com quebra completos).
- `tst_fluentapp.cpp` (`fluent-app`) e as suítes `explorer-ui`, `nav-ui`, `explorer-chrome`, que medem pixels/nomes do **Fluent**, rodam com `EXPLORER_ICON_SET=fluent`
  (o ambiente vence a preferência). Com o ambiente livre (clean), falham: `everyChromeIconIsLegible…` (a pasta clara tem "gap" 65–90 < 100 e `home` escuro 69 < 100 nos limiares ajustados ao Fluent),
  `NavTest::measuredDarkWindowPixels` (exige o tema Fluent instalado), `ChromeTest::lightColoursMatchTheMeasuredPixels` (cor da pasta) e
  `advancedChevronPointsDownAsTheMirrorOfTheOldUpChevron` (o chevron clean não tem o padrão medido). São decisões de fidelidade para os autores, não afrouxadas aqui.
- Nenhuma imagem de referência do Windows está no repositório; `tests/icons/fixtures/clean` só tem formas geométricas próprias.

Na candidata, a checagem de contraste de `clean-app` fica **vermelha**: `pin-nav` dá 2,673:1 no branco a 16 e 48 px.
O limiar global de 3:1 não mudou, nem a exceção preexistente para `pin`. O smoke de preferência/troca ao vivo e a prova de resolução
Qt/libfm são independentes da expectativa visual Fluent.

Outros achados de qualidade da arte (relatados, não corrigidos aqui): `pin` usa o cinza medido `#959FA6` (2,70:1 no branco; `expand` 2,73:1 sobre `#e6e6e6`);
`text-document`/`nota.txt` é uma página branca de linhas cinza claras e quase some sobre `#f7f7f7` (ilustração das Opções de Pasta) e em ícones grandes sobre branco;
`document-word`, `csv`, `code`, `spreadsheet`… são páginas lisas (o Windows sem Office mostra a página genérica).

## Lacunas / próximos passos

- Desenhar os nomes sem arte, decidir o contraste de `pin-nav` e ligar o que a seção D5/D6 lista como não ligado (sem confundir presença no tema com uso no app).
- Decidir os cinzas medidos abaixo de 3:1 (`pin`, `expand`, chevrons) × regra do projeto, e a legibilidade de `text-document` em fundo claro.
- O alias `drive-removable` continua só em `ExplorerIcons::icon()`; se for necessário via `QIcon::fromTheme`, desenhar o nome canônico ou gerar o alias no tema.
- O padrão `EXPLORER_ICON_THEME=clean` e `Appearance/IconSet=clean` valem só para esta branch de desenvolvimento.

## Risco legal (leia antes de publicar)

Um desenho independente protege contra cópia de arquivos, mas **não** impede que um ícone muito parecido com a arte da Microsoft seja
considerado derivado ou confundível. O conjunto é um experimento de fidelidade visual. **Não publicar** nenhuma versão (release/.deb,
pacote, imagem) contendo estes ícones sem decisão explícita do dono do projeto; o Fluent (MIT) é o conjunto seguro e deve voltar a ser o padrão
(`EXPLORER_ICON_THEME=fluent` e `Appearance/IconSet=fluent` por padrão) em qualquer build distribuído.
