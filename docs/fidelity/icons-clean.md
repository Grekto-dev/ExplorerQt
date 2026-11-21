# Ícones clean room (fase 7): ferramental e tema `win11-clean`

Estado: **ferramental e infraestrutura prontos; nenhum ícone final foi desenhado.** `icons/clean/svg/` está vazio e
todo `file` de `icons/clean/mapping.json` está vazio, então o tema `win11-clean` gerado não tem arte própria e
**tudo cai no Fluent** (`docs/fidelity/icons.md`). As regras do processo (fonte = só a tela da VM, sem traçado
automático, capturas fora do repositório, SVG limpo, risco legal) estão em `docs/fidelity/icon-cleanroom-process.md`
e são validadas por código, não só por convenção.

## Ferramentas (`tools/icons/`, Python 3 + PIL; `rsvg-convert` do host; numpy é opcional)

| Ferramenta | Função |
|---|---|
| `cleanroom_check.py` | Valida `icons/clean/svg/*.svg` + `provenance.json` e varre `tools/` e `scripts/` (e `--scan-log` extra) atrás de traçadores. Sai com 1 se achar algo. |
| `render.py` | SVG → PNG em 16/20/24/32/48/64/96/128/256 px (`--sizes`), fundo transparente ou `--bg`, `--ink` para `currentColor`/`{{ink}}`, folha `--sheet`. |
| `compare.py` | SVG × recorte de referência (PNG RGB ou RGBA): alinha pela caixa de tinta, Lanczos, MAE por canal, SSIM, IoU, ΔE; saída JSON e folha `referência \| svg \| diff`. |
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

`icons/clean/mapping.json` (mesmo esquema do Fluent) tem os 76 nomes atuais com **os mesmos `category`, `context` e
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

Saída: `win11-clean[-dark]/index.theme` (`Inherits=win11-fluent[-dark]`, diretórios `NxN/<ctx>` `Type=Fixed` primeiro e
`scalable/<ctx>` por último, só os que existem), os SVG (uma cópia por alias) e `clean-names.json`
(nome → `<ctx>/<canônico>`, só nomes redesenhados). Determinístico: dois builds dão o mesmo sha256 por arquivo e
`--check` constrói duas vezes em diretórios temporários e compara (sem rede, não escreve fora de TMPDIR). O builder
roda `cleanroom_check` antes e se recusa a apagar um diretório de tema que não tenha o marcador de gerado.

## Opção de build `EXPLORER_ICON_THEME=fluent|clean` (padrão `fluent`)

- `fluent` (padrão): **nada muda** (mesmos recursos, mesmo `installTheme()`; `EXPLORER_ICON_THEME_CLEAN` não é definido).
  Testado por `tst_explorericons::defaultBuildIsPureFluentAndKnowsNothingOfTheCleanTheme`, que roda sem a macro.
- `clean`: o CMake gera o tema clean em `<build>/clean-theme` e o embute como `clean_icons`
  (`:/icons/win11-clean[-dark]/…`, `:/icons/clean-names.json`); `pcmanfm-core` ganha `EXPLORER_ICON_THEME_CLEAN`.
  `ExplorerIcons::installTheme()` usa `win11-clean[-dark]` (tema **e** fallback, só neste processo, claro/escuro como
  antes) **se o qrc existir em tempo de execução**; `resourcePath()`/`icon()` resolvem primeiro o nome no
  `clean-names.json` e, se não estiver redesenhado, no registro do Fluent; a busca por tema (`QIcon::fromTheme`) cai no
  Fluent pelo `Inherits`. O qrc do Fluent é sempre embutido (é o fallback). O estado Disabled (0,36), `scaledPixmap` e
  `ThemedSvgEngine` não mudam.
- Limitações: as variantes `NxN` só são escolhidas pela busca por tema (`QIcon::fromTheme`); `ExplorerIcons::icon()`
  usa sempre o arquivo `scalable`. Com `clean`, o teste `tst_fluentapp` (que afirma o tema Fluent) não é criado; a
  cobertura do modo clean é `clean-icons` e `clean-app`.

```sh
cmake -S . -B .state/build-clean -DEXPLORER_ICON_THEME=clean ...   # experimental; não usar em release (ver risco legal)
```

## Testes

- `tests/icons/test_clean_icons.py` (ctest `clean-icons-contract`): validador (SVG válidos × proibidos — `<image>`,
  `href`, DOCTYPE, comentário, `sodipodi`, cor nomeada, id duplicado…, id sem proveniência, campos da proveniência,
  `--ref-dir`), varredura de traçadores (também no repositório real), render nos 9 tamanhos, `compare` com pares
  **sintéticos** gerados na hora (idêntico, deslocado com/sem alinhamento, outra cor, outra forma, tamanho diferente,
  RGBA, fundo escuro, backends numpy × PIL), build determinístico, `index.theme` válido, aliases, claro/escuro,
  variantes por tamanho, recusa de diretório alheio, validação do mapeamento real (76 nomes + aliases preservados,
  nomes novos, `INVENTORY_TARGETS.md` consistente, nenhum PNG no repositório).
- `tests/icons/tst_cleanicons.cpp` (ctest `clean-icons`): `explorericons.cpp` compilado com `EXPLORER_ICON_THEME_CLEAN` contra o
  tema **sintético** de `tests/icons/fixtures/clean` — `installTheme` escolhe `win11-clean[-dark]`; ícone monocromático
  sintético com a cor da paleta por esquema; colorido com variante escura; alias; variante `16x16` exata pela busca por
  tema; nomes não redesenhados (`cut`, `folder`, `trash`, `text-x-generic`…) caem no Fluent em claro e escuro; entrada sem
  arquivo continua desconhecida; Disabled 0,36.
- `tests/icons/tst_cleanapp.cpp` (ctest `clean-app`, só existe com `-DEXPLORER_ICON_THEME=clean`): liga o `pcmanfm-core` de produção com
  o conjunto **real** `icons/clean` (nada redesenhado ainda) e confirma que `installTheme` instala `win11-clean[-dark]` e que
  `folder`, `cut`, `trash`, `computer`, `unknown` e os nomes freedesktop resolvem pelo Fluent.
- Nenhuma imagem de referência do Windows está no repositório; `tests/icons/fixtures/clean` só tem formas geométricas
  próprias (`ref_sha256` = sha256 de `synthetic-test-fixture`).

## Lacunas / próximos passos

- Desenhar os SVG (um por um, a partir de `.state/p7/ref/`), preencher `provenance.json`, `file`/`sizes`/`colored` do mapeamento
  e medir as cores (`palette.json`); então rodar `compare.py` por ícone e tamanho e fixar limiares.
- Integração com `.state/p7/ref/inventory.json` (formato do outro agente ainda não consumido): `compare.py` recebe os PNG
  um a um; um *driver* em lote deve ser escrito quando o inventário existir.
- Decisão do dono sobre empacotar/publicar (risco legal) continua pendente; `clean` permanece desligado por padrão.
