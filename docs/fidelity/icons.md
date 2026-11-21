# Ícones — Fluent UI System Icons e Folder11 pessoal opcional

## Estado atual (fase 5): ícones Fluent MIT de terceiros + cores nossas inspiradas nos tokens Fluent

O usuário decidiu usar os **Fluent UI System Icons** do repositório open source
[`microsoft/fluentui-system-icons`](https://github.com/microsoft/fluentui-system-icons)
(licença MIT, © 2020 Microsoft Corporation; tag `1.1.346`, commit
`67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44`). Isto **substitui** a arte vetorial desenhada à mão descrita mais
abaixo (mantida como histórico; só `window-close` e `window-close-dark` do tema legado
`icons/explorer/` continuam em uso; a nuvem legada `onedrive.svg` foi **removida** por imitar a marca OneDrive — o nome
`onedrive`/`cloud` agora é o glifo genérico Fluent `Cloud`). **Proibido** e não usado: fonte Segoe Fluent
Icons / Segoe UI Variable, ícones de `imageres.dll`/shell do Windows ou qualquer arquivo extraído do Windows.

| Parte | Origem / licença | Onde |
|---|---|---|
| 66 glifos SVG (24 px; 16/20/28 px só quando o Fluent não tem 24) | Fluent UI System Icons, MIT, sem alteração | `icons/fluent/svg/` |
| Texto da licença MIT (copyright Microsoft) | cópia do `LICENSE` do commit | `icons/fluent/LICENSE`, instalado como `LICENSE.Fluent-MIT` |
| Aviso, commit, lista de arquivos | nosso | `icons/fluent/NOTICE`, `packaging/THIRD_PARTY_NOTICES.md`, `packaging/debian-copyright`, README |
| sha256 + origem (`fluentui-system-icons@<sha>`) de cada arquivo | nosso | `icons/fluent/manifest.json` |
| Mapeamento nome de uso/alias freedesktop → glifo (`approximate`/`reason`) | nosso (GPL-2.0-or-later) | `icons/fluent/mapping.json` |
| Cores por categoria, claro e escuro | nosso (valores iniciais) | `icons/fluent/palette.json` |

Fluxo: `scripts/fetch_fluent_icons.py` (URL e SHA fixos; verifica cada SVG no manifesto; `--check` é offline e
somente leitura; não escreve fora do projeto) → `scripts/build_fluent_theme.py` (determinístico: troca o
preenchimento `#212121` pela cor da paleta e gera `win11-fluent` e `win11-fluent-dark`, com `index.theme` válido e
diretórios `scalable/{actions,places,mimetypes}`, mais `names.json`) → CMake embute no qrc `fluent_icons`
(`:/icons/win11-fluent[-dark]/...`). `Application::init()` chama `ExplorerIcons::installTheme()` antes de criar as
views: define o tema **e** o fallback só neste processo (nada é gravado na configuração do Linux/Qt do usuário) e
troca entre claro/escuro quando o esquema muda. Nomes freedesktop cobertos incluem `inode-directory` **e** `folder`
(mesma arte), `folder-open`, `text-x-generic`, `application-pdf`, `image-x-generic`, `audio-x-generic`,
`video-x-generic`, `application-zip`, `user-home`, `user-desktop`, `user-trash`, `drive-harddisk`, `computer`,
`folder-documents`, planilhas, apresentações, código, executáveis, CSV, fontes, bancos de dados, imagens de disco
e `unknown`.

Glifos aproximados (o Fluent não tem o desenho exato; marcados `approximate:true` com motivo no mapeamento):
`view` (Apps List), `properties` (Info), `panel-preview` (Panel Right Default 28 px), `see-more` (Chevron Double Down
20 px), `shared-folder` (Folder People), `folder-empty` (contorno de pasta), `document-word` (Document Text),
`presentation` (Slide Text), `archive` (Folder Zip), `executable` (App Generic) e `shortcut` (Link). Alguns glifos só
existem em 16/20/28 px no Fluent (CD, Document Code, os dois acima); são vetoriais e escalam, mas o traço foi
desenhado para aquele tamanho.

Estados e HiDPI: `ThemedSvgEngine` escolhe o SVG do esquema efetivo; o estado **Disabled é o glifo Normal com
opacidade 0,36** (ícones sem arquivo Disabled deixam de ficar iguais ao Normal no escuro); `scaledPixmap()` aplica
o devicePixelRatio uma única vez (antes era aplicado duas vezes no HiDPI).

Cores: o Fluent é monocromático; a paleta em `palette.json` é **inspirada nos tokens Fluent** (nossos valores, não
extraídos do Windows). O contraste mínimo 3:1 (regra do projeto, não do Windows) é exigido por teste sobre as
superfícies reais, não só o fundo da página: claro `#FFFFFF/#F9F9F9/#F3F3F3/#E6E6E6` (página, barra, hover/seleção),
escuro `#202020/#272727/#2B2B2B/#323232`, a 48 px e também a 16 px.

Pasta (a maior divergência visual do tema antigo): o Fluent 1.1.346 não tem pasta colorida, então no esquema claro
`build_fluent_theme.py` compõe (derivado MIT, determinístico) o glifo `Folder` **filled** em amarelo vivo `#FFD561`
— mediana dos pixels do corpo da pasta em `light-20261114T193431Z/crops/A03.png`, medida com PIL e conferida por
teste quando a captura existe — por baixo do glifo `Folder` **regular** em contorno âmbar escuro `#8A5A00`
(`outline_file` no `mapping.json`, também fixado por sha256). O 3:1 vem do contorno (5,9:1 sobre branco, ≥ 4,7:1 sobre
`#E6E6E6`), o corpo mantém o amarelo do Explorer. No escuro a pasta é só o glifo filled `#FFD561`.

Testes: `tests/icons/test_fluent_icons.py` (mapeamento, manifesto, sha256, licença, paleta/contraste, tema gerado,
determinismo, nenhum arquivo fora do manifesto), `tests/icons/tst_explorericons.cpp` (tema embutido,
`inode-directory`/`folder`, todos os nomes em claro e escuro com contraste, Disabled 0,36, `scaledPixmap`) e
`tests/icons/tst_fluentapp.cpp` (Application real + MainWindow listando uma pasta: pixels da cor da pasta Fluent).
Os testes antigos de cores medidas da arte desenhada à mão (`observedToolbarStatesRenderExplicitColors`) foram
substituídos por um teste data-driven (`cut/copy/rename/delete/paste` × 16/20/24/32 × Normal/Disabled × claro/escuro).
Disabled é verificado por **razão**: `gap(Disabled) ≈ 0,36·gap(Normal) ±10 %` (gap = distância do pixel ao fundo) e
legível também no tema claro; o piso fixo 40 foi removido.

Tema de ícones no app: `Application::init()` instala `win11-fluent*` e `parseCommandLineArgs()` **não** o substitui
mais pelo `FallbackIconThemeName` (default legado `win11-explorer-qt`); o combo de ícones das Preferências lista só o
tema embutido e fica desabilitado, e o OK não grava tema algum. Testado pelo caminho real em `tst_fluentapp`.

## Folder11: arte local de uso pessoal (opcional)

O app continua usando **Fluent** por padrão. O README de `icon11-community/Folder11`
restringe o uso a fins pessoais e alerta para possíveis marcas; a revisão auditada
não contém `LICENSE` que autorize a redistribuição. Não incluímos seus SVGs no
repositório, qrc, instalador ou pacote. Nada de Folder11 vem junto com o app.

Para optar pelo uso pessoal há dois caminhos equivalentes (mesmo commit, mesmos 4 SHA-256 — um teste
`folder11-pins-match-script` compara os dois — e a mesma pasta de destino).

**Pela interface:** *Opções de Pasta* (menu …) → aba *Geral* → «Ícones de pasta Folder11 (uso pessoal)». *Instalar e
aplicar* mostra primeiro o aviso do README (uso pessoal, sem redistribuição, possíveis marcas, download direto do
GitHub da Icon11 Community para a sua pasta de configuração) e só baixa se você aceitar; *Cancelar* interrompe o
download; *Remover* apaga só os 4 arquivos; a linha de estado informa instalado/hashes/ativo. O download usa
`QNetworkAccessManager` (assíncrono), somente `https://raw.githubusercontent.com/icon11-community/Folder11/<commit>/svg/…`,
sem seguir redirecionamentos, no máximo 128 KiB por arquivo, e confere o SHA-256 de todos os arquivos **antes** de
gravar (escrita atômica, `openat`/`O_NOFOLLOW`, 0600/0700, recusa links simbólicos). Depois de gravar, o app recarrega
o pacote e reaplica os ícones nesta sessão (tema, cache do libfm-qt e janelas abertas); se alguma janela não mudar,
reabra-a ou reinicie (o app não tem reinício automático). Requer o plugin TLS do Qt (OpenSSL do sistema,
`libssl3t64`).

**Pela linha de comando**, o instalador (só baixa do commit pinado, confere o SHA-256 de cada arquivo e
recusa links simbólicos):

```
python3 scripts/folder11-install-personal.py --dry-run   # só mostra o plano (sem rede, sem escrita)
python3 scripts/folder11-install-personal.py             # instala em ${XDG_CONFIG_HOME:-$HOME/.config}/win11-explorer-qt/folder11-personal/ (0600)
python3 scripts/folder11-install-personal.py --remove    # remove somente os 4 arquivos que ele instalou
```

Ou, manualmente com o app fechado, coloque **cópias regulares**, não links simbólicos, diretamente nessa pasta e
abra o app novamente. Não coloque o repositório inteiro ali, não inclua `index.theme` e não use arquivos com
logotipos. O app lê somente estes nomes:

| Nome local (obrigatório para o papel) | Variantes locais opcionais | Nomes no tema Qt |
|---|---|---|
| `folder.svg` | `folder-16.svg`, `folder-24.svg`, `folder-32.svg` | `folder`, `inode-directory` |
| `downloads.svg` | `downloads-16.svg`, `downloads-24.svg`, `downloads-32.svg` | `downloads`, `folder-download`, `folder-downloads` |
| `music.svg` | `music-16.svg`, `music-24.svg`, `music-32.svg` | `music`, `folder-music` |
| `pictures.svg` | `pictures-16.svg`, `pictures-24.svg`, `pictures-32.svg` | `pictures`, `folder-pictures` |
| `videos.svg` | `videos-16.svg`, `videos-24.svg`, `videos-32.svg` | `videos`, `folder-videos` |

Uma variante ausente ou inválida usa o SVG base; cada papel sem base válida, e todo nome fora da tabela, mantém o
Fluent. Não se classificam pastas pelo texto do nome. Para desativar: `--remove` (ou mova/remova a pasta) e
reinicie. A troca claro/escuro troca o fallback Fluent sem reler os SVGs.

### Análise do Folder11 `0eda4269bea53c3a4f16f47827146a254cf2c967` (feita em diretório de scratch fora do Git)

Download por URL raw no commit fixo; o SHA-1 de blob Git de cada arquivo foi conferido contra a árvore da API.
Nenhum SVG do Folder11 está neste repositório; as colunas abaixo são só registro.

| Arquivo upstream | Papel | sha256 | Validador | Fidelidade Qt vs rsvg (128 px: MAE / %px>32; 32 px) | Decisão |
|---|---|---|---|---|---|
| `svg/downloads.svg` | downloads | `b8ef83f934e856d3cc6be92713f4e2c793a393c218e1f491df4f54add388a80d` | aceito (filter+mask+clipPath redundante) | 2,12 / 1,92 %; 4,08 / 4,49 % | **instalado** |
| `svg/music.svg` | music | `90a27137a1f682f6f9eae572323be1abd4a9d734866fbf241eea98fa351d622b` | aceito (filter+mask) | 3,12 / 5,01 %; 9,08 / 6,15 % | **instalado** |
| `svg/pictures.svg` | pictures | `6cad43e7b7ad8d0c712e8be4f14cecc5e3fb1351675d78df506b7a1a43d787c8` | aceito | 2,92 / 5,16 %; 8,66 / 6,15 % | **instalado** |
| `svg/movie-1.svg` | videos (pasta com ▶) | `353002a43776b4f7eda1745b02e6aa3c47df4cad7e7b6c8e53a148f4e5f20a4a` | aceito | 2,95 / 4,49 %; 8,82 / 5,76 % | **instalado** |
| `svg/folder11.svg` | — (não é pasta genérica) | `d2d6959d078d4ac45ac136c21c7fef68dfd445cfd1175e9919c226993ea71b43` | aceito | 1,67 / 3,37 % | **não mapeado**: pasta azul com “tinta amarela” escorrendo, identidade visual do projeto, não a pasta amarela genérica do Windows 11 |
| `svg/music-1.svg`, `svg/pictures-1.svg`, `svg/pictures-2.svg`, `svg/pictures_folder-3.svg`, `svg/Movie-2.svg` | variantes alternativas | ver `scratch` | aceitos | 2,7–3,9 / 4,1–6,4 % | não instalados (alternativas de cor; um arquivo por papel) |
| `svg/movie.svg` | — | `d86530cc…` | aceito | — | claquete, não é pasta |
| `svg/mac_desktop.svg` | desktop? | `b4b45c1c…` | aceito | 2,20 / 3,32 % | **recusado**: logotipo da Apple |
| `svg/Directory_Homer_Simpsons.svg`, `svg/amiga_folder_09.svg` | — | — | aceitos | — | **recusados**: personagem / marca (Simpsons, Amiga) |
| `svg/apps.svg`, `svg/books.svg` | — | — | **recusados** (`xlink:href`, `data-name`) | — | fora do escopo |
| `small/audio.svg` | — | `653195a2…` | aceito | 0,82 / 0,00 % | círculo, não é variante de pasta; sem `small/` aplicável |
| `template/base.ai`, `template/base.fig` | — | — | não são SVG | — | ignorados |

Não existe `svg/folder.svg`, nem arte para `documents` e `desktop` sem marca (a única “desktop” é um iMac com a
maçã), nem variantes `small/` de pasta: `folder`, `documents` e `desktop` ficam no Fluent. Papéis reais do app (vide
`icons/fluent/mapping.json`): `folder`/`inode-directory`, `downloads`, `documents`, `pictures`, `music`, `videos`,
`user-desktop`; o loader cobre `folder`, `downloads`, `music`, `pictures` e `videos`.

### Validador (allowlist) e política de fidelidade

Aceita só XML SVG sem DTD/entidade/instrução de processamento, sem texto, sem atributo com namespace
(`xlink:href`, `xml:`), sem `<use>`, `<image>`, `<style>`, `<script>`, `<feImage>`, `<foreignObject>`, animação.
Elementos: formas, `g`, `defs`, gradientes, e agora `filter` (`feGaussianBlur`, `feOffset`, `feColorMatrix`, `feFlood`,
`feComposite`, `feMerge`/`feMergeNode`, `feBlend`), `mask` e `clipPath`. Referências somente `url(#id)` (id
`[A-Za-z_][A-Za-z0-9_./-]{0,63}`) no atributo certo e para o tipo certo (`fill`/`stroke`→gradiente, `filter`→filter,
`mask`→mask, `clip-path`→clipPath); `url(` com `http:`, `file:`, `data:` ou id inexistente é recusado. `style` nunca é
repassado: só `mask-type:{alpha,luminance}` e `mix-blend-mode:{normal,multiply,soft-light,passthrough}` sobrevivem,
reserializados; qualquer outra declaração (`url()`, `@import`) recusa a arte. Em filtros, `in`/`in2` só citam
`SourceGraphic`, `SourceAlpha` ou um `result` anterior do mesmo filtro (sem `BackgroundImage`/`FillPaint`/futuro);
`stdDeviation` ≤ 64; `k1..k4` em [−64, 64] só com `arithmetic`; `values` ≤ 24 números; `mode`, `type`, `operator`
em listas fechadas.

Limites: 128 KiB, 1536 elementos, profundidade 16, 128 definições por tipo, 32 primitivas por filtro, 512 pontos de
referência, coordenadas ≤ 32768. Ciclos (mask/clipPath que se referenciam direta ou indiretamente) recusam. Expansão
exponencial: custo(c) = elementos do contêiner + Σ custo(alvo) **por ponto de referência** (duplicatas contam),
teto 20 000 (um “bomb” 8⁸ é recusado).

**Fidelidade (Qt 6.8.3, offscreen).** Medida contra `rsvg-convert` (referência), sobre branco: MAE = média de
|ΔR|,|ΔG|,|ΔB| (0..255) e % de pixels com algum canal >32. Qt aplica `feOffset`, `feGaussianBlur`, `feFlood`,
`feColorMatrix`, `feComposite`, `feBlend`(normal), `feMerge` e `mask` (luminância) — sintéticos: offset 0,000, blur
0,56, cadeia de sombra interna 1,17 (3,9 %), máscara 0,000. Qt **ignora**: `clip-path` (qualquer),
`feMorphology` (55 % dos pixels errados), `mix-blend-mode`, `mask-type:alpha` e modos `soft-light`.
Por isso: (1) `feMorphology` e as demais primitivas sem equivalência são recusadas com motivo; (2) `clip-path` só
passa se for **comprovadamente redundante** (um único `rect` sem transform cobrindo todo o `viewBox`); (3) os
efeitos que o Qt ignora nas artes reais aceitas afetam só realces/sombras de borda de ~1–2 px (silhueta e cores
idênticas), medidos em **MAE ≤ 4,0 e ≤ 8 % de pixels >32 a 128 px** (≤ 12 e ≤ 10 % a 32 px). Esse é o critério de
aceitação das artes instaladas; a degradação aceita é “perde a sombra/realce de borda”. O teste
`qtMatchesReferenceRendererWithinDocumentedError` aplica o mesmo critério (pula se não houver `rsvg-convert`).

Logs: o carregador registra (`qInfo`) o motivo da recusa de cada papel (`Folder11 pessoal: music.svg recusado: …`).
O resto (raster, tema temporário privado, 3:1 de contraste, Sobre) segue como antes. Os testes usam exclusivamente
SVGs sintéticos originais (`tests/icons/folder11_fixture.h`); `tests/icons/test_folder11_installer.py` testa o
instalador com servidor HTTP em 127.0.0.1 e conteúdo sintético (HOME temporário).

# Histórico: reconstrução estática da fase 3 (arte desenhada à mão, substituída)


## Evidência e recortes medidos

Referência antiga conferida: `.state/reference/explorer-window.png`, 1104×642 px; as medidas gerais e as cores de superfície vêm de `.state/reference/measurements.json` (build 26300.9711, Display Version 26H2). Não havia `STATIC_READY.json` da fase 2 no início da execução, portanto não foi usada evidência nova. A captura é estado estático, não há quadros de hover/pressed/disabled/seleção.

Coordenadas abaixo são pixels do PNG (origem no canto superior esquerdo), aproximadas pelo recorte visual; caixas incluem antialias e não são precisão subpixel. Cores são descrições visuais, não amostras RGB instrumentadas. Medidas de layout preexistentes: file list/topo y=135; ícones de linha de 16×16 aproximadamente. Captura não permite identificar asset original ou medir vetores subjacentes.

| Região / item efetivamente visível | Caixa aproximada (x,y,w,h) px | Observação visual usada |
|---|---:|---|
| Comandos: Novo (+) | (17,103,17,18) | círculo/mais escuro; rótulo Novo |
| Cortar | (119,103,18,19) | tesoura azul-clara |
| Copiar | (168,103,17,18) | folhas sobrepostas azul-claro |
| Colar | (216,103,18,19) | prancheta azul-clara |
| Renomear | (264,103,18,19) | letras/caixa azul-claro |
| Compartilhar | (312,103,18,19) | seta de saída azul-clara |
| Excluir | (359,103,18,19) | lixeira cinza |
| Classificar | (410,103,21,19) | setas azul/cinza; separada do texto |
| Visualizar | (536,103,21,19) | linhas cinza |
| Mais | (650,103,19,19) | três pontos escuros |
| OneDrive (nuvem) | (33,143,36,24) | nuvem azul, aparece maior que ícones de pasta |
| Área de Trabalho | (33,208,19,17) | monitor ciano com base; nome truncado |
| Downloads | (34,239,16,18) | seta verde para baixo/linha |
| Documentos | (34,272,17,18) | folha azul-acinzentada, linhas claras |
| Imagens | (33,305,18,17) | quadro azul com montanha clara |
| Músicas | (33,337,18,18) | disco circular rosa/salmão, nota branca |
| Vídeos | (33,370,18,17) | tira roxa, perfurações e play |
| Pastas Capturas de Tela e Público | (33,400,34,49) total | duas pastas amarelas comuns; cada glyph ~17×15 |
| Este Computador | (33,496,19,18) | monitor ciano; linha selecionada cinza, estado do item e não do ícone |
| Unidade de CD | (34,529,18,18) | unidade cinza e disco claro |
| Rede | (33,562,18,18) | globo azul |
| Amostras RGB mais frequentes nas caixas de recorte | caixas acima | Cortar/copiar/colar/renomear usam azul claro; nas caixas coloridas houve `#a3ceef` (16 px); o sinal de Novo mostrou `#0078d4` (9 px); Downloads `#39cf8e` (3 px); Documentos `#92adc8` (3 px); Imagens `#1691d9` (4 px); Música `#e58268` (3 px); Vídeos `#8e4beb` (8 px). Contagens baixas decorrem da escala e antialias; são pixels exatos do PNG, não estimativas vetoriais. |
| Pastas nos itens da lista | (177,171,18,16) | pastas amarelas idênticas em Documentos/Imagens/Projetos |
| Arquivos de texto | (180,255,14,17), (180,283,14,17) | folhas brancas/cinzas com linhas cinza-azuis |

A geometria colorida da seleção em “Este Computador” pertence ao fundo da linha e não foi incorporada ao SVG do ícone. O screenshot deixa ícones da janela e barra de navegação visíveis, mas sua reconstrução existente em código não é coberta pelo registry novo. O ícone de pin (fixado) na lateral também foi observado (~13×17 px, cinza), mas não foi incluído no registry novo. Sem asset/crop de resolução superior ou manifesto estático novo, estes casos e todos os estados animados/alternativos são **NÃO VALIDADOS**.

## SVGs e API

`icons/explorer/` já era um tema compilado pelo glob recursivo de `pcmanfm/CMakeLists.txt`; nenhuma mudança ao CMake de produção é necessária para os SVGs. Foram acrescentadas recriações SVG desenhadas à mão (substituídas pelo Fluent) dos comandos observados (`actions/{cut,copy,paste,rename,delete,sort,view,more,new,share}.svg` e `places/{documents,downloads,pictures,music,videos}.svg`) (a nuvem `places/onedrive.svg` foi removida depois); sem screenshot raster, DLL, fonte ou recurso Microsoft. `index.theme` agora lista a seção `scalable/actions`.

`pcmanfm/explorericons.{h,cpp}` expõe `PCManFM::ExplorerIcons::icon(name)` e `resourcePath(name)`, força o registro do qrc `explorer_icons` (necessário no link estático), retorna ícone nulo para nome desconhecido e enumera aliases explicitamente. Aliases de diretório: `folder`, `inode-directory` e `folder-publicshare` compartilham exatamente o SVG `places/folder.svg`. Nomes canônicos de lugares apontam para SVGs do tema preexistentes, incluindo `downloads`, `documents`, `pictures`, `music`, `videos`, `desktop`, `computer`, `optical-drive`, `network`, `trash`, `home` e `text-document`. Esses SVGs preexistentes não foram redesenhados nesta entrega.

## Testes e render

Teste QtTest separado (não conectado ao CMake compartilhado):

```sh
source /home/pedro/win11-explorer-qt/.deps/env.sh
cmake -S tests/icons -B .state/icons-test -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" -DCMAKE_PREFIX_PATH="$CMAKE_PREFIX_PATH"
cmake --build .state/icons-test --parallel 2
EXPLORER_ICONS_CONTACT_SHEET="$PWD/.state/icons-contact-sheet.png" QT_QPA_PLATFORM=offscreen .state/icons-test/tst_explorericons
```

Executado em Qt 6.8.3 real: 6/6 casos QtTest passaram, renderizando 25 IDs/aliases selecionados em 16, 20, 24 e 32 px; também verifica aliases, desconhecido→nulo, presença de pixels e que SVGs novos não têm script/URL externa/entidade. Os SVGs standalone de Documentos, Downloads, Imagens, Música e Vídeos foram feitos a partir dos glyphs da lateral observados; `folder-*` continua separado para ícones de pastas. Home e lixeira são mapeamentos de artwork preexistente, não vistos nessa captura: **NÃO VALIDADO**. O SVG “properties” não foi incluído porque não há evidência para ele. Os testes renderizam modo normal apenas; estados Disabled/Active/Selected não são simulados porque não foram observados/documentados para esses ícones. Contact sheet PNG: `.state/icons-contact-sheet.png`, 640×160, ícones a 32 px; verificação visual confirma 16 amostras sem glyph vazio. `ctest` não estava disponível no PATH desta imagem, mas o binário QtTest foi executado diretamente e passou.

## Instruções exatas de integração (fora do escopo deste commit)

1. Em `pcmanfm/CMakeLists.txt`, adicionar `explorericons.cpp` à lista `pcmanfm_CORE_SRCS`; não adicionar outro resource glob nem um segundo qrc (o glob e resource `explorer_icons` já estão configurados).
2. Incluir `explorericons.h` somente nos pontos de integração desejados. Mapear os ícones do modelo de lugares para os IDs semânticos acima e os comandos correspondentes para `new`, `cut`, `copy`, `paste`, `rename`, `share`, `delete`, `sort`, `view` e `more`; preservar as QActions/conexões existentes. As operações de fechar/voltar/avançar/atualizar/janela não foram objeto deste pacote.
3. Criar target de teste à parte a partir de `tests/icons/CMakeLists.txt` se desejado; não editar CMake de testes compartilhado nesta onda. Recursos de produção usam exatamente o nome `explorer_icons`, que a API inicializa uma vez para evitar descarte de qrc em link estático.
4. Conferir a exibição em tamanho de toolbar e lugares no Linux integrado e comparar estado equivalente da referência Windows; este pacote ainda não declara fidelidade visual em pixels.
