# Tamanho dos ícones de arquivo, pasta e unidade (onda 25)

Pedido do usuário: em «Ícones grandes» os tipos de arquivo apareciam com tamanhos visuais muito diferentes (`.mp4` pequeno, `.pdf` grande e largo, `.ps1`
grande e escuro, `.txt` de folha estreita). Este documento mede o problema, mede a regra do Windows e descreve a normalização feita **uma vez**, em tempo
de renderização, a jusante das três camadas do tema Windows (Hayden baixado → redesenho próprio → Fluent) e do Fluent.

## Causas medidas

1. **Cada fonte tem margem e proporção próprias.** Folha «retrato» dos `.ico` (tinta de 0,875 da caixa), ilustração quase quadrada (`file-ps1` do redesenho:
   103×106 de 106), SVG com margem larga (Fluent: 0,75 da caixa), glifos de 24 px de grade.
2. **O caminho do libfm não ampliava o bitmap.** As visões de arquivos pediam o ícone ao tema freedesktop gerado dos `.ico`; ali cada quadro é uma entrada
   de tamanho fixo e o Qt **nunca amplia** um quadro: para uma caixa de 96/106 px ele entrega o quadro de 64 px e o centra. Medido (`iconsheet` com
   `ICONSHEET_THEME_PATH=1 EXPLORER_ICON_FRAME=0`, Windows, claro, caixa de 106 px, tinta largura×altura):
   `video` **45×58**, `text-document` **45×58**, `executable` **64×48** (caixa de 64!), `folder` **56×44**, contra `pdf` (SVG, redimensionado) **75×94**,
   `code` 71×94 e `file-ps1` **101×105**. É o `.mp4` de ~40 px da captura do usuário ao lado do `.pdf` de ~75 px.
3. **Contorno grosso no redesenho.** A regra `product_paint` de `icons/clean/palette.json` alargava o contorno das folhas redesenhadas (`document-word`,
   `spreadsheet`, `presentation`, `code`, `csv`…) de 1/3 para 12 unidades de 256 (4,7 %), com tinta azul-marinho: na caixa de 106 px, um traço de ~5 px
   contra o traço de ~1 px dos `.ico`. Agora 4 unidades (≈1,7 px a 106 px; 0,75 px a 48 px; o `.ico` do Hayden tem 3 unidades, de tinta cinza; a cor azul-marinho segue a mesma e o contraste 3:1 contra a folha clara se mantém).

## Regra do Windows (medida na VM, 2026-11-29)

`IShellItemImageFactory` (`SIIGBF_ICONONLY`, sem miniatura) para 44 itens de uma pasta de fixtures nos tamanhos 16/24/32/48/96/106/256, mais capturas do
Explorer em «Ícones grandes», «Extra grandes», «Médios», «Pequenos», «Lista» e «Detalhes» (a de «Ícones grandes» confere pixel a pixel com a API:
caixa de 96 px). Tinta = alfa > 16. Dados em `.state/p8/w25-ref/icons/` (`RESUMO.md`, `MANIFEST.md`, `shell-api*/`, `shell-api-measure.csv`); nada disso
está no repositório (arte do Windows).

| categoria | exemplos | tinta a 96 px | a 256 px | a 48 px | a 16 px |
|---|---|---|---|---|---|
| folha (retrato) | txt, mp4, mp3, png, docx, json, sh, py, sem extensão | 64×84 (altura 0,875; margem 6 px = 6,25 %) | 167×224 | 32×42 | 12×16 |
| folha, `pdf` | pdf | 68×84 | 179×224 | 36×42 | 16×16 |
| pasta | pasta, pastas especiais, Documentos… | 84×67 (largura 0,875) | 224×176 | 42×33 | 16×13 |
| arquivo compactado | zip, 7z, rar | 86×67 (largura 0,90; é uma pasta com zíper) | 227×176 | 43×33 | 16×14 |
| aplicativo | exe, bat, cmd | 96×72 (largura 1,00) | 256×192 | 48×36 | 16×12 |
| equipamento | Este Computador 84×75, lixeira 72×84, unidade C: 87×69 | | | | |
| exceções do próprio Windows | html, svg, url, xml, js, vbs, ps1 (ícones do Edge / WSH / PowerShell) | ~96×96 | | | |

Margens: 16 px → 0 (a tinta enche a caixa), 24 px → 2 px (0,917), ≥ 32 px → 0,875 (6,25 % de cada lado), centrada nos dois eixos (centro vertical
0,49–0,50). Tudo isso vale igual em «Ícones grandes» (96 px), «Extra grandes» (256), médios (48), pequenos/lista/detalhes (16): a «Lista» e os «Detalhes» a
16 px repetem 12×16 / 16×13 / 16×12 (`icons/details-16px-measure.txt`).

## Regra implementada

`pcmanfm/explorericonframe.{h,cpp}` (`IconFrame::normalize`) é o único ponto: `ThemedSvgEngine::rasterize` (`explorericons.cpp`), depois que a camada
respondeu e antes de pintar.

- **Categorias** (`tools/icons/gen_icon_frames.py` → `pcmanfm/explorericonframe_table.inc`, 183 nomes entre papéis e apelidos freedesktop): `Folha`,
  `Pasta`, `Equipamento`, `Aplicativo`; os glifos da interface (barra de comandos, navegação, janela, expansores, emblemas e a casa `home` de Início/barra de endereços) **não** são tocados (tamanhos exatos; a geometria medida da barra de endereços depende disso).
- **Quadro**: a maior dimensão da tinta mede `frameFraction(categoria, px)` · caixa (1,0 até 16 px; 0,917 a 24; 0,875 de 32 em diante; `Aplicativo` + 6,25 %
  com no máximo `(px-2)/px`), proporção mantida, centrada. Folha de retrato → altura = quadro; pasta/equipamento → largura (ou altura) = quadro.
- **Reescala a FONTE, nunca um bitmap pronto**: o vetor é redesenhado no tamanho que põe a tinta no quadro; do `.ico` se usa o quadro mais próximo **maior**
  (`WindowsIcons::bestFrame`) reduzido com suavização, e a 64 px ou menos o tamanho é procurado de 1 em 1 px (cada quadro tem sua margem e hinting). Se a tinta do
  quadro nativo já está dentro de 1,5 % / 0,5 px só é centrada, com os pixels hintados daquele tamanho.
- **Cache** por (papel, caixa em pixels de dispositivo, DPR, esquema, camada, época) em cada motor; a época sobe a cada `installTheme()`, portanto a troca de
  tema/esquema/re-download recalcula. O DPR entra como pixels de dispositivo: os quadros de 16/24 px são os de pixels físicos, como no Windows.
- **Os `.ico` não são tocados**: nada é gravado; o teste confere o hash da árvore do cache antes/depois de desenhar tudo.
- **Todas as superfícies**: as que já usavam `ExplorerIcons::icon` (lateral, Início, Este Computador, barra de endereços, abas, diálogos, Preferências) passam
  pelo ponto sem mudar; as que pediam o `QIcon` do libfm (lista de arquivos nos 6 modos, painel de detalhes, propriedades, pedidos de confirmação, menu de
  recentes) usam `ExplorerFileIcon::fromInfo` (`explorerfileicon.cpp`), que traduz os nomes do GIcon para `ExplorerIcons::icon` (mesma ordem de nomes do libfm).
  **Miniaturas de imagem/vídeo (QImage) não mudam.** `ExplorerFileIcon` também pula emblemas (`emblem-*`, a seta que o libfm lista em segundo para um `.lnk`) e traduz `application-x-ms-shortcut` → `shortcut` e `application-x-powershell` → `file-ps1`, que têm arte própria (sem isso o `.lnk` virava só a seta e o `.ps1` a folha em branco). Emblemas (atalho, bloqueio, nuvem) continuam desenhados pelo delegate a 1/2 do ícone do quadro.

## Antes → depois (Windows e Fluent, claro, dpr 1, caixa de 96 e de 16 px)

«Antes» = o que as camadas dão sozinhas por `ExplorerIcons::icon` (`EXPLORER_ICON_FRAME=0`); os números do caminho real do libfm estão na seção das causas
(o pior caso do usuário: `.mp4` 45×58 contra `.ps1` 101×105, razão **1,8** na altura da tinta; agora 70×92 e 70×92 a 106 px). Razão = maior/menor lado
longo de tinta na mesma categoria; as maiores discrepâncias antes eram `file-ps1` 96 contra `audio` 84 (Windows folha, 1,14), `usb` 80 contra `optical-drive` 90
(equipamento, 1,12) e `executable` 96 contra `font` 84 (aplicativo, 1,14). Fluent: `disk-image` 72 contra `code` 84 (folha, 1,17) e `pictures` 72 contra `folder-open` 84 (pasta, 1,17).

| tema | tamanho | categoria | n | menor tinta (px) | maior tinta (px) | razão máx/mín | razão de área |
|---|---:|---|---:|---|---|---:|---:|
| windows | 16 | sheet | 24 | 14 `pdf` → 16 `audio` | 16 `audio` → 16 `audio` | **1.14 → 1.00** | 1.35 → 1.17 |
| windows | 16 | folder | 26 | 14 `pictures` → 16 `archive` | 16 `archive` → 16 `archive` | **1.14 → 1.00** | 2.67 → 3.04 |
| windows | 16 | device | 11 | 14 `drive` → 15 `drive-system` | 16 `computer` → 16 `computer` | **1.14 → 1.07** | 2.39 → 1.96 |
| windows | 16 | app | 4 | 15 `file-bat` → 15 `file-bat` | 16 `executable` → 16 `executable` | **1.07 → 1.07** | 1.15 → 1.15 |
| windows | 96 | sheet | 24 | 84 `audio` → 84 `audio` | 96 `file-url` → 84 `audio` | **1.14 → 1.00** | 1.42 → 1.25 |
| windows | 96 | folder | 26 | 84 `desktop` → 84 `archive` | 90 `shared-folder` → 84 `archive` | **1.07 → 1.00** | 1.49 → 1.15 |
| windows | 96 | device | 11 | 80 `usb` → 83 `recycle-bin-full` | 90 `optical-drive` → 84 `computer` | **1.12 → 1.01** | 2.04 → 1.85 |
| windows | 96 | app | 4 | 84 `font` → 89 `file-msi` | 96 `executable` → 90 `executable` | **1.14 → 1.01** | 1.33 → 1.04 |
| fluent | 16 | sheet | 15 | 12 `disk-image` → 16 `audio` | 15 `unknown` → 16 `audio` | **1.25 → 1.00** | 2.28 → 2.59 |
| fluent | 16 | folder | 15 | 12 `pictures` → 16 `archive` | 15 `folder-open` → 16 `archive` | **1.25 → 1.00** | 2.50 → 3.17 |
| fluent | 16 | device | 6 | 12 `optical-drive` → 16 `computer` | 14 `computer` → 16 `computer` | **1.17 → 1.00** | 1.33 → 1.51 |
| fluent | 16 | app | 2 | 12 `executable` → 16 `executable` | 14 `font` → 16 `executable` | **1.17 → 1.00** | 1.19 → 1.71 |
| fluent | 96 | sheet | 15 | 72 `disk-image` → 84 `audio` | 84 `code` → 84 `audio` | **1.17 → 1.00** | 2.76 → 3.22 |
| fluent | 96 | folder | 15 | 72 `pictures` → 84 `archive` | 84 `folder-open` → 84 `archive` | **1.17 → 1.00** | 3.43 → 3.46 |
| fluent | 96 | device | 6 | 72 `optical-drive` → 84 `computer` | 82 `trash` → 84 `computer` | **1.14 → 1.00** | 1.30 → 1.61 |
| fluent | 96 | app | 2 | 72 `executable` → 90 `executable` | 81 `font` → 90 `executable` | **1.12 → 1.00** | 1.31 → 1.72 |

(A razão de **área** da tinta entre ícones de uma categoria sobe um pouco no Fluent depois do quadro porque os glifos de traço ocupam menos área que as
ilustrações cheias; a altura/largura, que é o que o olho compara, fica a ≤ 1 %.)

O `file-ps1` a 106 px: 101×105 → 90×93 (a ilustração de 1,0 da caixa passou ao quadro da folha). A 16 px o resultado do `.ico` pode ficar 1 px abaixo do quadro (razão ≤ 1,07).

## Inferido (não medido)

- O fator 0,0625 a mais para `Aplicativo` (o Windows enche 1,00 da caixa; aqui 0,9375 para a tinta não encostar na borda). As exceções do Windows (html/svg/url/
  xml/js/vbs/ps1 ocupando a caixa inteira) **não** foram copiadas: os papéis correspondentes (`file-web`, `file-url`, `file-ps1`, `code`) seguem a regra da folha,
  como o usuário pediu «padronizar».
- A interpolação linear entre 16, 24 e 32 px do fator (o Windows só foi medido nesses tamanhos e em 48, 96, 106, 256).
- O quadro de «Equipamento» (computador, unidades, lixeira, rede) é o mesmo 0,875 da pasta; o Windows mostra 0,875 a 0,92 (unidade 87/96).
- A categoria dos papéis com nome só do Fluent segue o mapa de `gen_icon_frames.py`; nomes freedesktop que nenhum papel conhece continuam sem quadro.

## Limites conhecidos

- **Nitidez dos `.ico`**: os quadros vão até 256 px. Um papel baixado só passa de 256 px se a caixa de dispositivo for maior (256 px a DPR 2 = 512 px: o quadro
  de 256 é ampliado 2×, mais macio que o SVG do redesenho/Fluent, que é redesenhado). Nada é ampliado além disso sem aviso: aqui é o aviso. O teste
  `edgeStep` mede a nitidez só nas camadas vetoriais nesses casos. A 106 px usa-se o quadro de 256 reduzido (sempre nítido).
- A 16 px o resultado do `.ico` é o quadro hintado de 16 (ou 20/24 reduzido) e pode ficar 1 px menor/maior que o quadro (tolerância de 1,5 px nos testes).
- O contraste 3:1 do contorno redesenhado a 16/32 px depende dos quadros desenhados à mão `@16`/`@32`, que não mudaram.

## Ferramentas e testes

- `tests/iconsizing/iconsheet.cpp` (alvo `iconsheet`, não é teste): `iconsheet <roles.json> <cache icons-windows> <saida> [dprs]` → `measure.csv` (um registro por
  tema × esquema × papel × tamanho × DPR: caixa de tinta, área, centro de massa), `sheet-*.png` (folha de contato) e `strip-*.png` (os tipos do usuário a 96/48/24 px).
  `EXPLORER_ICON_FRAME=0` = antes; `ICONSHEET_THEME_PATH=1` = o caminho do tema freedesktop de antes.
- `tests/iconsizing/tst_iconsizing.cpp` (CTest `icon-sizing`): todos os papéis de arquivo/pasta/unidade em Windows (fixture de `.ico` determinístico com margens e
  proporções diferentes por arquivo, ou o cache real com `W25_REAL_ICONS=<dir>`) e Fluent, claro/escuro, 16–256 px, DPR 1/1,5/2: tinta no quadro da categoria (±3 %),
  centro dentro de 1 px, sem tinta fora da caixa nem encostada (≥ 32 px), sem desfoque, faixa de área limitada, glifos sem quadro, proporção mantida, **nenhum `.ico`
  gravado** (hash da árvore igual), caminho do libfm e troca de tema ao vivo. RED: `W25_MUTATE_NOFRAME=1` (quadro desligado) → 14 falhas de 21; GREEN: 21/21.
- `tools/icons/gen_icon_frames.py --check` (CTest `icon-frames-table`).

## O cache real e o cache de imagens enquadradas

`W25_REAL_ICONS=<dir do icons-windows> tst_iconsizing theWindowsThemeFitsEveryFileRoleToItsFrame` roda a mesma verificação com os 40 `.ico` reais baixados (41 até a onda 40: o do disco do sistema saiu, ver icon-themes.md) (a cópia verificada
do cache do perfil `visual-preview`): 8/8 (claro/escuro × DPR 1, 1,5, 2). Um processo a mais de cache: `ExplorerIcons::icon()` cria um motor por chamada, por isso as imagens
enquadradas ficam num cache do processo (chave: papel, caixa, esquema, camada, estado, época do tema). Sem ele a página de Preferências levava ~280 s no teste
`windows-theme` (cada ícone refeito a cada pintura); com ele o teste inteiro leva ~55 s.
