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

## Correção de cores 2026-11-23

Relato do usuário: «as imagens de pasta recriadas ficaram com as cores erradas» (imagem de referência: `.state/p8/user/1-folder-reference.png`, 401×347, pasta amarela sobre `#282828`, fora do Git; SHA-256 nas notas de proveniência). Todos os números abaixo foram amostrados dos pixels (mediana por região), não estimados.

### Causa

O SVG autorado já estava certo (ΔE76 ≤ 1,5 contra as capturas da VM em todas as regiões). Quem errava era o **tema gerado**: `icons/clean/palette.json` tinha quatro regras `product_paint` para a família amarela (adicionadas no gate de contraste da fase 7) que recoloriam a pasta nos **dois** esquemas: aba/lábio para marrons `#714A13…#795511` (`both`), frente do escuro para `#FFF0A1/#FFF2C9` (lavada) e a pasta oculta do claro para marrom. O `d1_compare.py` pontua o SVG autorado, não o tema gerado, então a fase 7 não viu isso (a revisão só notou o «âmbar fosco» `#765313` a 2,53:1 sobre `#191919`: era o marrom do produto, não a referência). Erro medido do tema gerado antes da correção: aba **ΔE 60**, frente 12–40.

### Referência medida (região = fração da caixa de tinta 224×176; mediana)

| região | imagem do usuário (344 px) | VM 256 px (escuro 100 %/300 %, claro 100 %/200 %: idênticos) | VM 48 px | VM 16 px |
|---|---|---|---|---|
| aba (`tab`) | `#FCBD1A` (plana) | `#FBBC19` | `#FBBC19` | `#F4B206` |
| sombra sob a aba | `#F8B819` | `#F3B51A` | – | – |
| frente, topo-esq. (`front_tl`) | `#FFE7A4` | `#FFE496` | `#FFE496` | `#F9CC55` |
| frente, topo-dir. | `#FFD970` | `#FFD86B` | `#FFD86B` | `#FFDB76` |
| frente, centro | `#FEDB75` | `#FFDA72` | `#FFDA72` | `#FFDC77` |
| frente, base-dir. (`front_br`) | `#FFC938` | `#FFCD43` | `#FFCD42` | `#FFCD44` |
| lábio inferior (`edge`) | **`#FCBD18`** (= cor da aba) | **`#E6A929`** | `#E6A828` | `#E4A623` |

Gradiente da frente: diagonal topo-esq. → base-dir., `#FFEAAA → #FFC834` (ajuste de plano, rms < 1 nível). Claro e escuro são idênticos pixel a pixel (3 corridas), logo não há `*.dark.svg`.

**Discordância entre referências:** só o lábio inferior difere (ΔE 13–22): a imagem do usuário o mostra âmbar vivo igual à aba; as capturas da VM (3 corridas, 5 tamanhos) mostram ouro escuro. A arte **escalável** (≥ 48 px) segue a imagem do usuário (pedido explícito); as variantes `@16`/`@32` mantêm o lábio da VM (única evidência nesses tamanhos). Lacuna: não sei se o Windows do usuário também desenha o lábio vivo a 16/32 px.

### O que mudou

- `d1_styles_hand.json`/`d1_styles.json`/`d1_draw.py`: lábio escalável `#FCBD18` (3 paradas iguais); `band_vm_*` guarda o ouro da VM para o `@32`; rampa de sombra da aba não linear só para a pasta amarela (`shade_ramp`: 0,06 @y28, 0,24 @y32, 0,45 @y35, 0,70 @y37, 1,0 @y39), lida da coluna da captura (reta 24→40 era escura demais; ΔE da sombra 3,9 → 0,9). Desenho à mão, coordenadas próprias, sem imagem embutida; formas inalteradas (IoU abaixo).
- `palette.json` (`product_paint`): removidas as quatro regras antigas da família amarela. Ficam **só** desvios declarados para o gate 3:1 (limiar mantido em 3,0):
  1. claro, todos os tamanhos: o lábio inferior escurece para `#986514/#956414/#926311` (a referência chega a 1,5–2,3:1 sobre os fundos claros);
  2. escuro, só arte escalável: o lábio vira `#B8801C` porque o painel de Opções é sempre claro (`#F7F7F7`) e recebe a arte escura; sem isso a pasta de 27 px fica a 1,58:1 (com `#C89022` ficou 2,62:1; `#B8801C` dá 3,19:1);
  3. pasta oculta: opacidade 0,75 (medido 0,50) e lábio `#5E4010` no claro (0,5 e 0,75 com lábio comum davam 2,5–2,9:1). Continua um desvio de produto, já presente antes.
- Pastas coloridas especiais (`desktop`, `downloads`, `documents`, `music`, `videos`, bibliotecas): regras `product_paint` **inalteradas**. Varredura (interpolação entre o original e a regra, gate real do Qt): sem as regras, o gate falha em `desktop`/`documents`/`downloads`/`videos` no escuro e `downloads`/`music`/bibliotecas no claro; com 75 % da regra só `desktop` e `videos` escuros ainda falham. A referência delas não passa 3:1 nesses fundos; deixar a recoloração completa foi o menor passo seguro. Seu erro de aba no tema gerado continua ΔE 17–23 no escuro (`desktop`, `downloads`, `documents`, `videos`): **lacuna aberta**, ver adiante.
- Proveniência: `d1.provenance.json` (via `d1_fragments.py`) registra `lip_reference` (SHA-256 da imagem do usuário, cor e a cor da VM que discorda) nas 12 pastas amarelas escaláveis; `merge_fragments.py` regenerou `provenance.json` (`--check` ok, `cleanroom_check --ref-dir ../../p7/ref --require-refs`: 284 SVG, 0 problemas).

### Erro de cor por região (tema gerado, ΔE76 contra a referência; antes (36a0bf7) → depois)

Alinhamento = caixa de tinta (prova cor e proporção, não posição no controle). `-` = sem amostra (região fina demais naquele tamanho). `edge` em claro (todos os tamanhos) e em escuro escalável é desvio declarado do gate 3:1 e não entra na tolerância; contra as capturas da VM a 96–256 px a coluna `edge` mede a discordância descrita acima.

### Pasta lisa (`folder`): ΔE76 por região, tema gerado antes → depois

| referência | px | arte | tab | tab_shadow | front_tl | front_tr | front_c | front_bl | front_br | edge |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| user picture | 344 | gerado dark | 60.8 → 0.9 | 52.8 → 2.0 | 11.9 → 4.7 | 26.1 → 2.0 | 25.0 → 1.4 | 26.7 → 0.9 | 40.2 → 4.0 | 57.4 → 31.4 |
| VM escuro | 16 | gerado dark | 57.8 → 0.6 | - | 36.5 → 3.4 | 16.1 → 1.1 | 23.1 → 0.7 | 24.3 → 1.0 | 34.8 → 1.1 | 8.7 → 0.6 |
| VM escuro | 32 | gerado dark | 60.6 → 0.3 | - | 17.7 → 1.5 | 27.7 → 0.5 | 26.5 → 0.5 | 25.9 → 0.8 | 37.3 → 1.7 | 45.1 → 0.6 |
| VM escuro | 48 | gerado dark | 60.5 → 0.0 | - | 17.7 → 1.2 | 28.1 → 0.2 | 26.3 → 0.0 | 25.7 → 0.2 | 37.0 → 0.8 | 36.6 → 13.5 |
| VM escuro | 96 | gerado dark | 60.5 → 0.6 | 53.1 → 1.6 | 17.7 → 1.2 | 27.7 → 0.2 | 26.3 → 0.0 | 25.9 → 0.3 | 37.2 → 1.5 | 26.6 → 2.5 |
| VM escuro | 256 | gerado dark | 60.5 → 0.6 | 50.6 → 0.5 | 17.7 → 1.4 | 28.1 → 0.0 | 26.3 → 0.0 | 25.9 → 0.0 | 36.9 → 1.1 | 45.4 → 19.2 |
| VM claro | 16 | gerado light | 57.9 → 0.4 | - | 36.2 → 3.8 | 1.1 → 1.1 | 0.7 → 0.7 | 0.3 → 0.3 | 1.1 → 1.1 | 32.9 → 32.9 |
| VM claro | 48 | gerado light | 60.4 → 0.6 | - | 1.2 → 1.2 | 0.2 → 0.2 | 0.0 → 0.0 | 0.2 → 0.2 | 0.8 → 0.8 | 21.5 → 18.0 |
| VM claro | 256 | gerado light | 60.4 → 0.6 | 50.5 → 0.7 | 1.4 → 1.4 | 0.0 → 0.0 | 0.0 → 0.0 | 0.0 → 0.0 | 1.1 → 1.1 | 33.4 → 32.5 |
| VM claro 200% | 32 | gerado light | 60.6 → 0.3 | - | 1.5 → 1.5 | 0.5 → 0.5 | 0.5 → 0.5 | 0.8 → 0.8 | 1.7 → 1.7 | 33.2 → 33.2 |
| VM claro 200% | 96 | gerado light | 60.5 → 0.6 | 53.1 → 1.6 | 1.2 → 1.2 | 0.2 → 0.2 | 0.0 → 0.0 | 0.3 → 0.3 | 1.5 → 1.5 | 22.3 → 22.1 |
| VM claro 200% | 192 | gerado light | 60.6 → 0.5 | 50.7 → 0.9 | 1.2 → 1.2 | 0.0 → 0.0 | 0.0 → 0.0 | 0.5 → 0.5 | 1.5 → 1.5 | 34.0 → 33.3 |
| VM claro 200% | 256 | gerado light | 60.5 → 0.4 | 50.8 → 0.5 | 1.4 → 1.4 | 0.0 → 0.0 | 0.0 → 0.0 | 0.0 → 0.0 | 1.1 → 1.1 | 33.4 → 32.5 |
| VM escuro 300% | 256 | gerado dark | 60.5 → 0.6 | 50.6 → 0.5 | 17.7 → 1.4 | 28.1 → 0.0 | 26.3 → 0.0 | 25.9 → 0.0 | 36.9 → 1.1 | 45.0 → 18.7 |
| VM escuro 300% | 256 | gerado dark | 60.5 → 0.6 | 50.6 → 0.5 | 17.7 → 1.4 | 28.1 → 0.0 | 26.3 → 0.0 | 25.9 → 0.0 | 36.9 → 1.1 | 45.0 → 18.7 |
| VM escuro 300% | 256 | gerado dark | 60.5 → 0.6 | 50.6 → 0.5 | 17.7 → 1.4 | 28.1 → 0.0 | 26.3 → 0.0 | 25.9 → 0.0 | 36.9 → 1.1 | 45.0 → 18.7 |

### Todas as variantes: pior ΔE76 por região sobre todos os tamanhos de referência, gerado antes → depois

| ícone | tema | tab | tab_shadow | front_tl | front_tr | front_c | front_bl | front_br | edge |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `folder` | dark | 60.8 → 0.9 | 53.1 → 2.0 | 36.5 → 4.7 | 28.1 → 2.0 | 26.5 → 1.4 | 26.7 → 1.0 | 40.2 → 4.0 | 57.4 → 31.4 |
| `folder` | light | 60.6 → 0.6 | 53.1 → 1.6 | 36.2 → 3.8 | 1.1 → 1.1 | 0.7 → 0.7 | 0.8 → 0.8 | 1.7 → 1.7 | 34.0 → 33.3 |
| `folder-empty` | dark | 60.8 → 0.9 | 53.1 → 2.0 | 36.5 → 4.7 | 28.1 → 2.0 | 26.5 → 1.4 | 26.7 → 1.0 | 40.2 → 4.0 | 57.4 → 31.4 |
| `folder-empty` | light | 60.6 → 0.6 | 53.1 → 1.6 | 36.2 → 3.8 | 1.1 → 1.1 | 0.7 → 0.7 | 0.8 → 0.8 | 1.7 → 1.7 | 34.0 → 33.3 |
| `folder-open` | dark | 60.8 → 0.9 | 53.1 → 2.0 | 36.5 → 4.7 | 28.1 → 2.0 | 26.5 → 1.4 | 26.7 → 1.0 | 40.2 → 4.0 | 57.4 → 31.4 |
| `folder-open` | light | 60.6 → 0.6 | 53.1 → 1.6 | 36.2 → 3.8 | 1.1 → 1.1 | 0.7 → 0.7 | 0.8 → 0.8 | 1.7 → 1.7 | 34.0 → 33.3 |
| `folder-with-items` | dark | 60.6 → 0.6 | 53.1 → 1.6 | 36.5 → 3.4 | 28.1 → 1.1 | 26.5 → 0.7 | 25.9 → 1.0 | 37.3 → 1.7 | 45.4 → 19.2 |
| `folder-with-items` | light | 60.6 → 0.6 | 53.1 → 1.6 | 36.2 → 3.8 | 1.1 → 1.1 | 0.7 → 0.7 | 0.8 → 0.8 | 1.7 → 1.7 | 34.0 → 33.3 |
| `folder-hidden` | dark | 28.4 → 24.3 | 20.7 → 24.0 | 24.2 → 25.0 | 26.4 → 23.0 | 25.8 → 22.9 | 25.7 → 22.8 | 29.2 → 24.2 | 15.3 → 21.4 |
| `folder-hidden` | light | 40.6 → 22.5 | 34.7 → 22.1 | 43.2 → 19.7 | 39.8 → 15.2 | 40.7 → 14.3 | 40.4 → 14.2 | 38.1 → 18.0 | 34.1 → 40.0 |
| `folder-zip` | dark | 61.0 → 0.6 | 53.1 → 1.6 | 17.5 → 1.2 | 28.1 → 0.9 | 31.6 → 20.0 | 34.5 → 16.9 | 36.9 → 1.0 | 45.0 → 21.1 |
| `folder-zip` | light | 60.6 → 0.5 | 53.1 → 1.6 | 0.8 → 1.0 | 0.5 → 0.5 | 22.7 → 22.7 | 37.2 → 37.2 | 2.2 → 2.2 | 74.0 → 74.0 |
| `favorites` | dark | 33.7 → 0.6 | 22.4 → 3.0 | 22.4 → 3.4 | 28.1 → 1.1 | 23.1 → 0.7 | 25.9 → 1.0 | 37.2 → 1.5 | 45.4 → 20.6 |
| `folder-contacts` | dark | 33.7 → 0.6 | 22.4 → 3.0 | 22.4 → 3.4 | 28.1 → 1.1 | 26.7 → 15.7 | 25.9 → 1.0 | 37.2 → 1.5 | 45.8 → 20.6 |
| `folder-saved-games` | dark | 33.7 → 0.6 | 22.4 → 3.0 | 22.4 → 3.4 | 28.1 → 1.1 | 23.1 → 0.7 | 25.9 → 1.0 | 37.2 → 1.5 | 45.8 → 20.6 |
| `folder-links` | dark | 33.7 → 0.6 | 22.4 → 3.0 | 22.4 → 3.4 | 28.1 → 1.1 | 23.1 → 24.2 | 25.9 → 1.0 | 37.2 → 1.5 | 45.8 → 20.6 |
| `folder-searches` | dark | 33.5 → 0.6 | 22.4 → 3.0 | 22.4 → 3.4 | 28.1 → 1.1 | 26.3 → 0.8 | 25.9 → 1.0 | 36.9 → 1.1 | 45.6 → 21.1 |
| `shared-folder` | dark | 33.5 → 0.9 | 22.4 → 3.5 | - | - | - | - | - | - |
| `shared-folder` | light | 60.8 → 0.6 | 52.1 → 2.4 | - | - | - | - | - | - |
| `desktop` | dark | 21.2 → 21.2 | 19.3 → 19.3 | 5.9 → 5.9 | 15.1 → 15.1 | 14.1 → 14.1 | 15.1 → 15.1 | 27.9 → 27.9 | 27.7 → 27.7 |
| `desktop` | light | 0.6 → 0.6 | - | 0.7 → 0.7 | 1.8 → 1.8 | 0.5 → 0.5 | 0.7 → 0.7 | 0.8 → 0.8 | 18.2 → 18.2 |
| `downloads` | dark | 17.0 → 17.0 | 24.7 → 24.7 | 1.1 → 1.1 | 0.9 → 0.9 | 3.7 → 3.7 | 1.2 → 1.2 | 1.9 → 1.9 | 35.9 → 35.9 |
| `downloads` | light | 0.1 → 0.1 | - | 29.9 → 29.9 | 22.7 → 22.7 | 21.9 → 21.9 | 23.9 → 23.9 | 17.9 → 17.9 | 8.6 → 8.6 |
| `documents` | dark | 22.8 → 22.8 | 24.1 → 24.1 | 1.5 → 1.5 | 3.5 → 3.5 | 3.2 → 3.2 | 2.7 → 2.7 | 1.4 → 1.4 | 28.0 → 28.0 |
| `documents` | light | 0.6 → 0.6 | - | 1.0 → 1.0 | 3.1 → 3.1 | 3.2 → 3.2 | 2.4 → 2.4 | 0.6 → 0.6 | 17.9 → 17.9 |
| `pictures` | dark | 0.6 → 0.6 | 0.7 → 0.7 | 0.7 → 0.7 | 0.7 → 0.7 | 15.2 → 15.2 | 1.6 → 1.6 | 1.0 → 1.0 | 55.3 → 55.3 |
| `pictures` | light | 0.6 → 0.6 | - | 1.0 → 1.0 | 0.8 → 0.8 | 33.6 → 33.6 | 1.0 → 1.0 | 0.2 → 0.2 | 11.5 → 11.5 |
| `music` | dark | 1.2 → 1.2 | 2.0 → 2.0 | 2.2 → 2.2 | 2.5 → 2.5 | 10.8 → 10.8 | 3.7 → 3.7 | 1.5 → 1.5 | 17.0 → 17.0 |
| `music` | light | 1.0 → 1.0 | - | 3.1 → 3.1 | 1.6 → 1.6 | 9.3 → 9.3 | 3.2 → 3.2 | 1.5 → 1.5 | 20.5 → 20.5 |
| `videos` | dark | 22.9 → 22.9 | 23.1 → 23.1 | 32.9 → 32.9 | 35.9 → 35.9 | 7.1 → 7.1 | 46.4 → 46.4 | 51.0 → 51.0 | 38.0 → 38.0 |
| `videos` | light | 0.6 → 0.6 | - | 26.0 → 26.0 | 28.4 → 28.4 | 8.6 → 8.6 | 54.0 → 54.0 | 54.8 → 54.8 | 13.1 → 13.1 |

### Gate 3:1 (Qt, menor razão sobre todos os fundos), antes → depois

| ícone | tema | 16 px | 32 px | 48 px | pior fundo (depois, 48 px) |
|---|---|---:|---:|---:|---|
| `folder` | dark | 6.96 → 5.48 | 7.03 → 5.53 | 3.42 → 4.17 | page selected (focus) #505050 |
| `folder` | light | 5.20 → 3.71 | 3.71 → 3.71 | 3.71 → 3.54 | page selected (blur) #d9d9d9 |
| `folder-empty` | dark | 6.96 → 5.48 | 7.03 → 5.53 | 3.42 → 4.17 | page selected (focus) #505050 |
| `folder-empty` | light | 5.20 → 3.71 | 3.71 → 3.71 | 3.71 → 3.54 | page selected (blur) #d9d9d9 |
| `folder-open` | dark | 6.96 → 5.48 | 7.03 → 5.53 | 3.42 → 4.17 | page selected (focus) #505050 |
| `folder-open` | light | 5.20 → 3.71 | 3.71 → 3.71 | 3.71 → 3.54 | page selected (blur) #d9d9d9 |
| `folder-with-items` | dark | 6.96 → 5.48 | 7.03 → 5.53 | 3.42 → 4.17 | page selected (focus) #505050 |
| `folder-with-items` | light | 5.20 → 3.71 | 3.71 → 3.71 | 3.71 → 3.54 | page selected (blur) #d9d9d9 |
| `folder-hidden` | dark | 4.73 → 3.84 | 4.78 → 3.88 | 3.15 → 3.04 | page selected (focus) #505050 |
| `folder-hidden` | light | 3.24 → 3.88 | 3.19 → 3.88 | 3.19 → 3.88 | page selected (blur) #d9d9d9 |
| `folder-zip` | dark | 6.96 → 5.48 | 7.02 → 5.52 | 5.17 → 5.17 | page selected (focus) #505050 |
| `folder-zip` | light | 5.20 → 3.71 | 3.71 → 3.71 | 3.71 → 3.54 | page selected (blur) #d9d9d9 |
| `favorites` | dark | 6.96 → 5.48 | 3.51 → 3.66 | 4.33 → 4.17 | page selected (focus) #505050 |
| `favorites` | light | 5.20 → 3.71 | 3.71 → 3.54 | 3.71 → 3.54 | page selected (blur) #d9d9d9 |
| `folder-contacts` | dark | 6.96 → 5.48 | 3.64 → 3.66 | 4.33 → 4.17 | page selected (focus) #505050 |
| `folder-contacts` | light | 5.20 → 3.71 | 5.10 → 3.54 | 5.10 → 3.54 | page selected (blur) #d9d9d9 |
| `folder-saved-games` | dark | 6.96 → 5.48 | 3.64 → 3.66 | 4.33 → 4.17 | page selected (focus) #505050 |
| `folder-saved-games` | light | 5.20 → 3.71 | 5.10 → 3.54 | 5.10 → 3.54 | page selected (blur) #d9d9d9 |
| `folder-links` | dark | 6.96 → 5.48 | 3.71 → 3.66 | 4.33 → 4.17 | page selected (focus) #505050 |
| `folder-links` | light | 5.20 → 3.71 | 5.10 → 3.54 | 5.10 → 3.54 | page selected (blur) #d9d9d9 |
| `folder-searches` | dark | 6.96 → 5.48 | 3.53 → 3.66 | 4.33 → 4.17 | page selected (focus) #505050 |
| `folder-searches` | light | 5.20 → 3.71 | 5.10 → 3.54 | 5.10 → 3.54 | page selected (blur) #d9d9d9 |
| `shared-folder` | dark | 7.03 → 5.74 | 4.34 → 4.34 | 6.23 → 4.83 | page selected (focus) #505050 |
| `shared-folder` | light | 5.20 → 3.71 | 3.78 → 3.54 | 3.77 → 3.54 | page selected (blur) #d9d9d9 |
| `desktop` | dark | 5.59 → 5.59 | 3.38 → 3.38 | 3.50 → 3.50 | page selected (focus) #505050 |
| `desktop` | light | 7.46 → 7.46 | 7.35 → 7.35 | 7.35 → 7.35 | page selected (blur) #d9d9d9 |
| `downloads` | dark | 4.06 → 4.06 | 3.98 → 3.98 | 3.90 → 3.90 | page selected (focus) #505050 |
| `downloads` | light | 4.70 → 4.70 | 5.86 → 5.86 | 5.86 → 5.86 | page selected (blur) #d9d9d9 |
| `documents` | dark | 8.06 → 8.06 | 4.95 → 4.95 | 4.06 → 4.06 | page selected (focus) #505050 |
| `documents` | light | 3.83 → 3.83 | 8.12 → 8.12 | 8.12 → 8.12 | page selected (blur) #d9d9d9 |
| `pictures` | dark | 7.62 → 7.62 | 6.48 → 6.48 | 6.50 → 6.50 | page selected (focus) #505050 |
| `pictures` | light | 6.61 → 6.61 | 6.16 → 6.16 | 6.16 → 6.16 | page selected (blur) #d9d9d9 |
| `music` | dark | 7.72 → 7.72 | 4.42 → 4.42 | 4.67 → 4.67 | page selected (focus) #505050 |
| `music` | light | 4.58 → 4.58 | 7.22 → 7.22 | 7.22 → 7.22 | page selected (blur) #d9d9d9 |
| `videos` | dark | 4.11 → 4.11 | 3.33 → 3.33 | 3.33 → 3.33 | page selected (focus) #505050 |
| `videos` | light | 7.11 → 7.11 | 8.66 → 8.66 | 8.59 → 8.59 | page selected (blur) #d9d9d9 |


Leitura: o erro da aba cai de ~60 para ≤ 0,9 e o da frente de 12–40 para ≤ 4,7 (pior caso: `front_tl` contra a imagem do usuário, `#FFE599` contra `#FFE7A4`). `folder-hidden` continua ≈ 22–25 contra a referência porque o produto usa 0,75 de opacidade e a captura mede 0,50 (a cor-base bate com a pasta lisa a 0,75 em ΔE ≤ 4, ver teste). Nos emblemas (`front_c/bl/br` de `folder-zip`, `favorites`, `folder-links`, `desktop`, `pictures`, `videos`…) a coluna mede a forma do emblema, não cor da pasta; o teste só compara aba, sombra e cantos superiores nessas.

### Forma (IoU das máscaras de tinta, caixa de tinta alinhada) e ΔE médio do núcleo

| referência | px | IoU | ΔE médio do núcleo, antes → depois |
|---|---:|---:|---|
| imagem do usuário | 344 | 0,985 | 29,5 → 3,3 |
| VM escuro 100 % | 16 | 1,000 | 28,1 → 1,5 |
| VM escuro 100 % | 32 | 0,997 | 30,3 → 2,4 |
| VM escuro 100 % | 48 | 0,965 | 29,2 → 1,9 |
| VM escuro 100 % | 96 | 0,998 | 29,6 → 1,4 |
| VM escuro 100 % | 256 | 0,999 | 30,1 → 1,0 |
| VM claro 100 % | 16 | 1,000 | 11,9 → 2,6 |
| VM claro 100 % | 48 | 0,967 | 5,6 → 2,0 |
| VM claro 100 % | 256 | 0,999 | 7,3 → 1,2 |

Caixas de tinta nativas: 15×13, 28×22, 42×34 (ref. 42×33), 84×66 (ref. 84×67), 224×176; na imagem do usuário 302×238 contra 301×235 (proporção 1,269 contra 1,281). O IoU de 48 px cai por 1 px de altura (já conhecido) e a forma não mudou nesta correção.

### Gate 3:1: a referência também falha onde o produto desvia

Gate de produto (`tst_cleanapp`, menor razão entre todos os fundos da lista/seleção/hover, 16/32/48 px, antes → depois). **Referência** pontuada pelo mesmo critério (port Python do `RasterContrast`, `d1_color_audit.py`; alfa e cor da referência resolvidos de captura escura × clara):

```
ref 16 dark page #191919=13.85 | selected (focus) #505050=6.35 | selected (blur) #3A3A3A=8.96 | nav selected (focus) #1D4E7A=6.83 | hover #2E3A48=9.11
ref 16 light page #FFFFFF=2.12 | selected (blur) #D9D9D9=1.52 | selected (focus) #CCE8FF=1.69 | hover #D9EEFF=1.79
32 pair shapes differ
ref 48 dark page #191919=14.29 | selected (focus) #505050=6.55 | selected (blur) #3A3A3A=9.24 | nav selected (focus) #1D4E7A=7.04 | hover #2E3A48=9.40
ref 48 light page #FFFFFF=2.09 | selected (blur) #D9D9D9=1.48 | selected (focus) #CCE8FF=1.64 | hover #D9EEFF=1.75
ref 256 dark page #191919=14.29 | selected (focus) #505050=6.55 | selected (blur) #3A3A3A=9.24 | nav selected (focus) #1D4E7A=7.04 | hover #2E3A48=9.40
ref 256 light page #FFFFFF=2.25 | selected (blur) #D9D9D9=1.60 | selected (focus) #CCE8FF=1.78 | hover #D9EEFF=1.89
tab #FBBC19 vs #191919 10.31 vs #FFFFFF 1.71 vs #D9D9D9 1.21
front-tl #FFE496 vs #191919 14.06 vs #FFFFFF 1.25 vs #D9D9D9 1.13
front-br #FFCD43 vs #191919 11.78 vs #FFFFFF 1.49 vs #D9D9D9 1.06
lip VM #E4A728 vs #191919 8.25 vs #FFFFFF 2.13 vs #D9D9D9 1.51
lip user #FCBD18 vs #191919 10.41 vs #FFFFFF 1.69 vs #D9D9D9 1.20
old tab #714A13 vs #191919 2.25 vs #FFFFFF 7.80 vs #D9D9D9 5.53
old body #765313 vs #191919 2.53 vs #FFFFFF 6.96 vs #D9D9D9 4.93
```

- Escuro: a **referência passa com folga** (6,3–14,3:1; fundo da lista `#191919`: aba `#FBBC19` 10,3:1). O «2,53:1» registrado na fase 7 era o corpo marrom `#765313` do produto (2,25–2,53:1), não a referência; ele deixa de existir. Antes: pasta escura 16/32/48 px mín. 6,96 / 7,03 / 3,42; depois 5,48 / 5,53 / 4,17 (fundo pior `#505050`).
- Claro: a referência chega a **1,5–2,3:1** (aba 1,71:1 sobre branco, lábio da VM 2,13:1): falha 3:1 e portanto o lábio escurecido é um desvio de produto. Pasta clara 16/32/48 px mín. 5,20 / 3,71 / 3,71 → 3,71 / 3,71 / 3,54.
- Opções (27 px, painel `#F7F7F7`): pasta clara 4,88 → 4,66; escura 6,72 → 3,19.

### Teste RED/GREEN (rodada de 2026-11-23; os limites de lábio escuro, opacidade 0,75 única e “teto de aba” foram substituídos pela correção de 2026-11-24 abaixo)

`tests/icons/test_clean_d1_colors.py` (`clean-d1-colors` no CTest) compara as cores do tema **gerado** com `tools/icons/drivers/d1_color_reference.json` (123 linhas de números medidos, cada uma ligada ao SHA-256 do recorte; com as capturas presentes ele também remede e confere o JSON). Tolerâncias (ΔE76; pior caso observado entre colchetes): aba ≤ 2,5 [1,2]; sombra ≤ 4,0 (≥ 96 px) [3,0]; frente ≤ 5,0 [4,7]; lábio ≤ 3,0 [0,6 na VM 16/32, 0,4 na imagem do usuário]; no claro e no escuro escalável o lábio só precisa chegar a 3:1 e o resto igualar a arte autorada (ΔE ≤ 1); oculta = pasta lisa a 0,75 (≤ 4); pastas especiais: aba da arte autorada ≤ 2,5 e teto do erro de aba do produto (não pode piorar). Um teste mutante reconstrói o tema com as regras de `36a0bf7` (`tests/icons/fixtures/d1_folder_product_paint_36a0bf7.json`) e exige ΔE > 20 na aba.

- RED (árvore de `36a0bf7` + teste, execução real): 6 falhas em 12 (`plain_folders…`, `yellow_folders_with_an_emblem…`, `scalable_edge…`, `light_scheme_only_darkens…`, `dark_scheme_lip…`, `hidden_folder…`), p. ex. aba `#744D16` contra `#FCBC19` (ΔE 60,6) e lábio ΔE 57,4.
- GREEN (esta árvore): 12 testes OK; CTest `clean|icons` 30/30 (inclui `clean-app`, `clean-dpr`, `explorer-*-clean*`, `nav-ui-clean*`); `cleanroom_check --ref-dir ../../p7/ref --require-refs` 284 SVG / 0 problemas; `build_clean_theme --check` determinístico (1172 arquivos); `merge_fragments --check` e `inventory_targets --check` ok.

## Correção 2026-11-24: o QtSvg ignora `clip-path` (pastas marrons no app real)

### Causa

`folder*.svg` desenhava o lábio inferior como o contorno inteiro do painel frontal + `clip-path` de uma faixa; o QtSvg 6.8.3 (renderizador do app, via `QIcon` → `QSvgIconEngine`) **ignora `clip-path`** e pintou o painel todo com a cor do lábio (`#986514` claro, `#B8801C` escuro: ponto qualquer do tema gerado `(152,101,20)`). O rsvg respeita o `clip-path`, por isso `clean-d1-colors` passava. Só a captura do app real mostrava o erro.

### O que mudou

- **Geometria explícita** em vez de `clip-path`: `d1_draw.py` (`front_shifted`, `front_band`, `rrect_cut`, `F16_SHIFT1`, `F16_BAND`; o gradiente do painel desloca junto com ele) e nos SVG de todas as pastas e bibliotecas @48; `addressbar-network` (`d7_build_svgs.py`: arcos abertos), `restore` (caminho aberto), `drive`, `drive-system`, `optical-drive`, `network` (clips que não mudavam pixel foram só removidos). Equivalência conferida contra os SVG anteriores renderizados pelo rsvg (diferença máxima de 7–11 em 765 por canal somado, 0 pixels > 30), `cleanroom_check` e `merge_fragments --check` ok.
- **Verificador estático** em `tools/icons/cleanroom_check.py`: rejeita `clipPath`, `clip-path`, `clip-rule`, `filter`, `pattern`, `marker`, `symbol`, `switch`, `mix-blend-mode`, `paint-order`, `vector-effect`, `fr` com a mensagem “not supported by QtSvg”. `<mask>` **continua permitido**: três glifos (`open-with`, `extract-all`, `set-as-wallpaper`) o usam e o teste de paridade QtSvg × rsvg (`clean-d1-qt`) mostra que o QtSvg 6.8.3 o desenha igual (diferença < 1,2 % dos pixels). Os SVG de varredura: 46 arquivos tinham `clip-path`, 6 tinham `mask`; nenhum usa `filter`, `<style>`, `gradientTransform`, `<use>`, `<pattern>`, `spreadMethod` etc.
- **Lábio de 1 px nas variantes @32 e @48** (`d1_draw.yellow_variants`, derivadas, não medidas): o lábio de 4 unidades da arte escalável vira uma linha subpixel a 48 px e o gate do claro precisa de uma linha inteira; `@48` das pastas amarelas é novo (tabela `d1.mapping.json` tamanhos 16/32/48).
- **Pastas coloridas** (`desktop`, `downloads`, `documents`, `videos`, `music`, `pictures`): no **escuro o tema gerado é a arte autorada** (removidas as regras `product_paint` de `desktop`, `documents`, `videos`, `downloads` escuro: a referência passa 3:1 com 4,1–8,1:1 nas superfícies do escuro). No claro ficam só `downloads` (×0,75) e `music` (×0,85), exigidos pelo gate (`downloads` 16 px 2,03:1 → 3,40:1; `music` 16 px 2,54 → 3,31). A faixa da barra de tarefas de `desktop` deixou de cobrir o lábio (lábio contra o recorte de 256 px: ΔE 25,6 → ≤ 1; aba ≤ 1,2; frente ≤ 3,7).
- **Pasta de Opções de Pasta**: o painel é sempre claro (`#F7F7F7`); `explorerfolderoptions.cpp::groupGlyph` pede a arte do **esquema claro** (`ExplorerIcons::resourcePath(name, false, 27)`); com isso o lábio escuro volta a `#FCBD18` (autorado, igual à imagem do usuário) e a regra `dark: #FCBD18 → #B8801C` foi removida. O teste C++ (`folderOptionsIllustrationsAreReadableOnTheRealLightPane`) agora confere o pixel contra o arquivo do tema claro e a razão ≥ 3:1.
- **Pasta oculta**: a regra de opacidade passou a ter escopo por esquema (`opacity_scheme`, `build_clean_theme.py`): **0,75 no claro** (0,50 chega a 2,2:1 mesmo com o lábio ×0,40; 0,75 dá 3,47) e **0,60 no escuro** (medido: 0,50 dá 2,86:1 < 3:1; 0,55 dá 3,11; 0,60 dá 3,39; 0,75 não é necessário). Lábio oculto do claro (×0,40) continua desvio do gate. `folder-hidden` não é usado por nenhum ponto do app (`grep` em `pcmanfm/`): vale só para quem pedir o nome.

### Teste

`tests/icons/test_clean_d1_qt.py` (`clean-d1-qt` no CTest do build duplo; auxiliar `tools/icons/drivers/qt_svg_raster.cpp`, `QIcon → QSvgIconEngine → pixmap`, Qt 6.8.3, compilado como `qt_svg_raster`): (1) todas as verificações de cor de `test_clean_d1_colors.py` repetidas sobre pixels do QtSvg no **tema gerado pelo build** (`D1_THEME_DIR`, comparado em hash com um build novo); (2) todas as pastas (claro/escuro, 16/32/48/256) com frente em gradiente; (3) paridade QtSvg × rsvg de todos os SVG do tema; (4) gate 3:1 (porte em Python, `d1_gate.py`) da família de pastas em 16/32/48/96/256 nas superfícies de lista/navegação e no painel de Opções claro; (5) mutante: um SVG com `clip-path` precisa sair *diferente* no QtSvg. `test_clean_d1_colors.py` ganhou, para as pastas coloridas, frente/aba/sombra/lábio contra o recorte 256 px nos dois esquemas, e “escuro = arte autorada”.

- RED (`1902038`, árvore anterior + testes): 8 falhas (todas as `ShippedColours` sobre QtSvg, pastas planas, paridade). `clean-d1-colors` (rsvg) passava.

### ΔE76 por região no Qt (tema gerado, pior caso sobre todas as linhas de referência), antes → depois

| ícone | esquema | aba | frente (4 cantos + centro) | lábio |
|---|---|---:|---:|---:|
| `folder` (e `-open/-empty/-with-items`) | claro | 2,5 → 1,8 | 47,5 → 3,1 | 18,4 → 31,8 (desvio declarado, gate) |
| `folder` | escuro | 2,8 → 2,4 | 43,3 → 4,7 | 15,4 → 21,8 (*) |
| `desktop` | escuro | 21,2 → 0,7 | 39,0 → 2,6 | 43,5 → 21,9 (*) |
| `desktop` | claro | 0,6 → 0,6 | 67,8 → 1,8 | 14,0 → 18,1 (*) |
| `documents` | escuro | 24,1 → 0,8 | 18,2 → 3,5 | 31,0 → 18,2 (*) |
| `downloads` | escuro | 25,0 → 1,2 | 31,2 → 3,7 | 27,7 → 16,9 (*) |
| `videos` | escuro | 23,1 → 0,7 | 50,9 → 13,2 (**) | 35,0 → 33,3 (**) |
| `videos` | claro | 0,6 → 0,6 | 58,0 → 54,5 (**) | 20,0 → 13,0 |
| `music` | escuro / claro | 1,7 / 1,1 → 2,0 / 1,2 | 62,7 / 61,5 → 10,6 / 9,1 (emblema) | 38,1 / 57,0 → 17,5 / 21,9 (*) |
| `pictures` | escuro / claro | 0,7 / 0,6 | 36,7 / 40,1 → 16,3 / 34,9 (centro = emblema) | 58,1 / 6,0 → 55,2 / 12,7 (*) |
| `folder-zip` | claro | 2,5 → 1,8 | 47,5 → 37,2 (emblema do zip @32) | 68,4 → 71,4 (**) |
| `folder-hidden` | escuro / claro | 24,3 / 22,2 → 9,7 / 22,5 | 36,5 / 47,2 → 10,5 / 19,0 | 28,6 / 17,3 → 22,6 / 39,1 |

(*) o “lábio” medido nos recortes de 48/96 px da VM (`#CE9A2A`–`#E6A929`) discorda da imagem do usuário (`#FCBD18`, que o teste segue na arte escalável); a divergência é da referência, não do QtSvg, e vem do cenário anterior igualmente. (**) lacuna aberta (abaixo). Na coluna “frente” de pastas com emblema o centro contém o emblema.

### Desvios explícitos para o dono decidir

1. **Lábio da pasta amarela no claro** (`#926E0E`–`#997117`): a referência (`#FCBD18`/`#E6A929`) dá 1,2–1,5:1 nas superfícies do claro e o gate 3:1 exige o desvio; ΔE contra a referência ≈ 31. Só o lábio (≈ 2 % da área) é recolorido; frente e aba idênticas à arte.
2. **Pasta oculta**: opacidade 0,75 (claro) e 0,60 (escuro) em vez de 0,50; lábio ×0,40 no claro.
3. **`downloads` (×0,75) e `music` (×0,85) claros**: recolorização para 3:1 em 16 px (emblemas nus); a referência a 16 px não passa (2,0 e 2,5:1).
4. **Variantes @32/@48 de lábio de 1 px**: derivadas, não medidas.

### Lacunas

- `videos`: o recorte claro de 48 px da VM (frente `#B376F5`/`#9452EC`, sem tiras de filme escuras) discorda dos recortes escuros de 96/256 px (frente `#5E438F`, tiras); a arte segue os de 96/256 (ΔE < 3 contra eles). Frente e lábio contra o recorte 48 px permanecem ΔE 10–54. Resolver exige decidir qual das capturas da VM é a verdade.
- `folder-zip@32` claro: emblema do zip desloca a caixa de tinta frente ao recorte de 48 px (ΔE 37–71 em `front_bl`/`edge`); anterior a esta rodada (68,4 antes).
- `pictures`/`music`/`videos` 48 px: lábio e frente da VM de 48 px diferem da arte de 256 (ΔE 12–55), como acima.
- `folder-open` e `shared-folder` **sem captura** (`UNCAPTURED`): comparados com a pasta lisa.
- Painel de Opções de Pasta nos dois esquemas só testado por pixel (C++), não capturado no app real.
- Lábio a 16/32 px: sem evidência da imagem do usuário nesses tamanhos; mantida a VM.
- Seleção/hover não mudam a arte; 16 px de `desktop/downloads/documents/pictures/music/videos` é só emblema.

### Reproduzir

```
/usr/bin/python3 tools/icons/drivers/d1_styles.py && /usr/bin/python3 tools/icons/drivers/d1_draw.py
/usr/bin/python3 tools/icons/drivers/d1_fragments.py && /usr/bin/python3 tools/icons/merge_fragments.py
/usr/bin/python3 tools/icons/drivers/d1_color_audit.py --measure tools/icons/drivers/d1_color_reference.json   # recria os números
/usr/bin/python3 tools/icons/drivers/d1_color_audit.py --audit /tmp/audit.json --shape /tmp/shape.json
/usr/bin/python3 tools/icons/drivers/d1_color_report.py --before-root <git archive de 36a0bf7> --gate-before a.csv --gate-after b.csv
/usr/bin/python3 tools/icons/drivers/d1_color_sheets.py .state/p8/shots-folders --before-root <git archive de 36a0bf7>
/usr/bin/python3 -m unittest tests/icons/test_clean_d1_colors.py -v          # D1_REQUIRE_REFS=1 exige as capturas
D1_QT_RASTER=<build>/tests/icons/qt_svg_raster D1_THEME_DIR=<build>/clean-theme D1_REQUIRE_QT=1 /usr/bin/python3 -m unittest tests/icons/test_clean_d1_qt.py -v   # QtSvg
D1_QT_RASTER=... /usr/bin/python3 tools/icons/drivers/d1_qt_report.py --json out.json [--theme <build>/clean-theme]   # ΔE por região no Qt
D1_QT_RASTER=... /usr/bin/python3 tools/icons/drivers/d1_gate.py   # gate 3:1 da família de pastas
```

Folhas lado a lado referência × antes × depois (16/32/48/256, claro e escuro; imagem do usuário; família completa): `.state/p8/shots-folders/` (fora do Git, são recortes de captura): `folder-dark-16-32-48-256.png`, `folder-light-16-32-48-256.png`, `folder-user-reference.png`, `family-dark.png`, `family-light.png`.
