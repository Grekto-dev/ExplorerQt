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
repositório, qrc, instalador ou pacote. Não há download, script de instalação de
arte nem tema do desktop a instalar.

Para optar pelo uso pessoal, obtenha e confira os arquivos por conta própria. Com
o app fechado, coloque **cópias regulares**, não links simbólicos, diretamente em
`${XDG_CONFIG_HOME:-$HOME/.config}/win11-explorer-qt/folder11-personal/` e abra o app
novamente. Não coloque o repositório inteiro ali, não inclua `index.theme` e não
use arquivos com logotipos. O app lê somente estes nomes:

| Nome local (obrigatório para o papel) | Variantes locais opcionais | Nomes no tema Qt |
|---|---|---|
| `folder.svg` | `folder-16.svg`, `folder-24.svg`, `folder-32.svg` | `folder`, `inode-directory` |
| `downloads.svg` | `downloads-16.svg`, `downloads-24.svg`, `downloads-32.svg` | `downloads`, `folder-download`, `folder-downloads` |
| `music.svg` | `music-16.svg`, `music-24.svg`, `music-32.svg` | `music`, `folder-music` |
| `pictures.svg` | `pictures-16.svg`, `pictures-24.svg`, `pictures-32.svg` | `pictures`, `folder-pictures` |

As variantes são usadas nos tamanhos de raster indicados; uma variante ausente
ou inválida usa o SVG base. Cada papel sem base válida, e todo nome fora da
tabela, mantém o Fluent correspondente. Não se classificam pastas pelo texto do
nome: Downloads, Música e Imagens só são substituídos onde o app ou o sistema de
arquivos já pede aquele papel. Para desativar, mova ou remova a pasta local e
reinicie o aplicativo. A troca claro/escuro troca o fallback Fluent, sem reler
os SVGs nem mudar as cores da arte pessoal.

No commit Folder11 `0eda4269bea53c3a4f16f47827146a254cf2c967`, estes são os
candidatos identificados **pelos nomes na árvore**; a arte e a compatibilidade
de cada SVG devem ser conferidas antes da cópia pessoal. Os hashes abaixo são de
**blobs Git**, não SHA-256 do conteúdo:

| Candidato upstream | Blob Git |
|---|---|
| `svg/downloads.svg` | `6c0d006271e24204c696514693cb67f0f1a2dc03` |
| `svg/music.svg` | `8b1462b6064f9a43f8e71198273a788de9a83021` |
| `svg/pictures.svg` | `336528ae64a02a09be326c8d0e0936b9cfd2eeba` |

A árvore auditada não tem `svg/folder.svg` nem variantes pequenas para os três
candidatos acima. Não mapeamos `svg/folder11.svg`: sua arte não foi confirmada
como pasta genérica sem marca. Os modelos `template/base.ai` e
`template/base.fig` não são SVGs aceitos. Sem uma pasta genérica sem marca e
compatível, deixe esse papel no Fluent.

**Validação:** somente arquivos regulares (máximo 128 KiB) são abertos pelos
descritores do diretório; links simbólicos na pasta do app, na pasta do pack
ou nos arquivos são recusados. O XML admite apenas um subconjunto vetorial:
formas, grupos, transformações simples e gradientes locais explicitamente
declarados (`url(#id)` no preenchimento/traço). DTD, entidades, instruções de
processamento, CSS, script, eventos, animação, `href`, imagens e referências
externas não passam. Também são limitadas a profundidade, a contagem de
elementos e as coordenadas. Arte sem transparência suficiente ou sem pixels com
contraste 3:1 sobre os fundos de seleção claro e escuro também fica no Fluent.

O código rasteriza somente o XML reserializado após validação (Qt SVG). O Qt
carrega apenas PNGs de um tema temporário privado, criado em execução e removido
na saída normal, com herança `win11-fluent`/`win11-fluent-dark`. O tema só existe
no processo do app, não é instalado e não se grava no perfil. Para o Sobre,
`qApp->property("grektoFolder11PersonalActive").toBool()` indica se ao menos um
papel está ativo; `QIcon::themeName()` passa a começar com
`grekto-folder11-personal` nesse caso. Os testes usam exclusivamente SVGs
sintéticos originais, inclusive ao pintar pastas selecionadas no app real.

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
