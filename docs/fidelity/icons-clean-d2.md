# Ícones clean room F2 (arquivos) — relatório do agente d2 (fase 7, leva 3)

Autor: p7-d2 · branch `phase7/draw-d2`. SVG desenhados à mão (`tools/icons/drivers/d2_build_svgs.py` = base da leva 1/2,
`tools/icons/drivers/d2_art.py` = refinamentos da leva 3; ambos só montam texto SVG a partir de números escolhidos por
mim a partir de caixas/cores medidas; engrenagens = polígono paramétrico). Nenhum traçado automático, nenhum arquivo do
Windows; referências = capturas da VM em `.state/p7/ref/` (fora do Git). Medição: `tools/icons/drivers/d2_compare.py`
(saída em `.state/p7/out/d2/`: `metrics.json`, `metrics_leva2.json` = antes, `summary.md`, folhas referência | svg | diff).
Fragmentos: `icons/clean/fragments/d2.{mapping,provenance}.json` (`tools/icons/drivers/d2_fragments.py`). Teste:
`tests/icons/test_clean_d2.py` (só arquivos/fragmentos do d2; passa na árvore mesclada; não usa capturas).

## Entregas

90 SVG = 30 nomes × (base 256, `@32`, `@16`). Novos nomes da leva 3: `file-ps1`, `file-msi` (+ os da leva 2: `file-zero`,
`file-hidden`, `file-dll`, `file-css`, `file-config`, `file-bat`, `file-url`, `file-web`). `file-lnk-overlay` agora é o
selo isolado (tile branco + seta azul), usado também embutido no `shortcut`/`file-url`. Claro e escuro = mesma arte
(cores idênticas medidas). Não há `@48`: o Explorer usa arte própria a 48 px (página 32×42 com linhas a cada 3 px) e as
linhas "48" abaixo medem a arte de 256 reduzida (limitação conhecida; `text-document`, `shortcut`, `pdf` caem aí).

## O que mudou na leva 3

- **Medição no claro**: a folha `#FAFAFA` sobre `#FFFFFF` difere só 5 níveis e sumia com o limiar de tinta 32 do
  `compare.py`. O driver agora passa a `compare()` uma máscara por diferença ao fundo conhecido (limiar 3 no claro, 12 no
  escuro) e usa o mesmo limiar para o enquadramento; o escuro continua sendo a medida principal.
- **@16 a partir das capturas reais de 16 px**: `text-document`, `shortcut` e `archive` comparam contra as capturas da lista
  Detalhes (pass2, `list16/details/{doc-txt,atalho-doc,arch-zip}`), os demais contra os recortes "small" da 1ª passada.
  A folha de 16 px tem contorno de 1 px em gradiente (`#A5A5A5` → `#808283`), dobra de 3 px e linhas `#ADADAD` nas
  linhas 3,5,7…; o selo de atalho a 16 px é 8×8 com borda `#DCE1E9` e seta `#0E8BDB`. `exe`/`bat` a 16 px não têm moldura
  lateral visível (só a barra superior `#797774` de 1 px sobre `#FAFAFA`).
- **Alinhamento de pixel**: contornos agora caem em coordenadas de pixel inteiras (antes meio pixel → bbox 168×225 e linhas
  deslocadas); dobra de 48 px (borda vertical em x=118), linhas de texto até x=118 (4 primeiras) / 150, realce interno
  `#FCFCFD` na borda esquerda.
- Páginas "suaves" (contorno 1 px cinza) agora também em `audio`/`video`, `pdf`, `shortcut`, `file-config`, `file-ps1`;
  as páginas com contorno de 3 px `#797774` ficam em dll/db/css/iso/image/genéricas (medido por amostragem: ver tabela
  "O que a VM mostra" da leva 2).
- **PDF**: faixa `#F10013`→`#E50012` com bordas `#93000F`, letras P D F desenhadas em traço (6 px) e 5+1 linhas `#B3B3B3`,
  sem marca do fabricante (`trademark_omitted`).
- **Selo de atalho** corrigido (tile 37×37 com 2 px de borda `#E4E8EE`, seta de 5 px `#1B9DE2`→`#0984D9`): a referência
  `list96/lg/atalho-doc` está recortada pelo retângulo da lista (a folha aparece cortada), então só serviu como conferência
  visual do selo; a medição do selo isolado usa o recorte do tile dentro de `lnk-file@256` e `list16/details/atalho-doc`.

## Antes/depois — medição em escala nativa, tema indicado em cada linha

**Comparação indicativa nos dois temas: as diferenças antes→depois não isolam o efeito do redesenho.** Mudaram três
aspectos do protocolo em relação à leva 2 (`metrics_leva2.json`):

- O limiar de diferença de tinta ao fundo (comparação e enquadramento) passou de **32→12 no escuro** e de **32→3 no claro**.
- No enquadramento do SVG, o limiar do alfa passou de **40→20 nos dois temas**.
- Houve **três trocas de referência entre pares comparáveis**: as linhas de 16 px claras de `archive`, `shortcut` e
  `text-document` passaram de `small` (P1) para `list16/details/{arch-zip,atalho-doc,doc-txt}` (P2, respectivamente).
  As três linhas escuras de 16 px desses ícones também usam P2, mas são novas: não têm valor anterior.

`–` = sem medição anterior. Escala nativa aqui significa que a arte não é reescalada para a caixa de tinta da referência;
os centros das caixas são alinhados. Nas linhas de 48 px, a arte base de 256 é renderizada a 48 px, sem desenho `@48`.

| ícone | tam/tema | SSIM antes | SSIM depois | IoU depois |
|---|---|---|---|---|
| shortcut | 16 dark | – | 0.97 | 0.95 |
| shortcut | 16 light | 0.42 | 0.94 | 0.71 |
| shortcut | 32 dark | 0.52 | 0.62 | 0.92 |
| shortcut | 48 dark | 0.49 | 0.49 | 0.88 |
| shortcut | 256 dark | 0.31 | 0.84 | 0.98 |
| pdf | 16 light | 0.43 | 0.66 | 0.64 |
| pdf | 48 dark | 0.52 | 0.59 | 0.94 |
| pdf | 256 dark | 0.43 | 0.88 | 0.99 |
| font | 16 light | 0.17 | 0.35 | 0.73 |
| font | 48 dark | 0.24 | 0.91 | 0.98 |
| font | 256 dark | 0.50 | 0.89 | 0.99 |
| file-url | 16 light | 0.58 | 0.63 | 0.80 |
| file-url | 48 dark | 0.21 | 0.31 | 0.81 |
| file-url | 256 dark | 0.50 | 0.56 | 0.79 |
| file-web | 16 light | 0.50 | 0.56 | 0.85 |
| file-web | 48 dark | 0.27 | 0.37 | 0.82 |
| file-web | 256 dark | 0.52 | 0.58 | 0.79 |
| file-config | 16 light | 0.15 | 0.27 | 0.53 |
| file-config | 32 dark | 0.57 | 0.70 | 0.90 |
| file-config | 48 dark | 0.59 | 0.67 | 0.93 |
| file-config | 256 dark | 0.65 | 0.72 | 0.93 |
| archive | 16 dark | – | 0.77 | 0.93 |
| archive | 16 light | 0.54 | 0.72 | 0.93 |
| archive | 48 dark | 0.66 | 0.75 | 0.96 |
| archive | 256 dark | 0.67 | 0.69 | 0.95 |
| audio | 16 light | 0.25 | 0.58 | 0.52 |
| audio | 32 dark | 0.73 | 0.75 | 0.89 |
| audio | 48 dark | 0.84 | 0.83 | 0.95 |
| audio | 256 dark | 0.72 | 0.91 | 0.98 |
| video | 16 light | 0.25 | 0.58 | 0.52 |
| video | 32 dark | 0.73 | 0.75 | 0.89 |
| video | 48 dark | 0.84 | 0.83 | 0.95 |
| video | 256 dark | 0.72 | 0.91 | 0.98 |
| executable | 16 light | 0.62 | 0.92 | 0.74 |
| executable | 48 dark | 0.75 | 0.72 | 1.00 |
| executable | 256 dark | 0.74 | 0.97 | 1.00 |
| file-bat | 16 light | 0.50 | 0.83 | 0.62 |
| file-bat | 48 dark | 0.78 | 0.78 | 1.00 |
| file-bat | 256 dark | 0.77 | 0.85 | 1.00 |
| text-document | 16 dark | – | 0.83 | 0.89 |
| text-document | 16 light | 0.36 | 0.66 | 0.73 |
| text-document | 48 dark | 0.51 | 0.51 | 0.96 |
| text-document | 256 dark | 0.80 | 0.82 | 0.99 |
| file-hidden | 16 light | 0.43 | 0.43 | 0.58 |
| file-hidden | 32 dark | 0.50 | 0.50 | 0.82 |
| file-hidden | 48 dark | 0.56 | 0.56 | 0.99 |
| file-hidden | 256 dark | 0.85 | 0.87 | 0.99 |
| file-ps1 | 16 light | – | 0.46 | 0.71 |
| file-ps1 | 48 dark | – | 0.57 | 0.91 |
| file-ps1 | 256 dark | – | 0.70 | 0.99 |
| file-msi | 16 light | – | 0.69 | 0.79 |
| file-msi | 32 dark | – | 0.74 | 0.97 |
| file-msi | 48 dark | – | 0.64 | 0.93 |
| file-msi | 256 dark | – | 0.80 | 0.97 |

### Resumo (médias das 145 linhas em escala nativa; não inclui o selo)

| tam | tema | n | SSIM | IoU | MAE |
|---|---|---|---|---|---|
| 256 | dark | 29 | 0.866 | 0.974 | 9.1 |
| 256 | light | 11 | 0.919 | 0.871 | 10.8 |
| 48 | dark | 29 | 0.671 | 0.918 | 15.2 |
| 48 | light | 29 | 0.428 | 0.821 | 14.3 |
| 32 | dark | 15 | 0.782 | 0.933 | 11.6 |
| 16 | dark | 3 | 0.856 | 0.922 | 8.5 |
| 16 | light | 29 | 0.646 | 0.683 | 11.2 |

### Selo isolado (`file-lnk-overlay`) — apenas *fit*, sem medição em escala nativa

Os escores são da forma depois do ajuste à caixa de tinta do recorte do selo. A classe é a da **captura do atalho**,
não a dimensão do selo; a razão de largura e altura é a observada antes do ajuste. Não há série histórica do selo.

| classe da captura | tema | ref | SSIM fit | IoU fit | MAE fit | ΔE tinta fit | ΔE px fit | razão w×h pré-fit |
|---|---|---|---|---|---|---|---|---|
| 16 | dark | tile-of-list16 | 0.689 | 0.956 | 20.8 | 3.039 | 16.526 | 0.67×0.60 |
| 16 | light | tile-of-list16 | 0.425 | 0.723 | 16.9 | 2.981 | 15.816 | 0.67×0.60 |
| 256 | dark | tile-of-lnk | 0.788 | 0.987 | 13.8 | 1.66 | 7.495 | 1.01×1.01 |

### Tabela completa em escala nativa

`ref` = visualização da captura usada (`list16` = P2). SSIM/IoU e erros sem `fit` são da medição nativa; `SSIM fit` é uma
segunda medição, feita após redimensionar a arte para a caixa de tinta da referência.

| ícone | tam | tema | ref | SSIM | IoU | SSIM fit | MAE | ΔE tinta | ΔE px | razão w×h |
|---|---|---|---|---|---|---|---|---|---|---|
| document-generic | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| document-generic | 32 | dark | content | 0.908 | 0.957 | 0.874 | 6.2 | 1.675 | 4.348 | 1.00×1.00 |
| document-generic | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| document-generic | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| document-generic | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| document-generic | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| unknown | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| unknown | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| unknown | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| unknown | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| unknown | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| file-unknown | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| file-unknown | 32 | dark | content | 0.908 | 0.957 | 0.874 | 6.2 | 1.675 | 4.348 | 1.00×1.00 |
| file-unknown | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| file-unknown | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| file-unknown | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| file-unknown | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| file-zero | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| file-zero | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| file-zero | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| file-zero | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| file-zero | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| document-word | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| document-word | 32 | dark | content | 0.908 | 0.957 | 0.874 | 6.2 | 1.675 | 4.348 | 1.00×1.00 |
| document-word | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| document-word | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| document-word | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| document-word | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| spreadsheet | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| spreadsheet | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| spreadsheet | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| spreadsheet | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| spreadsheet | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| presentation | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| presentation | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| presentation | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| presentation | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| presentation | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| csv | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| csv | 32 | dark | content | 0.908 | 0.957 | 0.874 | 6.2 | 1.675 | 4.348 | 1.00×1.00 |
| csv | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| csv | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| csv | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| csv | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| code | 16 | light | small | 0.771 | 0.692 | 0.960 | 8.6 | 7.002 | 7.963 | 1.00×1.00 |
| code | 48 | dark | tiles | 0.741 | 0.901 | 0.974 | 13.1 | 0.182 | 5.811 | 0.93×0.95 |
| code | 48 | light | medium | 0.398 | 0.794 | 0.934 | 11.9 | 23.646 | 3.304 | 0.93×0.95 |
| code | 256 | dark | xl | 0.981 | 0.994 | 0.991 | 1.9 | 0.022 | 0.714 | 1.00×1.00 |
| code | 256 | light | xl | 0.977 | 0.963 | 0.991 | 2.2 | 24.797 | 0.739 | 1.00×1.00 |
| text-document | 16 | dark | list16 | 0.828 | 0.890 | 0.639 | 10.7 | 7.859 | 11.526 | 1.06×1.05 |
| text-document | 16 | light | list16 | 0.659 | 0.726 | 0.431 | 10.9 | 10.513 | 13.168 | 1.08×1.05 |
| text-document | 48 | dark | tiles | 0.506 | 0.959 | 0.268 | 15.4 | 2.719 | 9.097 | 0.98×1.01 |
| text-document | 48 | light | xl | 0.190 | 0.909 | 0.108 | 17.1 | 26.388 | 11.487 | 0.98×1.01 |
| text-document | 256 | dark | xl | 0.822 | 0.991 | 0.757 | 6.7 | 1.296 | 2.778 | 1.00×1.00 |
| file-hidden | 16 | light | small | 0.434 | 0.578 | 0.456 | 8.3 | 2.667 | 7.759 | 1.06×1.05 |
| file-hidden | 32 | dark | content | 0.497 | 0.823 | 0.319 | 14.1 | 2.266 | 7.492 | 1.13×1.10 |
| file-hidden | 48 | dark | tiles | 0.563 | 0.989 | 0.350 | 7.6 | 1.487 | 5.233 | 0.98×1.00 |
| file-hidden | 48 | light | xl | 0.275 | 0.790 | 0.202 | 8.6 | 12.668 | 6.403 | 0.98×1.01 |
| file-hidden | 256 | dark | xl | 0.868 | 0.994 | 0.894 | 3.4 | 0.431 | 1.661 | 1.00×1.00 |
| audio | 16 | light | small | 0.576 | 0.523 | 0.740 | 15.8 | 3.993 | 13.997 | 1.20×1.14 |
| audio | 32 | dark | content | 0.746 | 0.891 | 0.838 | 19.7 | 2.0 | 15.769 | 1.04×1.03 |
| audio | 48 | dark | tiles | 0.835 | 0.947 | 0.789 | 12.2 | 1.453 | 9.599 | 0.98×1.01 |
| audio | 48 | light | xl | 0.532 | 0.899 | 0.636 | 13.8 | 1.529 | 12.167 | 0.98×1.01 |
| audio | 256 | dark | xl | 0.912 | 0.980 | 0.870 | 5.6 | 0.518 | 3.323 | 1.00×1.00 |
| video | 16 | light | small | 0.576 | 0.523 | 0.740 | 15.8 | 3.993 | 13.997 | 1.20×1.14 |
| video | 32 | dark | content | 0.746 | 0.891 | 0.838 | 19.7 | 2.0 | 15.769 | 1.04×1.03 |
| video | 48 | dark | tiles | 0.835 | 0.947 | 0.789 | 12.2 | 1.453 | 9.599 | 0.98×1.01 |
| video | 48 | light | xl | 0.532 | 0.899 | 0.636 | 13.8 | 1.529 | 12.167 | 0.98×1.01 |
| video | 256 | dark | xl | 0.912 | 0.980 | 0.870 | 5.6 | 0.518 | 3.323 | 1.00×1.00 |
| image | 16 | light | small | 0.701 | 0.784 | 0.773 | 13.8 | 9.232 | 17.602 | 1.00×1.00 |
| image | 32 | dark | content | 0.771 | 0.957 | 0.655 | 13.9 | 11.15 | 14.524 | 1.00×1.00 |
| image | 48 | dark | tiles | 0.658 | 0.901 | 0.756 | 18.0 | 6.209 | 11.956 | 0.93×0.95 |
| image | 48 | light | xl | 0.320 | 0.769 | 0.715 | 16.7 | 7.217 | 10.452 | 0.93×0.95 |
| image | 256 | dark | xl | 0.858 | 0.994 | 0.863 | 9.4 | 5.819 | 6.404 | 1.00×1.00 |
| pdf | 16 | light | small | 0.657 | 0.640 | 0.770 | 12.6 | 4.618 | 13.18 | 1.00×1.00 |
| pdf | 48 | dark | tiles | 0.593 | 0.936 | 0.449 | 21.1 | 10.743 | 20.964 | 0.94×1.01 |
| pdf | 48 | light | xl | 0.360 | 0.865 | 0.322 | 24.2 | 5.418 | 20.257 | 0.94×1.01 |
| pdf | 256 | dark | xl | 0.877 | 0.991 | 0.853 | 6.3 | 1.29 | 4.102 | 1.00×1.00 |
| file-dll | 16 | light | small | 0.491 | 0.591 | 0.718 | 16.1 | 8.436 | 12.213 | 1.00×1.14 |
| file-dll | 32 | dark | content | 0.798 | 0.957 | 0.694 | 11.6 | 1.801 | 8.848 | 1.00×1.00 |
| file-dll | 48 | dark | tiles | 0.646 | 0.901 | 0.814 | 17.1 | 0.122 | 8.771 | 0.93×0.95 |
| file-dll | 48 | light | xl | 0.308 | 0.756 | 0.773 | 15.8 | 14.258 | 6.599 | 0.93×0.95 |
| file-dll | 256 | dark | xl | 0.833 | 0.994 | 0.833 | 8.8 | 0.127 | 3.766 | 1.00×1.00 |
| database | 16 | light | small | 0.491 | 0.591 | 0.718 | 16.1 | 8.436 | 12.213 | 1.00×1.14 |
| database | 32 | dark | content | 0.798 | 0.957 | 0.694 | 11.6 | 1.801 | 8.848 | 1.00×1.00 |
| database | 48 | dark | tiles | 0.646 | 0.901 | 0.814 | 17.1 | 0.122 | 8.771 | 0.93×0.95 |
| database | 48 | light | xl | 0.308 | 0.756 | 0.773 | 15.8 | 14.258 | 6.599 | 0.93×0.95 |
| database | 256 | dark | xl | 0.833 | 0.994 | 0.833 | 8.8 | 0.127 | 3.766 | 1.00×1.00 |
| file-css | 16 | light | small | 0.466 | 0.587 | 0.741 | 15.1 | 10.86 | 10.818 | 1.00×1.14 |
| file-css | 32 | dark | content | 0.866 | 0.957 | 0.825 | 8.6 | 2.03 | 6.29 | 1.00×1.00 |
| file-css | 48 | dark | tiles | 0.699 | 0.901 | 0.884 | 14.9 | 0.215 | 7.118 | 0.93×0.95 |
| file-css | 48 | light | xl | 0.356 | 0.764 | 0.844 | 13.6 | 18.767 | 4.858 | 0.93×0.95 |
| file-css | 256 | dark | xl | 0.888 | 0.994 | 0.891 | 5.0 | 0.183 | 2.044 | 1.00×1.00 |
| disk-image | 16 | light | small | 0.395 | 0.622 | 0.631 | 16.0 | 7.922 | 11.438 | 1.00×1.14 |
| disk-image | 32 | dark | content | 0.810 | 0.957 | 0.732 | 9.6 | 2.913 | 7.209 | 1.00×1.00 |
| disk-image | 48 | dark | tiles | 0.601 | 0.901 | 0.747 | 16.9 | 1.229 | 8.639 | 0.93×0.95 |
| disk-image | 48 | light | xl | 0.263 | 0.755 | 0.707 | 15.6 | 24.953 | 6.616 | 0.93×0.95 |
| disk-image | 256 | dark | xl | 0.889 | 0.994 | 0.892 | 7.1 | 0.805 | 3.014 | 1.00×1.00 |
| font | 16 | light | small | 0.350 | 0.729 | 0.267 | 9.6 | 43.366 | 13.447 | 1.00×1.00 |
| font | 48 | dark | tiles | 0.909 | 0.981 | 0.857 | 6.5 | 1.224 | 4.435 | 0.98×1.00 |
| font | 48 | light | xl | 0.707 | 0.938 | 0.753 | 6.4 | 16.435 | 4.729 | 0.98×0.95 |
| font | 256 | dark | xl | 0.888 | 0.990 | 0.887 | 8.4 | 1.215 | 4.163 | 1.00×1.00 |
| file-config | 16 | light | small | 0.267 | 0.527 | 0.275 | 11.5 | 2.119 | 6.007 | 1.15×1.07 |
| file-config | 32 | dark | content | 0.699 | 0.899 | 0.604 | 11.0 | 0.504 | 6.946 | 1.04×1.04 |
| file-config | 48 | dark | tiles | 0.666 | 0.926 | 0.644 | 13.1 | 0.339 | 6.989 | 0.99×1.02 |
| file-config | 48 | light | xl | 0.475 | 0.838 | 0.476 | 10.2 | 18.741 | 6.737 | 0.99×1.03 |
| file-config | 256 | dark | xl | 0.721 | 0.929 | 0.737 | 17.9 | 0.587 | 5.089 | 0.99×1.02 |
| archive | 16 | dark | list16 | 0.769 | 0.928 | 0.651 | 10.9 | 9.022 | 22.062 | 0.94×0.93 |
| archive | 16 | light | list16 | 0.717 | 0.929 | 0.517 | 8.5 | 9.993 | 19.157 | 0.94×0.93 |
| archive | 48 | dark | tiles | 0.749 | 0.960 | 0.685 | 11.2 | 1.154 | 11.258 | 1.00×1.00 |
| archive | 48 | light | xl | 0.682 | 0.910 | 0.582 | 10.4 | 5.9 | 11.303 | 1.00×1.00 |
| archive | 256 | dark | xl | 0.688 | 0.946 | 0.694 | 20.2 | 1.92 | 12.421 | 1.01×0.99 |
| executable | 16 | light | small | 0.915 | 0.742 | 0.986 | 5.1 | 0.924 | 7.692 | 1.00×1.00 |
| executable | 48 | dark | tiles | 0.721 | 1.000 | 0.621 | 12.8 | 2.421 | 8.875 | 1.00×1.00 |
| executable | 48 | light | xl | 0.646 | 0.748 | 0.585 | 13.9 | 0.575 | 10.239 | 1.00×1.00 |
| executable | 256 | dark | xl | 0.973 | 1.000 | 0.971 | 1.9 | 2.168 | 0.938 | 1.00×1.00 |
| file-bat | 16 | light | small | 0.825 | 0.616 | 0.821 | 5.9 | 7.742 | 8.37 | 1.00×1.00 |
| file-bat | 48 | dark | tiles | 0.784 | 1.000 | 0.711 | 11.3 | 0.299 | 6.928 | 1.00×1.00 |
| file-bat | 48 | light | xl | 0.714 | 0.825 | 0.683 | 12.4 | 8.757 | 7.119 | 1.00×1.00 |
| file-bat | 256 | dark | xl | 0.853 | 1.000 | 0.843 | 11.1 | 0.08 | 4.617 | 1.00×1.00 |
| shortcut | 16 | dark | list16 | 0.973 | 0.949 | 0.968 | 3.8 | 1.789 | 4.602 | 1.00×1.00 |
| shortcut | 16 | light | list16 | 0.941 | 0.712 | 0.949 | 4.0 | 4.905 | 5.201 | 1.00×1.00 |
| shortcut | 32 | dark | content | 0.623 | 0.917 | 0.510 | 17.9 | 6.399 | 14.186 | 1.03×1.00 |
| shortcut | 48 | dark | tiles | 0.489 | 0.879 | 0.392 | 21.6 | 2.373 | 11.362 | 1.00×1.01 |
| shortcut | 48 | light | medium | 0.298 | 0.837 | 0.223 | 14.9 | 25.925 | 11.542 | 1.01×1.01 |
| shortcut | 256 | dark | xl | 0.837 | 0.983 | 0.846 | 6.6 | 1.26 | 3.244 | 1.01×1.00 |
| shortcut | 256 | light | xl | 0.811 | 0.823 | 0.824 | 6.0 | 10.073 | 3.109 | 1.01×1.00 |
| file-url | 16 | light | small | 0.635 | 0.805 | 0.545 | 15.4 | 7.073 | 32.922 | 1.02×1.00 |
| file-url | 48 | dark | tiles | 0.314 | 0.812 | 0.221 | 32.8 | 15.944 | 37.213 | 0.97×0.99 |
| file-url | 48 | light | medium | 0.372 | 0.798 | 0.299 | 28.4 | 11.183 | 36.326 | 0.97×0.99 |
| file-url | 256 | dark | xl | 0.560 | 0.793 | 0.599 | 41.9 | 14.128 | 34.736 | 0.97×0.98 |
| file-url | 256 | light | xl | 0.503 | 0.094 | 0.475 | 93.2 | 14.769 | 39.938 | 1.05×1.05 |
| file-web | 16 | light | small | 0.556 | 0.852 | 0.415 | 19.3 | 13.413 | 38.687 | 1.00×1.00 |
| file-web | 48 | dark | tiles | 0.371 | 0.821 | 0.278 | 28.0 | 14.067 | 36.109 | 0.97×0.99 |
| file-web | 48 | light | xl | 0.412 | 0.826 | 0.330 | 26.7 | 13.388 | 35.481 | 0.97×0.99 |
| file-web | 256 | dark | xl | 0.582 | 0.794 | 0.612 | 40.1 | 14.186 | 35.208 | 0.97×0.98 |
| file-ps1 | 16 | light | small | 0.459 | 0.705 | 0.527 | 13.4 | 2.077 | 16.002 | 1.05×1.00 |
| file-ps1 | 48 | dark | tiles | 0.567 | 0.907 | 0.517 | 19.1 | 3.596 | 10.905 | 1.08×1.00 |
| file-ps1 | 48 | light | xl | 0.409 | 0.860 | 0.431 | 14.6 | 8.317 | 11.167 | 1.08×0.96 |
| file-ps1 | 256 | dark | xl | 0.696 | 0.988 | 0.698 | 17.6 | 1.206 | 8.937 | 1.00×1.00 |
| file-msi | 16 | light | small | 0.691 | 0.789 | 0.759 | 13.5 | 6.251 | 16.17 | 1.02×1.08 |
| file-msi | 32 | dark | content | 0.742 | 0.967 | 0.762 | 11.9 | 1.907 | 11.799 | 0.97×0.98 |
| file-msi | 48 | dark | tiles | 0.638 | 0.931 | 0.649 | 14.4 | 1.811 | 10.233 | 0.98×0.96 |
| file-msi | 48 | light | xl | 0.659 | 0.921 | 0.630 | 14.3 | 1.938 | 10.336 | 0.98×0.96 |
| file-msi | 256 | dark | xl | 0.803 | 0.974 | 0.814 | 13.7 | 0.565 | 7.767 | 1.00×1.00 |

## Proveniência e reprodução

- `metrics.json` liga cada medição ao ID, tema, caminho e SHA-256 do PNG original em `inventory.json` (P1) ou
  `inventory.pass2.json` (P2). Para o selo, o hash é do PNG original inventariado; `ref_crop_box` delimita o sub-recorte
  medido, em pixels relativos a esse PNG.
- `d2.provenance.json` guarda esses pares em `references`, por tema e classe medida, com `crop_box` para o selo. O primeiro
  par (maior classe, escuro primeiro quando ambos existem) também preenche `ref_sha256` e o primeiro ID de `refs`.
  `reference_fallback: true` identifica variante sem medição própria: cita a maior classe medida do mesmo ícone,
  sem atribuir ao tamanho ausente o ID ou as métricas de outro recorte.
- Para reproduzir sem tocar nos JSON compartilhados, rode `d2_compare.py --ref-dir "$ref" --out "$scratch/d2"` e
  `d2_fragments.py --ref-dir "$ref" --metrics "$scratch/d2/metrics.json" --out "$scratch/fragments"` com `/usr/bin/python3 -B`.
  O comparador retorna 2 se `--only` contiver um nome desconhecido, e 1 se não houver nenhuma medição bem-sucedida
  (zero linhas ou só erros). Nesses últimos casos, preserva `metrics.json` e `summary.md` para diagnóstico.

## Limitações / honestidade

- Paridade **não** declarada. Ainda fracos: `file-url`/`file-web` (globo genérico de propósito: a referência é o logo do
  navegador, marca omitida → SSIM ~0,55 a 256), `file-config` (engrenagem 3D aproximada, ~0,72), `archive` (zíper e cores
  do pente, ~0,69), `file-ps1` (~0,70), todos os `@48` (arte 256 reduzida), `@16` de `pdf`/`font`/`file-config`/`bat`
  (linhas de 1 px e meio pixel de erro derrubam o SSIM).
- `js`: o recorte de 256 px é uma miniatura de 32 px de um glifo antigo (rolo de script amarelo) — a VM não carregou arte
  grande, não há referência utilizável para 256/96; **não desenhado** (usa a folha genérica `code`). `epub`/`apk`/`ico`:
  a VM mostra a folha genérica (coberto). `lnk-exe`/`lnk-folder`: não desenhados (selo sobre exe/pasta).
- Referências `list96` (pass2) são recortadas pela borda do retângulo da lista (folha cortada, zip sem tab inteiro,
  `img-a/b.png` são miniaturas de gradiente): **não** usadas em métricas de 96 px; não há `@96`.
- Sobreposição de nuvem/cadeado: UNCAPTURED. Selecionado (fundo de destaque) e 200 %/300 %: não medidos.
- `file-hidden`, `video`, `database`, `code`, `csv`… reutilizam formas de `text-document`/`audio`/`file-dll`/folha genérica.
  Mesmo quando o SVG é idêntico, cada linha relata a medição feita contra a sua própria captura.
