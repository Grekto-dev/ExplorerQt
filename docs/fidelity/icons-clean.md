# Ícones clean room (fase 7): ferramental e tema `win11-clean`

Estado (branch `phase7/app`, base `phase7/int` = d1–d4 mesclados): o tema `win11-clean` é **real**: 88 de 126 nomes têm arte
desenhada (191 SVG em `icons/clean/svg/`, variantes `@16/@32` e `.dark`), os outros caem no Fluent
(`docs/fidelity/icons.md`). O app compila **os dois** conjuntos no mesmo binário e escolhe em execução (secção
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
| Fallback Fluent | Um nome só tem arte clean se o mapeamento tem `file`. Senão: a busca por tema do Qt cai no Fluent pelo `Inherits=win11-fluent[-dark]`; `ExplorerIcons::resourcePath()/icon()` consultam o registro Fluent e, para aliases novos que o Fluent não conhece (`window-close`, `drive-removable`…), o `clean-aliases.json` (alias de nome não redesenhado → nome canônico → Fluent). |
| Variantes por tamanho | `ExplorerIcons::icon()` virou um motor (`ThemedSvgEngine`) que guarda só o **nome** e resolve o arquivo na hora de pintar: tamanho pedido em **pixels de dispositivo** (tamanho lógico × DPR); se existir `<nome>@N.svg` com N = esse tamanho exato, usa-o (`NxN/<contexto>/`), senão o `scalable`. 16 px → arte `@16`, 32 → `@32`, 48/24/20 → base. Com DPR 2 um ícone de 16 lógicos usa o `@32`. O cache do motor inclui tamanho, DPR, modo, estado, esquema **e conjunto**; por isso um ícone criado antes (barra de comandos) segue a troca de conjunto/claro-escuro sem ser recriado. A busca por tema do Qt (`QIcon::fromTheme`, usada pelo libfm) escolhe `16x16`/`32x32`/`scalable` pelo mesmo critério. |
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
- **Continuam em Fluent por falta de arte limpa** (`file` vazio no mapeamento, 38 nomes): `search`, `properties`, `open`, `collapse`,
  `minimize/maximize/restore/close`, `panel-nav`, `panel-preview`, `filter`, `new-folder`, `link`, `usb`, `onedrive` (têm Fluent), e,
  **sem Fluent também** (nada aparece nos dois conjuntos até alguém desenhar): `select-*`, `invert-selection`, `view-details/list/tiles/content/*-icons`,
  `compress-to-zip`, `extract-all`, `check`, `unpin`, `search-clear`, `stop`, `history`, `radio-bullet`, `open-with`, `send-to`,
  `open-in-new-window`, `copy-as-path`, `give-access-to` (a lista vem de `INVENTORY_TARGETS.md`, gerado).
- **Nomes de tema do app que nenhum conjunto tem** (ficam sem ícone em ambos, como já era no Fluent): `go-next/previous/up`, `edit-*`,
  `view-*`, `utilities-terminal`, `accessories-text-editor`, `system-users`, `window-new`, etc. (ações do menu clássico oculto / itens do menu de contexto
  que a referência mostra sem ícone). Não é regressão do clean.
- **Aliases só acessíveis por `ExplorerIcons::icon()`** (a busca por tema do Qt não os acha porque o Fluent não os lista e o nome canônico não foi
  desenhado): `window-minimize/maximize/restore/close`, `drive-removable`.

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
`clean-merged` (`test_clean_merged.py`: ver abaixo) e `clean-d3` (`test_clean_d3.py`).

- `test_clean_icons.py` no estado mesclado: cobertura = nomes com `file`; todo nome Fluent do app ou tem arte limpa ou `fluent_fallback`; `clean-names.json`
  tem exatamente os nomes (e aliases) desenhados e `clean-aliases.json` os aliases dos não desenhados; todo alias do Fluent resolve para uma só entrada
  (o dono é o mesmo nome ou o decidido em `merge_fragments.ALIAS_OWNERS`); `INVENTORY_TARGETS.md` é **gerado** por `tools/icons/inventory_targets.py`
  a partir do mapeamento e o teste falha se estiver desatualizado (`inventory_targets.py --check`). Nenhuma validação de limpeza foi afrouxada.
- `test_clean_merged.py` (`clean-merged`, não cita nomes: vale para d5/d6 e refinamentos): `merge_fragments.py --check`, `inventory_targets.py --check`,
  `cleanroom_check` sem problemas, `build_clean_theme --check` determinístico, nenhum alias duplicado, toda entrada com `file` tem `svg/` (+`@N`, `.dark`) e
  proveniência, todo `svg` tem entrada no mapeamento, toda proveniência tem arquivo.
- Testes por família (`test_clean_d1..d6.py`) escritos para o worktree isolado do autor **falham na árvore mesclada** por assumirem isolamento
  (arquivos "da família", fragmento único, limiares sobre todos os SVG). Só os que passam entram no CTest (`CLEAN_FAMILY_TESTS_MERGED` em
  `tests/icons/CMakeLists.txt`, hoje `d3`); `d1`, `d2` e `d4` precisam ser corrigidos pelos autores (ver o relatório do merge) antes de entrar na lista.

C++ (QtTest, offscreen):

- `tst_cleanicons.cpp` (`clean-icons`): `explorericons.cpp` com `EXPLORER_ICON_THEME_CLEAN` contra o tema **sintético** de `tests/icons/fixtures/clean`
  (instalação do tema, cor da paleta por esquema, alias, `16x16` pela busca por tema, fallback, Disabled 0,36).
- `tst_cleanapp.cpp` (`clean-app`, só com `EXPLORER_ICON_THEME=clean`): `pcmanfm-core` de produção com o conjunto **real**: os dois conjuntos no binário e clean como padrão;
  escolha por preferência e por ambiente; todo nome do mapeamento tem arte ou fallback em claro/escuro; **pixels por tamanho** (16 → `@16`, 32 → `@32`, 48 → base, DPR 2,
  `paint()`, busca por tema); tinta do esquema nos monocromáticos e contraste mínimo (3:1 no fundo da página da paleta, lista explícita e auto-expirável
  `kKnownLowContrast` para `pin`; secundários só relatados); colorido sem `.dark` igual no escuro; Disabled 0,36; ícone criado antes segue a troca de conjunto/esquema;
  chave `Appearance/IconSet` (padrão, ida e volta, valor inválido, ausente); inicialização lê a preferência e o ambiente vence; **troca ao vivo** de uma
  `MainWindow` real (barra e lista mudam, voltam aos mesmos pixels). `CLEAN_APP_LIST_DIR=<pasta> CLEAN_APP_SHOT_DIR=<saída>` salva capturas clean × fluent × claro/escuro × lista/ícones (evidência, não gate).
- `tst_explorerfolderoptions.cpp` (`explorer-folder-options`): a caixa (texto, padrão marcado, Cancelar descarta, Aplicar troca ao vivo e grava `Appearance/IconSet`,
  Restaurar Padrões, nada cortado/sobreposto, a linha do menu clássico inteira, rótulos com quebra completos).
- `tst_fluentapp.cpp` (`fluent-app`) e as suítes `explorer-ui`, `nav-ui`, `explorer-chrome`, que medem pixels/nomes do **Fluent**, rodam com `EXPLORER_ICON_SET=fluent`
  (o ambiente vence a preferência). Com o ambiente livre (clean), falham: `everyChromeIconIsLegible…` (a pasta clara tem "gap" 65–90 < 100 e `home` escuro 69 < 100 nos limiares ajustados ao Fluent),
  `NavTest::measuredDarkWindowPixels` (exige o tema Fluent instalado), `ChromeTest::lightColoursMatchTheMeasuredPixels` (cor da pasta) e
  `advancedChevronPointsDownAsTheMirrorOfTheOldUpChevron` (o chevron clean não tem o padrão medido). São decisões de fidelidade para os autores, não afrouxadas aqui.
- Nenhuma imagem de referência do Windows está no repositório; `tests/icons/fixtures/clean` só tem formas geométricas próprias.

Achados de qualidade da arte (relatados, não corrigidos aqui): `pin` usa o cinza medido `#959FA6` (2,70:1 no branco; `expand` 2,73:1 sobre `#e6e6e6`);
`text-document`/`nota.txt` é uma página branca de linhas cinza claras e quase some sobre `#f7f7f7` (ilustração das Opções de Pasta) e em ícones grandes sobre branco;
`document-word`, `csv`, `code`, `spreadsheet`… são páginas lisas (o Windows sem Office mostra a página genérica).

## Lacunas / próximos passos

- Desenhar os 38 nomes sem arte (lista acima) e os que d5/d6 trouxerem; medir as cores (`palette.json` ainda tem os valores do Fluent para categorias sem `fill_*`).
- Autores de d1, d2 e d4 corrigirem os testes por família para a árvore mesclada.
- Decidir os cinzas medidos abaixo de 3:1 (`pin`, `expand`, chevrons) × regra do projeto, e a legibilidade de `text-document` em fundo claro.
- Aliases `window-*`/`drive-removable` não existem na busca por tema do Qt (só em `ExplorerIcons::icon()`); se alguém precisar via `QIcon::fromTheme`, desenhar o nome canônico ou gerar cópias.
- O padrão `EXPLORER_ICON_THEME=clean` e `Appearance/IconSet=clean` valem só para esta branch de desenvolvimento.

## Risco legal (leia antes de publicar)

Um desenho independente protege contra cópia de arquivos, mas **não** impede que um ícone muito parecido com a arte da Microsoft seja
considerado derivado ou confundível. O conjunto é um experimento de fidelidade visual. **Não publicar** nenhuma versão (release/.deb,
pacote, imagem) contendo estes ícones sem decisão explícita do dono do projeto; o Fluent (MIT) é o conjunto seguro e deve voltar a ser o padrão
(`EXPLORER_ICON_THEME=fluent` e `Appearance/IconSet=fluent` por padrão) em qualquer build distribuído.
