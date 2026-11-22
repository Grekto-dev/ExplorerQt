# Ícones clean room F1 (pastas e pastas especiais): relatório de medição (agente d1)

Gerado por `tools/icons/drivers/d1_report.py` a partir de `/home/pedro/win11-explorer-qt/.state/p7/out/d1/results.json` (driver `tools/icons/drivers/d1_compare.py`, que usa `tools/icons/compare.py`). As capturas e as folhas lado a lado (`out/d1/sheets/*.png`) ficam fora do Git; aqui só números. 188 comparações (ícone × tamanho × tema/escala).

## Método

- SVG escritos à mão por `tools/icons/drivers/d1_draw.py` (primitivas, arcos, cúbicas e gradientes lineares/radiais com coordenadas digitadas; nenhuma conversão pixel→caminho). A pasta usa um único grupo base (caixa de 224×176 unidades em `translate(16 40)` de um viewBox 256): costas (aba + borda 4 px), sombra sob a aba, painel frontal com gradiente linear, faixa de brilho de 4 px e faixa inferior de 4 px. As pastas especiais reaproveitam exatamente o contorno do painel frontal e trocam só cores + emblema.
- Cores por amostragem do recorte 256 px (escuro 300 %): planos de gradiente ajustados por mínimos quadrados (rms < 1 nível na pasta amarela), pixels isolados (aba, borda, sombra, faixas), em `tools/icons/drivers/d1_styles.json` (gerado por `d1_styles.py` + sobrescritas manuais `d1_styles_hand.json` para Documentos e Músicas, cujos gradientes não são planos). Claro e escuro são idênticos pixel a pixel (medido), por isso não há `*.dark.svg`; a pasta oculta é a mesma arte a 50 % de opacidade (alfa 0,50 resolvido pixel a pixel entre capturas clara e escura).
- Geometria da aba/degrau: pontos de borda medidos nas linhas do recorte 256 e curvas ajustadas por busca de pequenos parâmetros (erro máximo ≈ 1,3 px na aba e 0,7 px no degrau, em unidades de 224×176).
- Variantes: `@16` (pasta 15×13 com borda inferior de 1 px; Documentos/Downloads/Imagens/Músicas/Vídeos/Área de Trabalho são **só o emblema** a 16 px, como o Windows mostra na lista) e `@32` (barras de 1 px) para a família da pasta; bibliotecas têm `@48` redesenhado em unidades de pixel (leva 3). Não há `@24` (o Explorer não oferece 24 px).
- Métricas: `compare.py` alinha pelas caixas de tinta (esconde erro de tamanho/posição; por isso a tabela de tamanho nativo abaixo), SSIM em luma (janela 7×7), IoU das máscaras, MAE por canal, ΔE76 do núcleo da tinta. Não há limiar de aceitação: servem para comparar variantes e acompanhar a evolução, e **nada aqui declara paridade com o Windows**.

### Escuro, 100 %

Each cell: SSIM / IoU / MAE (0-255) / dE76 of the ink core. `-` = no usable reference crop.

| icon | small (16 px) | content (32 px) | medium (48 px) | large (96 px) | xl (256 px) |
|---|---|---|---|---|---|
| `folder` | 0.989 / 1.000 / 2.3 / 0.7 | 0.947 / 0.998 / 3.0 / 2.4 | 0.932 / 0.993 / 3.6 / 0.3 | 0.963 / 0.997 / 2.7 / 0.4 | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-empty` | 0.989 / 1.000 / 2.3 / 0.7 | 0.947 / 0.998 / 3.0 / 2.4 | 0.932 / 0.993 / 3.6 / 0.3 | 0.963 / 0.997 / 2.7 / 0.4 | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-with-items` | 0.989 / 1.000 / 2.3 / 0.7 | 0.947 / 0.998 / 3.0 / 2.4 | 0.932 / 0.993 / 3.6 / 0.3 | 0.963 / 0.997 / 2.7 / 0.4 | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-hidden` | 0.991 / 1.000 / 1.2 / 0.4 | 0.962 / 1.000 / 1.5 / 1.4 | 0.947 / 0.993 / 1.8 / 0.1 | 0.986 / 0.998 / 1.1 / 0.2 | 0.994 / 0.999 / 0.5 / 0.3 |
| `folder-zip` | 0.966 / 0.995 / 5.1 / 1.1 | 0.865 / 0.942 / 10.7 / 2.6 | 0.712 / 0.959 / 13.5 / 1.5 | 0.899 / 0.979 / 7.5 / 0.9 | - |
| `desktop` | 0.969 / 1.000 / 4.3 / 0.7 | - | 0.914 / 0.978 / 3.8 / 1.1 | 0.967 / 0.996 / 2.8 / 0.6 | - |
| `downloads` | 0.938 / 0.972 / 4.4 / 1.4 | - | 0.871 / 0.980 / 7.3 / 1.1 | 0.971 / 0.998 / 3.8 / 0.7 | - |
| `documents` | 0.975 / 1.000 / 5.5 / 2.3 | - | 0.878 / 0.981 / 7.9 / 7.6 | 0.958 / 0.998 / 4.3 / 1.7 | - |
| `pictures` | 0.943 / 1.000 / 7.9 / 1.9 | - | 0.903 / 0.978 / 5.9 / 1.2 | 0.949 / 0.996 / 3.7 / 1.2 | - |
| `music` | 0.929 / 0.957 / 8.3 / 0.9 | - | 0.898 / 0.980 / 7.2 / 3.8 | 0.959 / 0.992 / 5.7 / 3.7 | - |
| `videos` | 0.976 / 1.000 / 5.4 / 1.0 | - | 0.878 / 0.978 / 7.2 / 1.5 | 0.948 / 0.996 / 4.8 / 0.8 | - |
| `favorites` | 0.989 / 1.000 / 2.3 / 0.7 | - | 0.914 / 0.978 / 4.5 / 1.2 | 0.957 / 0.997 / 3.3 / 0.6 | - |
| `folder-contacts` | 0.989 / 1.000 / 2.3 / 0.7 | - | 0.914 / 0.978 / 5.4 / 1.3 | 0.945 / 0.997 / 3.9 / 0.8 | - |
| `folder-saved-games` | 0.989 / 1.000 / 2.3 / 0.7 | - | 0.865 / 0.978 / 5.6 / 1.5 | 0.947 / 0.997 / 3.9 / 0.8 | - |
| `folder-links` | 0.989 / 1.000 / 2.3 / 0.7 | - | 0.846 / 0.978 / 6.9 / 1.3 | 0.921 / 0.997 / 5.1 / 0.8 | - |
| `folder-searches` | 0.988 / 1.000 / 2.3 / 0.7 | - | 0.883 / 0.978 / 5.7 / 1.3 | 0.932 / 0.997 / 4.2 / 0.8 | - |
| `library-documents` | 0.829 / 0.925 / 13.6 / 10.4 | - | 0.955 / 0.996 / 5.4 / 1.1 | 0.946 / 0.983 / 5.3 / 2.4 | 0.935 / 0.990 / 5.5 / 3.1 |
| `library-pictures` | 0.913 / 0.977 / 10.4 / 1.6 | - | 0.870 / 0.993 / 7.0 / 1.9 | 0.902 / 0.996 / 6.6 / 1.7 | - |
| `library-music` | 0.766 / 0.888 / 16.2 / 1.0 | - | 0.922 / 0.970 / 7.0 / 1.8 | 0.798 / 0.991 / 11.5 / 1.8 | - |
| `library-videos` | 0.831 / 0.984 / 17.4 / 6.9 | - | 0.952 / 0.996 / 5.5 / 0.8 | 0.896 / 0.996 / 8.2 / 2.9 | - |

### Escuro, 300 % (recorte de 256 px físicos, a melhor referência de detalhe)

Each cell: SSIM / IoU / MAE (0-255) / dE76 of the ink core. `-` = no usable reference crop.

| icon | xl (256 px) |
|---|---|
| `folder` | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-empty` | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-with-items` | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-hidden` | 0.994 / 0.999 / 0.5 / 0.2 |
| `folder-zip` | 0.900 / 0.975 / 7.1 / 0.5 |
| `desktop` | 0.976 / 0.998 / 2.0 / 0.7 |
| `downloads` | 0.983 / 0.998 / 3.0 / 0.6 |
| `documents` | 0.951 / 0.998 / 3.8 / 1.0 |
| `pictures` | 0.962 / 0.998 / 2.6 / 1.5 |
| `music` | 0.978 / 0.998 / 4.7 / 3.7 |
| `videos` | 0.960 / 0.998 / 3.8 / 1.1 |
| `favorites` | 0.979 / 0.998 / 1.7 / 0.6 |
| `folder-contacts` | 0.972 / 0.998 / 1.9 / 0.9 |
| `folder-saved-games` | 0.969 / 0.998 / 2.2 / 1.0 |
| `folder-links` | 0.925 / 0.998 / 3.4 / 0.8 |
| `folder-searches` | 0.945 / 0.998 / 2.5 / 0.9 |
| `library-documents` | - |
| `library-pictures` | - |
| `library-music` | - |
| `library-videos` | - |

### Claro, 100 %

Each cell: SSIM / IoU / MAE (0-255) / dE76 of the ink core. `-` = no usable reference crop.

| icon | small (16 px) | medium (48 px) | xl (256 px) |
|---|---|---|---|
| `folder` | 0.985 / 1.000 / 2.2 / 1.5 | 0.916 / 0.993 / 3.0 / 3.7 | 0.991 / 0.998 / 1.0 / 0.5 |
| `folder-empty` | 0.985 / 1.000 / 2.2 / 1.5 | 0.916 / 0.993 / 3.0 / 3.7 | 0.991 / 0.998 / 1.0 / 0.5 |
| `folder-with-items` | 0.985 / 1.000 / 2.2 / 1.5 | 0.916 / 0.993 / 3.0 / 3.7 | 0.991 / 0.998 / 1.0 / 0.5 |
| `folder-hidden` | 0.986 / 1.000 / 1.2 / 0.8 | 0.929 / 0.992 / 1.6 / 2.2 | 0.995 / 0.998 / 0.5 / 0.3 |
| `folder-zip` | 0.949 / 0.956 / 5.0 / 6.1 | 0.605 / 0.906 / 15.2 / 8.1 | - |
| `desktop` | 0.969 / 1.000 / 4.3 / 1.0 | 0.842 / 0.982 / 6.3 / 0.8 | - |
| `downloads` | 0.952 / 0.972 / 4.3 / 1.2 | 0.812 / 0.956 / 9.2 / 1.3 | - |
| `documents` | 0.970 / 0.994 / 5.5 / 3.2 | 0.680 / 0.902 / 11.7 / 1.6 | - |
| `pictures` | 0.945 / 0.931 / 8.0 / 3.3 | 0.588 / 0.810 / 15.2 / 0.9 | - |
| `music` | 0.922 / 0.907 / 7.1 / 4.1 | 0.784 / 0.947 / 10.0 / 6.9 | - |
| `videos` | 0.977 / 0.995 / 5.7 / 2.3 | 0.715 / 0.969 / 11.0 / 2.7 | - |
| `favorites` | excl.* | excl.* | - |
| `folder-contacts` | excl.* | excl.* | - |
| `folder-saved-games` | excl.* | excl.* | - |
| `folder-links` | excl.* | excl.* | - |
| `folder-searches` | excl.* | excl.* | - |
| `library-documents` | - | - | - |
| `library-pictures` | - | - | - |
| `library-music` | - | - | - |
| `library-videos` | - | - | - |

### Claro, 200 %

Each cell: SSIM / IoU / MAE (0-255) / dE76 of the ink core. `-` = no usable reference crop.

| icon | small (16 px) | medium (48 px) | large (96 px) | xl (256 px) |
|---|---|---|---|---|
| `folder` | 0.916 / 0.998 / 3.2 / 6.4 | 0.952 / 0.997 / 2.4 / 1.5 | 0.975 / 0.998 / 1.8 / 0.6 | 0.991 / 0.998 / 1.0 / 0.5 |
| `folder-empty` | 0.916 / 0.998 / 3.2 / 6.4 | 0.952 / 0.997 / 2.4 / 1.5 | 0.975 / 0.998 / 1.8 / 0.6 | 0.991 / 0.998 / 1.0 / 0.5 |
| `folder-with-items` | 0.916 / 0.998 / 3.2 / 6.4 | 0.952 / 0.997 / 2.4 / 1.5 | 0.975 / 0.998 / 1.8 / 0.6 | 0.991 / 0.998 / 1.0 / 0.5 |
| `folder-hidden` | 0.936 / 0.996 / 1.6 / 3.4 | 0.984 / 0.998 / 1.0 / 1.2 | 0.983 / 0.997 / 0.9 / 0.9 | 0.995 / 0.998 / 0.5 / 0.3 |
| `folder-zip` | 0.583 / 0.885 / 15.8 / 7.0 | 0.885 / 0.971 / 6.1 / 1.1 | 0.914 / 0.969 / 5.5 / 0.9 | 0.912 / 0.967 / 5.1 / 0.3 |
| `desktop` | - | - | - | - |
| `downloads` | - | - | - | - |
| `documents` | - | - | - | - |
| `pictures` | - | - | - | - |
| `music` | - | - | - | - |
| `videos` | - | - | - | - |
| `favorites` | - | - | - | - |
| `folder-contacts` | - | - | - | - |
| `folder-saved-games` | - | - | - | - |
| `folder-links` | - | - | - | - |
| `folder-searches` | - | - | - | - |
| `library-documents` | - | - | - | - |
| `library-pictures` | - | - | - | - |
| `library-music` | - | - | - | - |
| `library-videos` | - | - | - | - |

### Antes → depois da leva 3 (SSIM, escuro; antes = relatório da leva 2)

| icon | Escuro 100 % 16 px | 32 px | 48 px | 96 px | 256 px (300 %) |
|---|---|---|---|---|---|
| `folder` | 0.989 → 0.989 | 0.947 → 0.947 | 0.932 → 0.932 | 0.963 → 0.963 | 0.990 → 0.990 |
| `folder-empty` | 0.989 → 0.989 | 0.947 → 0.947 | 0.932 → 0.932 | 0.963 → 0.963 | 0.990 → 0.990 |
| `folder-with-items` | 0.989 → 0.989 | 0.947 → 0.947 | 0.932 → 0.932 | 0.963 → 0.963 | 0.990 → 0.990 |
| `folder-hidden` | 0.991 → 0.991 | 0.962 → 0.962 | 0.947 → 0.947 | 0.986 → 0.986 | 0.994 → 0.994 |
| `folder-zip` | 0.613 → 0.966 | 0.826 → 0.865 | 0.693 → 0.712 | 0.863 → 0.899 | 0.857 → 0.900 |
| `desktop` | 0.894 → 0.969 | - → - | 0.914 → 0.914 | 0.967 → 0.967 | 0.976 → 0.976 |
| `downloads` | 0.734 → 0.938 | - → - | 0.871 → 0.871 | 0.971 → 0.971 | 0.983 → 0.983 |
| `documents` | 0.838 → 0.975 | - → - | 0.878 → 0.878 | 0.958 → 0.958 | 0.950 → 0.951 |
| `pictures` | 0.917 → 0.943 | - → - | 0.903 → 0.903 | 0.949 → 0.949 | 0.962 → 0.962 |
| `music` | 0.771 → 0.929 | - → - | 0.861 → 0.898 | 0.924 → 0.959 | 0.948 → 0.978 |
| `videos` | 0.910 → 0.976 | - → - | 0.878 → 0.878 | 0.948 → 0.948 | 0.960 → 0.960 |
| `favorites` | 0.989 → 0.989 | - → - | 0.914 → 0.914 | 0.957 → 0.957 | 0.979 → 0.979 |
| `folder-contacts` | 0.989 → 0.989 | - → - | 0.914 → 0.914 | 0.945 → 0.945 | 0.972 → 0.972 |
| `folder-saved-games` | 0.989 → 0.989 | - → - | 0.865 → 0.865 | 0.947 → 0.947 | 0.969 → 0.969 |
| `folder-links` | 0.989 → 0.989 | - → - | 0.846 → 0.846 | 0.921 → 0.921 | 0.925 → 0.925 |
| `folder-searches` | 0.988 → 0.988 | - → - | 0.883 → 0.883 | 0.932 → 0.932 | 0.945 → 0.945 |
| `library-documents` | 0.839 → 0.829 | - → - | 0.549 → 0.955 | 0.944 → 0.946 | - → - |
| `library-pictures` | 0.915 → 0.913 | - → - | 0.666 → 0.870 | 0.902 → 0.902 | - → - |
| `library-music` | 0.763 → 0.766 | - → - | 0.566 → 0.922 | 0.798 → 0.798 | - → - |
| `library-videos` | 0.833 → 0.831 | - → - | 0.618 → 0.952 | 0.896 → 0.896 | - → - |

### P2 — ícones de 16 px do painel de navegação (100 %, `P2-crops/F5/navpane__*__icone__normal-recolhido`)

SSIM / IoU / MAE / dE76 do núcleo. Os recortes escuros repetem os de 16 px da passada 1; os claros são novos.

| icon | escuro | claro |
|---|---|---|
| `home@16` | 0.943 / 0.902 / 10.3 / 4.7 | 0.858 / 0.901 / 10.3 / 3.6 |
| `desktop` | 0.921 / 1.000 / 5.6 / 1.6 | 0.931 / 0.979 / 6.0 / 1.3 |
| `downloads` | 0.938 / 0.972 / 4.4 / 1.4 | 0.952 / 0.972 / 4.3 / 1.2 |
| `documents` | 0.975 / 1.000 / 5.5 / 2.3 | 0.970 / 0.994 / 5.6 / 3.2 |
| `pictures` | 0.943 / 1.000 / 7.9 / 1.9 | 0.944 / 0.931 / 8.1 / 3.3 |
| `music` | 0.889 / 0.981 / 7.3 / 0.6 | 0.871 / 0.921 / 7.2 / 4.5 |
| `videos` | 0.976 / 1.000 / 5.4 / 1.0 | 0.977 / 0.995 / 5.7 / 2.4 |

### Native size check (ink box of the SVG rendered at the physical size vs the reference crop, dark/100)

| icon | 16 | 32 | 48 | 96 | 256 |
|---|---|---|---|---|---|
| `folder` | 15x13 vs 15x13 | 28x22 vs 28x22 | 42x34 vs 42x33 | 84x66 vs 84x67 | 224x176 vs 224x176 |
| `folder-empty` | 15x13 vs 15x13 | 28x22 vs 28x22 | 42x34 vs 42x33 | 84x66 vs 84x67 | 224x176 vs 224x176 |
| `folder-with-items` | 15x13 vs 15x13 | 28x22 vs 28x22 | 42x34 vs 42x33 | 84x66 vs 84x67 | 224x176 vs 224x176 |
| `folder-hidden` | 15x13 vs 15x13 | 28x22 vs 28x22 | 42x33 vs 42x33 | 84x66 vs 84x67 | 224x176 vs 224x176 |
| `folder-zip` | 15x14 vs 15x14 | 29x22 vs 29x22 | 43x34 vs 43x33 | 85x66 vs 86x67 | - |
| `desktop` | 15x12 vs 15x12 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `downloads` | 12x16 vs 12x16 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `documents` | 12x16 vs 12x16 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `pictures` | 14x14 vs 14x14 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `music` | 15x16 vs 15x16 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `videos` | 14x16 vs 14x16 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `favorites` | 15x13 vs 15x13 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `folder-contacts` | 15x13 vs 15x13 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `folder-saved-games` | 15x13 vs 15x13 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `folder-links` | 15x13 vs 15x13 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `folder-searches` | 15x13 vs 15x13 | - | 42x34 vs 42x33 | 84x66 vs 84x67 | - |
| `library-documents` | 14x14 vs 15x15 | - | 42x44 vs 42x44 | 84x81 vs 84x81 | 223x215 vs 224x215 |
| `library-pictures` | 14x13 vs 14x14 | - | 42x41 vs 42x41 | 84x73 vs 84x72 | - |
| `library-music` | 14x14 vs 14x15 | - | 42x44 vs 42x44 | 84x81 vs 84x81 | - |
| `library-videos` | 14x14 vs 14x15 | - | 42x44 vs 42x44 | 84x81 vs 84x81 | - |

## Leitura (leva 3)

- **Zíper** (`folder-zip`): redesenhado com as medidas do recorte 300 % (trilho #966A11 em y 99–119, passo dos dentes 12,4, fileira superior em y 100–112 e inferior em y 106–118, sombra #70500D à direita de cada dente, cursor com janela/barra/furo, tampa direita que sai 3 px da pasta, ink de 227 px). 256 px: SSIM 0,857 → 0,900; 96 px: 0,863 → 0,899. A 16 px o Windows desenha só 3 linhas de pixels (dentes em xadrez dourado/branco, cursor de 3 px com furo): 0,613 → 0,966. A 32 px o passo é de 4 px (pares 99/AD e CC/85712F medidos pixel a pixel): 0,826 → 0,865 (o IoU caiu de 0,968 para 0,942 por 1 px de altura na tampa; sobra a aba da pasta @32, que é a base comum). A 48 px o Windows usa passo de 2 px (não os 2,3 do 256 escalado); uma variante `@48` com passo 10,67 piorou (0,674 contra 0,721 da arte principal escalada) e foi descartada: **o zíper a 48 px segue em 0,71**.
- **Bibliotecas a 48 px**: o Windows desenha uma placa mais fina (topo 38,4–41, frente 41–44, em px) sobre a qual o conteúdo se apoia, e um conteúdo maior (folha 30 × 41, azulejo 36 × 35, disco Ø 40, filme 34 × 41) que o 256 escalado. Novos `@48` em unidades de pixel medidas nos recortes: documentos 0,549 → 0,955, imagens 0,666 → 0,870, músicas 0,566 → 0,922, vídeos 0,618 → 0,952. A 96 e 256 px seguem as artes escaladas (0,80–0,95) e a 16 px usam a arte principal (variante `@16` de biblioteca **não feita**).
- **@16 dos emblemas** (agora com a grade de pixels medida): `downloads` 0,734 → 0,938 (IoU 0,69 → 0,97: haste de 2 px, V de 2 px, barra de 2 linhas), `documents` 0,838 → 0,975, `music` 0,771 → 0,929, `desktop` 0,894 → 0,969, `pictures` 0,917 → 0,943, `videos` 0,910 → 0,976.
- **`home@16` (Início)**: após trazer as pontas do telhado para os limites do viewBox sem ultrapassá-los, a comparação P2 pelo mesmo método deu SSIM 0,946 → 0,943 no escuro e 0,868 → 0,858 no claro. Em ambos os temas, a caixa de tinta a 16 px continua 16×15, igual à do recorte. A comparação raster não comprova a ausência de recorte; o teste geométrico verifica os vértices do telhado antes da rasterização.
- **Sombras suaves**: o perfil vertical sob as barras de Documentos e sob a cabeça da nota mostra escurecimento de ≈ 14–22 % logo abaixo do objeto, caindo em 7–12 px. Troquei as duas cópias por três cópias empilhadas (deslocamentos 3/7/11 e opacidade 0,07 na música; 2/4/6 e 0,05 nos documentos): opacidade acumulada decrescente com a distância, sem `filter`. Músicas a 256 px: 0,948 → 0,978 (parte do ganho vem da bandeira da nota, que era menor que a medida); documentos a 256 px ficou em 0,951 (sem ganho mensurável; ΔE 1,0). Não usei gradiente contínuo porque cada forma tem uma base diferente.
- **Linhas “Claro 100 %” das pastas com emblema marrom** (`favorites`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`): conferido. Nas capturas claras de 16 e 48 px esses cinco itens aparecem como **pasta amarela lisa e mais pálida, sem emblema** (a 16 px, mais clara que a escura), enquanto as capturas escuras (100 % e 300 %, vários tamanhos) mostram os emblemas. Os recortes novos do painel de navegação claro (P2) não contêm essas pastas, então não decidem; mas mostram `downloads/documents/pictures/music/videos/desktop` em claro com emblema e SSIM 0,87–0,98 (tabela P2 abaixo), ou seja, o claro não perde emblemas em geral. Conclusão: para esses cinco itens o claro capturado é um estado de ícone ainda não carregado (marcador), não a arte final; **as linhas claras deles foram excluídas (`excl.*`)** e o desenho segue as capturas escuras. Isso é inferência, não medida: fica como UNMEASURED no claro.

## Leitura (leva 2, ainda válida)

- Pasta lisa (`folder`, `folder-empty`, `folder-with-items`, `folder-hidden`): SSIM ≈ 0,99 a 256 px, 0,96–0,99 a 96 px; ΔE do núcleo < 0,5. A 32 e 48 px, 0,93–0,95 (bordas de 1 px antialiasadas de outro jeito).
- Pastas com emblema amarelo/marrom: SSIM 0,92–0,98 a 256 px; ΔE ≈ 0,6–1,0.
- Coloridas (`desktop`, `downloads`, `documents`, `pictures`, `music`, `videos`): SSIM 0,95–0,98 a 256 px. A 48 px a referência de `documents` é mais clara que o desenho (ΔE do núcleo 7,6; SSIM 0,88): **sem explicação medida**.

## Não medido / aproximado (UNMEASURED)

- `folder-open`: **UNCAPTURED**; mesma arte da pasta fechada. `shared-folder`: **UNCAPTURED**; pasta + crachá genérico, sem métrica.
- `home.svg` (Início escalável): aproximação com margem, sem referência medida nos tamanhos maiores. Só `home@16` foi medido no P2, no claro e no escuro a 100 %. `network` (Rede) **não é mais do d1**: ficou com o d3 (OWNERS em `merge_fragments.py`).
- `favorites` = pasta de usuário “Favoritos” com estrela (o d1 ficou com o nome); a estrela do “Acesso rápido” do painel não foi capturada.
- OneDrive (marca, `trademark_omitted`), Lixeira, Este Computador e unidades (d3): não desenhados aqui.
- Bibliotecas: `@16` não existe (SSIM 0,75–0,97 com a arte principal reduzida); 96/256 px escalados do 256 de Documentos / dos recortes de 96 px.
- Claro a 100 % só vale para `folder*`, `desktop`, `downloads`, `documents`, `pictures`, `music`, `videos`; 200 %: só pastas lisas e zíper; 300 % claro é UNCAPTURED.
- Estado selecionado/hover: a arte não muda (só o fundo da célula).
- Recortes XL a 100 % dos itens de home são miniaturas de 20–50 px: descartados; o recorte de 300 % serve de referência 256.

## Arquivos

`icons/clean/svg/*.svg` (d1), `icons/clean/fragments/d1.mapping.json` e `d1.provenance.json`, `tools/icons/drivers/d1_*.py` (`d1_baseline_leva2.json` guarda os números de antes), `tests/icons/test_clean_d1.py` (valida só os arquivos do d1, na branch ou na árvore mesclada). Nomes novos (`new:true`): `folder-hidden`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`, `library-documents`, `library-pictures`, `library-music`, `library-videos`.
