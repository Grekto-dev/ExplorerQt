# Gate de contraste do tema Clean

O mínimo de produto é **3:1**, não uma medição do Explorer do Windows. Os SVGs, fragmentos, mapeamento e proveniência medidos continuam intactos. As diferenças abaixo são da **geração dos recursos Clean**; não mudam os ícones Fluent, o motor Qt, os QActions nem o código de Opções.

## O que o teste mede

- O Qt rasteriza em pixels físicos, a 1×, no estado normal/habilitado. O teste compõe RGBA sobre os fundos efetivamente usados: página, item sob hover e seleções ativa/inativa; painel lateral, hover e seleções com/sem foco; barra de endereço, barra de comandos e menu com suas variantes. Também mantém a envoltória documentada em [Ícones](icons.md). O registro de navegação cobre `chevron-right/down` e audita `pin`, `pin-nav` e expansores para uso futuro: o pino da lateral atual continua desenhado pelo delegate, e não passou a usar `pin-nav`.
- Para uma forma contar, os pixels que atingem 3:1 precisam cobrir pelo menos metade do maior eixo do glifo; em arte colorida, pixels isolados não contam e são necessários pelo menos quatro pixels conectados em partes de dois ou mais. O papel de `text-document` precisa de **um contorno/silhueta conectado nos dois eixos**. Para `text/plain`, o teste passa pelo ícone resolvido pelo libfm e verifica pelo menos duas linhas distintas de três pixels a 3:1 contra o próprio papel, a 16 e 32 px. O caso separado de **Opções** abre a ação real habilitada e mede as ilustrações de 27 px no recorte do diálogo, inclusive sobre o painel claro `#f7f7f7` sob o shell escuro.
- A matriz de raster cobre todos os desenhos Clean canônicos nos dois esquemas (itens a 16/32/48 px, ações a 16/18/20/48 px e variantes adicionais declaradas). Testes existentes continuam verificando aliases, fallback Fluent, DPR e Disabled a 0,36. O gate não exige 3:1 de um controle desabilitado, nem atribui ao fallback recursos Clean que não existem.

## Desvios de produto

- A tinta de produto tem precedência sobre `fill_light`/`fill_dark` medidos: pinos clareiam no escuro e escurecem no claro, assim como os expansores no claro. Traços subpixel frágeis (mais e chevron superior) ganham largura na saída gerada.
- Fundos claros exigem âmbar mais escuro na silhueta de pasta e ajustes pontuais de azul, roxo, verde e cinza em outros ícones coloridos. O escuro clareia os tons que não se separavam das seleções, mas mantém uma borda escura no desenho escalável de pasta para o painel claro de Opções.
- **Revisado em 2026-11-23 (pastas amarelas):** as regras que recoloriam aba/frente da pasta nos dois esquemas (marrom `#714A13…`, frente `#FFF0A1`) foram removidas: eram a causa de «as pastas ficaram com as cores erradas». Só o **lábio inferior** (≈ 2 % da altura) segue escurecido (claro: `#986514`; escuro escalável: `#B8801C`, por causa do painel de Opções sempre claro; oculta: opacidade 0,75). Números por região e antes/depois em [icons-clean-d1.md](icons-clean-d1.md). As linhas `folder` das tabelas abaixo descrevem o estado de `c9e095e`.
- Nos documentos, o contorno existente ganhou uma tinta azul-acinzentada escura e espessura na saída escalável; a folha clara continua distinguível no escuro e o contorno no claro. Os traços das variantes de texto de 16/32 px também escurecem. A ilustração escalável de 27 px prova o contorno; a dobra é visível nos recortes, mas não se exige distinguir as 23 linhas do desenho de 256 px nesse tamanho. Ícones de itens ocultos continuam atenuados, mas são gerados com opacidade 0,75 onde 0,50 tornava a forma ilegível; não são ações desabilitadas.

## Medidas antes/depois

Razão atingida pelo componente/traço no raster Qt (não o pico de um pixel), arredondada a três casas. O RED preservado também mede 2,673:1 para a tinta de `pin-nav` no branco; o valor rasterizado abaixo é a aproximação por busca do limiar.

| Ícone | Tamanho | Esquema / fundo | Antes | Depois |
|---|---:|---|---:|---:|
| `pin-nav`, `pin` | 16 | claro, branco `#ffffff` | 2,672 | 7,573 |
| `pin-nav`, `pin` | 16 | claro, lateral selecionada sem foco `#d9d9d9` | 1,894 | 5,365 |
| `pin-nav` | 16 | escuro, lateral selecionada com foco `#1d4e7a` | 3,242 | 5,072 |
| `expand` | 16 | claro, `#e6e6e6` | 2,558 | 5,275 |
| `tree-expand` | 16 | claro, `#e6e6e6` | 2,693 | 5,880 |
| `folder` | 16 | claro, página selecionada sem foco `#d9d9d9` | 1,563 | 5,199 |
| `folder` | 16 | escuro, página selecionada com foco `#505050` | 5,481 | 6,959 |
| `folder` | 27 | claro / escuro, Opções `#f7f7f7` | 2,060 / 2,060 | 4,882 / 6,720 |
| `text-document` | 16 | claro, página selecionada com foco `#cce8ff` | 2,367 | 10,490 |
| `text-document` | 32 | claro, página `#ffffff` | 2,973 | 13,307 |
| `text-document` | 32 | escuro, página selecionada com foco `#505050` | 7,582 | 7,582 |
| `text-document` | 27 | claro / escuro, Opções `#f7f7f7` | 1,065 / 1,065 | 8,449 / 8,449 |
| `documents` | 48 | escuro, página selecionada com foco `#505050` | 2,067 | 4,058 |
| `file-lnk-overlay` | 16 | claro, endereço pressionado `#dfe6ea` | 1,891 | 3,013 |

No GREEN a matriz tem **9.146 medições**, 151 desenhos canônicos e três ilustrações de Opções por esquema, sem resultado abaixo de 3:1. Os mínimos por esquema são 3,013 no claro e 3,150 no escuro. `CLEAN_CONTRAST_REPORT=1` com `tst_cleanapp -maxwarnings 0` lista as razões por glifo, tamanho e fundo; `build_clean_theme.py --check` valida a geração repetida offline.

## Evidência nativa

As duas tiras **não** são capturas de janela do aplicativo: são o plugin SVG do Qt 6.8.3 rasterizando os SVGs gerados pelo próprio build (tema `win11-clean`/`win11-clean-dark`), cada glifo no tamanho nativo. As geradas de novo a partir do tema do build integrado e do tema do `c9e095e` são idênticas byte a byte às versionadas. O recorte de **Opções** é diferente: os quatro painéis são recortes pixel a pixel de `QDialog::grab()` do diálogo real (antes: binário do `c9e095e`; depois: build integrado), localizados por correspondência exata.

Nas duas tiras, a primeira linha é `c9e095e`, e a segunda é a geração corrigida. Cada glifo foi rasterizado pelo plugin SVG do Qt 6.8.3 e mantido no tamanho indicado, sem ampliação. Colunas: `pin-nav`, `expand`, `tree-expand`, `pin`, `folder` (todos 16 px), `text-document` (16/32/27 px). Os quatro primeiros usam a seleção da lateral; pasta e texto usam fundos da página e a última coluna usa o fundo de Opções.

![Antes e depois no claro, em pixels nativos](icons-clean-contrast/raster-claro.png)

![Antes e depois no escuro, em pixels nativos](icons-clean-contrast/raster-escuro.png)

Recortes do diálogo **Opções de Pasta**, sem escala: antes à esquerda, depois à direita; shell claro em cima, escuro embaixo. O painel continua claro nos dois esquemas.

![Ilustração de texto no diálogo real](icons-clean-contrast/opcoes.png)

## Validação

Build Debug, Qt 6.8.3 e overlay libfm-qt conferido pela fonte patchada, pelos 99 headers instalados e pelo caminho físico do SONAME no app e no `tst_cleanapp`. O RED reproduziu o contraste insuficiente de tinta, raster e Opções em `c9e095e`; o GREEN passou nos quatro testes direcionados. CTest serial completou **39/39** com `ENABLE_HEAVY_TRANSFER_TESTS=OFF`. Execução offline em HOME, XDG, TMPDIR e sessão D-Bus privados; render offscreen. A checagem determinística gerou 1.172 arquivos, SHA-256 `409bfe725a6bbde988b2aff7a25ba6ee3357e45146180142735ff00bf1fda941`. Esses números são da worktree de correção. Na candidata integrada, que também recebe o ajuste de `terminal.svg` do D6, a mesma checagem gera 1.172 arquivos com SHA-256 `61e1eb47561ba1d44b9b3aa898360bf52cc18108902e6b4eaf7ecca06aa1b39b`; o `clean-app` passa com o gate de contraste nessa árvore. Logs e capturas completas da verificação local ficam em `.state/contrast/` (não versionados).
