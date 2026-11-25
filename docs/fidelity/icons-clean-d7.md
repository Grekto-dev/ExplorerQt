# Ícones clean room — D7: ícone da barra de endereço (silhueta monocromática)

Pedido do usuário (2026-11-23, item 2): "no windows, o ícone da barra de endereço é apenas uma silhueta — vale pra todos os
diretórios, inclusive início, bibliotecas, etc; queremos o estilo do windows". Fonte: `.state/p8/ref/REPORT.md` §7 (VM Windows 11,
100 %, 96 dpi) e `.state/p8/user/2-address-icon.png`. Nenhuma captura entra no Git; só SVG, proveniência e números.

## O que o Windows mostra (REPORT §7) → o que o app mostra

O ícone é a **raiz do caminho**, silhueta de traço ≈ 1,1–1,4 px (1 coluna cheia + 1 parcial), 14–16 px de tinta, sem cor (saturação
máx. 11/255), **sem hover nem pressionado** (não é botão). O monitor serve para todo caminho de pasta/unidade/CD/biblioteca/Lixeira.

| local | Windows (REPORT §7) | SVG d7 | app (`ExplorerAddressIcon::kindFor`) |
|---|---|---|---|
| Início | casa | `addressbar-home` | a pasta pessoal do usuário (a que a barra lateral chama "Início") |
| Galeria | quadro com montanha+sol e moldura atrás | `addressbar-gallery` | `gallery://` (o app ainda não tem Galeria: glifo desenhado e medido, sem local que o use) |
| Este Computador, unidades (C:), CD, Downloads, Público, pasta comum, bibliotecas, Lixeira, OneDrive | monitor | `addressbar-computer` | todo caminho nativo que não é a pasta pessoal; `trash://`, `computer://`, `menu://`, `recent://`, `search://` |
| Rede | globo + monitor cheio pequeno | `addressbar-network` | `network://`, `smb://`, `sftp://`, `ftp://`, `dav://`… (qualquer outro esquema) |
| Área de Trabalho, Documentos, Imagens, Músicas, Vídeos, Capturas | nuvem colorida "Iniciar backup" do OneDrive (**logotipo, omitido**) | — | **monitor** (decisão do pedido: silhueta para todos; a nuvem é marca e não foi desenhada) |
| Unidade de rede mapeada (Z:) | **não capturada** (REPORT §8) | — | globo (`Rede`), **sem medida** |

- **Aba de título**: o REPORT não mediu ícone de aba; **não alterada** (continua como estava).
- **Tinta**: `currentColor` = `ButtonText` da paleta do botão (a mesma do chevron ao lado; segue claro/escuro). O Windows usa um cinza
  próprio (#636262 / #D3D1D0, ponto mais forte do traço); o app usa a cor do texto do tema (mais contrastante). Diferença declarada.
- **Hover / pressionado**: a tinta não muda (teste de pixels em repouso e hover); o fundo de hover do crumb é o do `explorerbreadcrumb`.
- **Tamanho**: célula fixa de 16 px lógicos centrada na caixa de ícone do botão (o `Fm::PathButton` reaplica `PM_ToolBarIconSize`=24 em
  troca de estilo; o `scaledPixmap` do motor ignora isso e a largura do botão não muda em relação ao que já era). Chamar `setIconSize` a cada
  refresh fecha o popup de estouro do breadcrumb (regressão apanhada por `explorer-chrome`): só se ajusta quando o tipo muda. DPR 1 / 1,5 / 2 rasterizados em pixels físicos (`QImageReader` no tamanho exato, sem reescala).
- **Conjunto Fluent**: a silhueta também vale no Fluent ("queremos o estilo do windows"). Os 4 SVG vão num recurso próprio
  (`address_glyphs`) embutido em **todas** as compilações (também só-Fluent). **Constante única para reverter:**
  `PCManFM::ExplorerAddressIcon::kSilhouetteInFluent` em `pcmanfm/exploreraddressicon.h` (`false` = com o Fluent ativo a primeira migalha
  volta ao ícone colorido `computer` anterior; o Clean sempre mostra a silhueta). Decidida a cada pintura (troca Clean↔Fluent ao vivo). O ramo `false` é
  exercitado de verdade: `setSilhouetteInFluentOverride()` (só teste) liga/desliga a chave com a janela aberta e `theRevertPointWorksInBothPositions`
  confere pixel a pixel a silhueta (ligada) e o ícone colorido anterior (desligada, conjunto Fluent); o teste não exige mais que a constante seja `true`
  (os testes que precisam da silhueta se pulam quando ela é `false`, nunca passam em vazio).
- **Falha do plugin SVG**: se o SVG não pode ser rasterizado (Qt sem plugin de imagem SVG), `AddressGlyphEngine::scaledPixmap` devolve o ícone colorido
  `computer` anterior (antes devolvia `{}` e a primeira migalha das raízes nativas, que não tem texto, sumia). Teste
  `aSvgThatCannotBeRasterisedFallsBackToThePreviousIcon` (`setSvgSourceOverride()` só de teste).

## Arte e medição

4 SVG desenhados à mão (`tools/icons/drivers/d7_build_svgs.py`; coordenadas digitadas numa célula 16×16, traço medido pela cobertura
de colunas/linhas do recorte, p.ex. parede da casa 0,87+0,25 ⇒ 1,12 px; ajuste por busca de poucos parâmetros — nenhum caminho foi
recuperado de pixels, sem traçado automático). Família **F5** (navegação), fragmento `icons/clean/fragments/d7.{mapping,provenance}.json`
(`tools/icons/drivers/d7_fragments.py`), mapping/provenance gerais só por `tools/icons/merge_fragments.py`. Uma dona por nome
(`addressbar-*`, nenhum alias). `cleanroom_check`: 0 problema(s). Sem `<image>`/texto/href/recurso externo.

Proveniência ligada ao SHA do recorte 64×36 (100 %, caixa (212,46)-(276,82) do quadro `full/addr-<tema>-<nome>.png`; recorte = sub-imagem
do quadro, verificado byte a byte, e SHA conferido com o `MANIFEST.md`). Só existe escala 100 % (os `-x8` são ampliações NEAREST, não escala
independente). Referência principal escura; clara registrada em `notes` (`light_ref_uid`). Os 11 recortes do monitor têm só **2 SHA distintos**
(escuro `7ce2e729…`, claro `49f8caa8…`; OneDrive difere, `87dc3c5f…`/`477352eb…`): são o mesmo glifo.

| SVG | tinta | traço medido (px) | referência (SHA do recorte escuro) |
|---|---|---|---|
| addressbar-home | 14×15 | 1,13 | `inicio` `7a2cccf80c50…` |
| addressbar-gallery | 16×16 | 1,38 (molduras), ~1,17 (montanha) | `galeria` |
| addressbar-computer | 16×15 | 1,25–1,28 | `thispc` `7ce2e7293663…` (+10 recortes) |
| addressbar-network | 16×16 | ~1,0 (círculo), 0,9 (grade) | `rede` `27936b446bcb…` |

### SSIM/IoU nativos a 100 % (`tools/icons/drivers/d7_compare.py`, rsvg 16 px sem supersampling)

**fitted** (rótulo: *ink-centred/fitted*; no código e no JSON era `placed`) = célula colada em (10,10) do recorte. Essa origem **foi derivada da tinta do
próprio recorte** (a tinta do monitor começa aí) e o score é calculado nesse mesmo recorte: mede **ajuste**, **não prova posição** no controle
(pela regra da skill clean-room só uma origem de controle conhecida de forma independente prova posição, e aqui não existe). **aligned** = caixas
de tinta alinhadas (só forma; a razão de tamanho ≈1,16–1,25 vem do recorte 20×20 usado e distorce o aligned do monitor). Limiar de tinta 32/255.
Os dois são "ink-centred / fitted shift" e **nenhum** dos dois é "origem de controle independente".

| glifo | tema | fitted SSIM | fitted IoU | aligned SSIM | aligned IoU | ΔE tinta |
|---|---|---|---|---|---|---|
| casa (Início) | claro | 0,994 | 0,977 | 0,979 | 0,898 | 3,8 |
| casa | escuro | 0,994 | 0,946 | 0,975 | 0,908 | 4,9 |
| quadro (Galeria) | claro | 0,984 | 0,980 | 0,983 | 0,974 | 0,7 |
| quadro | escuro | 0,984 | 0,981 | 0,978 | 0,981 | 5,1 |
| monitor (Este Computador = 10 recortes idênticos) | claro | 0,998 | 1,000 | 0,856 | 0,939 | 0,2 |
| monitor | escuro | 0,998 | 1,000 | 0,850 | 0,940 | 5,4 |
| monitor (OneDrive) | claro/escuro | 0,998 / 0,998 | 1,000 / 1,000 | 0,857 / 0,851 | 0,939 / 0,939 | 0,6 / 4,4 |
| globo+monitor (Rede) | claro | 0,988 | 0,967 | 0,980 | 0,903 | 2,1 |
| globo+monitor | escuro | 0,988 | 0,967 | 0,977 | 0,898 | 2,6 |

Os parâmetros foram ajustados nos mesmos recortes (mede ajuste, não generalização; para o monitor há 1 SHA por tema).

O driver é portável: `d7_compare.py [--ref DIR] [--out DIR]` (ou `$D7_REF`/`$D7_OUT`); sem nenhum deles procura `.state/p8/ref` neste checkout e nos
diretórios acima (um worktree em `<repo>/.state/worktrees/` acha o do repositório). Sem a árvore de referência sai com erro claro (código 2).

### Como o **app** pinta (Qt em Xephyr privado, 100 %, `tools/icons/drivers/d7_app_compare.py`)

Cobertura de tinta (luma entre fundo e o pixel mais forte de cada um; a superfície sob o ícone e o cinza da tinta diferem) contra o recorte:

| local | recorte | claro SSIM | escuro SSIM |
|---|---|---|---|
| Este Computador (`computer:///`) | thispc | 0,973 | 0,998 |
| pasta comum (`/usr`) | downloads | 0,974 | 0,998 |
| Lixeira (`trash:///`) | lixeira | 0,973 | 0,998 |
| Início (casa) | inicio | 0,970 | 0,994 |
| Rede (`network:///`) | rede | 0,950 | 0,976 |

Capturas antes/depois (fora do Git): `.state/p8/out/d7/app/{before,after,after-misc.png}` (claro/escuro, Clean e Fluent, repouso e hover; hover não muda a tinta). Antes: o monitor azul colorido
(e discos coloridos para Lixeira/Rede); depois: silhuetas monocromáticas como o recorte. Gate de contraste 3:1: `#636262` sobre #FFFFFF = 6,1 e
`#D3D1D0` sobre #202020 = 10,7 (SVG/palette); no app, o núcleo do traço mede ≥ 3:1 contra a superfície em todos os casos (teste de pixels).

## Lacunas declaradas

- Raízes não nativas (`computer:///`, `network:///`, `trash:///`) mantêm o texto ao lado do glifo (como antes); o Windows mostra só o ícone + chevron — não alterado.
- Galeria: não existe local "Galeria" no app; só o SVG (medido) e a regra `gallery://`.
- Nuvem OneDrive (Área de Trabalho/Documentos/Imagens/Músicas/Vídeos): logotipo omitido ⇒ monitor; Windows mostra a nuvem.
- Unidade de rede mapeada: sem captura (REPORT §8); recebe o globo por esquema (`smb://`…), não medido.
- Cinza da tinta do Windows ≠ tinta do tema (pedido: "tinta do texto do tema"). Espaçamento ícone→chevron/texto não alterado nesta fatia.
- Só 100 % medido na VM; 125/150/200 % só rasterizados e checados por geometria/massa de tinta (teste), sem referência.
- Sem hover do ícone no Windows (REPORT §7): o app também não muda a tinta; o fundo do crumb ao passar o mouse vem do ramo addrbar.

## Testes

`tests/icons/test_clean_d7.py` (CTest `clean-d7`): arquivos/fragmento, uma dona por nome, SHA/proveniência, SVG monocromático e limpo,
caixa de tinta medida (±1 px), gate 3:1, `currentColor`, `cleanroom_check` + build do tema em cópia temporária, constante de reversão.
`tests/icons/test_clean_d7.py` também confere que os drivers não têm caminho absoluto de uma máquina, que `--ref`/`$D7_REF` são respeitados e o rótulo *ink-centred/fitted*.
`tests/chrome/tst_addressicon.cpp` (CTest `explorer-addressicon-{fluent,clean}` e `-dpr-1.5/-2`): tabela local→glifo (19 casos), raster só
tinta e escala por DPR, e a janela real: pixels do ícone em claro/escuro × Início/pasta/biblioteca/Lixeira/Este Computador/Rede, em
repouso e com hover (sem matiz, tinta do tema, contraste ≥ 3:1, glifo certo por IoU contra o raster do app).
