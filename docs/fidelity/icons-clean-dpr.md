# Ícones Clean: tamanho, DPR e limites do tema Qt

## Motor próprio (`ExplorerIcons::icon`)

O motor converte a caixa lógica em pixels físicos uma só vez. Os SVGs
empacotados têm canvas quadrado: o menor lado físico da caixa determina o
encaixe. Usa-se `@N` somente se o encaixe tiver exatamente `N` pixels e a
variante existir no conjunto e esquema ativos; caso contrário, usa-se o
SVG escalável. Por exemplo, `library-pictures` em `32×48` a 1× rasteriza
escalável em `32×32`, não `@48` reduzido a 32.

O cache por ícone inclui a caixa física, o DPR sem quantização, o esquema
claro/escuro, o conjunto Clean/Fluent e `QIcon::Mode`/`QIcon::State`. A
variante é determinada pelo nome e por esse contexto. O pixmap é
gerado a 1× **na caixa já física** e recebe o DPR pedido no final. A
opacidade de 36% em `Disabled` não muda. Em `library-pictures` de 27 px
lógicos, 1,758 produz 47 px físicos (escalável) e 1,761 produz 48 px
(`@48`), em ambas as ordens de consulta. A chave antiga arredondava ambos
os DPRs para o mesmo valor e devolvia a rasterização do primeiro pedido.

`QIconEngine::scaledPixmap` recebe a caixa **física** no contrato das
versões 6.6/6.7 e a caixa **lógica** a partir de 6.8. Só a segunda precisa
ser multiplicada por `scale`; o retângulo recebido em `paint` é lógico.
A distinção é de compilação. O runtime exercitado foi Qt **6.8.3**;
não houve build nem execução com Qt 6.6/6.7.

## `QIcon::fromTheme` e libfm-qt

A tabela compara pixels com os SVGs específicos embutidos no build,
sem usar `ExplorerIcons::resourcePath` como oráculo. O caminho libfm é
`Fm::IconInfo::fromName(...)->qicon()` com a biblioteca real do overlay.
Entre si, libfm e `QIcon::fromTheme` coincidiram em todas as linhas da matriz abaixo. Isso **não** significa que o
resolvedor do Qt/libfm equivale ao motor próprio: com DPR fracionário (1,5) o `pixmap` do Qt/libfm escolhe a
variante escalável, onde o motor próprio usa `@N`. Em `paint` os dois coincidem na matriz.

| Nome | Lado lógico × DPR | Lado físico | Motor próprio (`pixmap` / `paint`) | Qt/libfm `pixmap` | Qt/libfm `paint` |
| --- | ---: | ---: | --- | --- | --- |
| `folder` | 16 × 1 | 16 | `@16` | `@16` | `@16` |
| `folder` | 32 × 1 | 32 | `@32` | `@32` | `@32` |
| `library-pictures` | 48 × 1 | 48 | `@48` | `@48` | `@48` |
| `library-pictures` | 32 × 1 | 32 | escalável | escalável | escalável |
| `library-pictures` | 32 × 1,5 | 48 | `@48` | escalável | `@48` |
| `library-pictures` | 32 × 2 | 64 | escalável | escalável | escalável |
| `library-pictures` | 24 × 2 | 48 | `@48` | `@48` | `@48` |
| `folder` | 16 × 2 | 32 | `@32` | `@32` | `@32` |
| `folder` | 21 × 1,5 | 32 | `@32` | escalável | `@32` |

Em `pixmap`, o seletor de diretório do Qt 6.8.3 recebe a caixa lógica e
`ceil(DPR)`, embora o raster final respeite o DPR pedido. O probe no
`QIconLoaderEngine::entryForSize` do SDK observou a mesma entrada
`(32×32, escala 2)` para `library-pictures` a 1,5× e a 2×. Em `paint`,
os seletores receberam respectivamente `(48×48, 1)` e `(64×64, 1)`.
Um `index.theme` não consegue decidir entre `@48` e escalável quando
recebe o mesmo nome, tamanho lógico e escala de diretório. O layout
existente fica intacto: nada de remover hints, alterar DPR global,
interceptar libfm ou usar API privada em produção.

Em 1×, `pixmap` e `paint` coincidem pixel a pixel **nos pedidos quadrados
normais da tabela**. Para o retângulo `32×48` (e seu transposto), os três
`pixmap` também coincidem em `32×32` escalável. Em `paint`, o motor próprio
centraliza o quadrado, enquanto Qt/libfm esticam o mesmo raster até o
retângulo. `Disabled` no motor próprio é uma política da aplicação;
não se exige que o estilo de Qt/libfm aplique a mesma opacidade.

## Regressão

`tests/icons/tst_cleandpr.cpp` usa `pcmanfm-core`, os recursos Clean e
QtTest. Além da matriz, testa as duas ordens 47↔48, as caixas retangulares
em ambas as orientações e, nos mesmos objetos `QIcon`, as trocas
claro↔escuro e Clean↔Fluent, com Normal, Selected e Disabled. O teste
compara dimensões, DPR e/ou pixels, não só a presença de um ícone. As
expectativas específicas de seleção fracionária do loader são limitadas
ao Qt 6.8.3.

Registro de integração: o alvo `tst_cleandpr` (ligado a `pcmanfm-core` e `Qt6::Test`) e o teste CTest `clean-dpr` são
registrados em `tests/icons/CMakeLists.txt` **somente** na configuração com os recursos Clean (`EXPLORER_ICON_THEME=clean`,
build duplo); o build só-Fluent não contém o alvo. O teste roda com `QT_QPA_PLATFORM=offscreen`, `QT_QPA_PLATFORMTHEME=`
e `LD_LIBRARY_PATH` com o prefixo validado do overlay em primeiro lugar.
