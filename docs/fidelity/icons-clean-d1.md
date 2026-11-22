# Ícones clean room F1 (pastas e pastas especiais): relatório de medição (agente d1)

Gerado por `tools/icons/drivers/d1_report.py` a partir de `/home/pedro/win11-explorer-qt/.state/p7/out/d1/results.json` (driver `tools/icons/drivers/d1_compare.py`, que usa `tools/icons/compare.py`). As capturas e as folhas lado a lado (`out/d1/sheets/*.png`) ficam fora do Git; aqui só números. 188 comparações (ícone × tamanho × tema/escala).

## Método

- SVG escritos à mão por `tools/icons/drivers/d1_draw.py` (primitivas, arcos, cúbicas e gradientes lineares/radiais com coordenadas digitadas; nenhuma conversão pixel→caminho). A pasta usa um único grupo base (caixa de 224×176 unidades em `translate(16 40)` de um viewBox 256): costas (aba + borda 4 px), sombra sob a aba, painel frontal com gradiente linear, faixa de brilho de 4 px e faixa inferior de 4 px. As pastas especiais reaproveitam exatamente o contorno do painel frontal e trocam só cores + emblema.
- Cores por amostragem do recorte 256 px (escuro 300 %): planos de gradiente ajustados por mínimos quadrados (rms < 1 nível na pasta amarela), pixels isolados (aba, borda, sombra, faixas), em `tools/icons/drivers/d1_styles.json` (gerado por `d1_styles.py` + sobrescritas manuais `d1_styles_hand.json` para Documentos e Músicas, cujos gradientes não são planos). Claro e escuro são idênticos pixel a pixel (medido), por isso não há `*.dark.svg`; a pasta oculta é a mesma arte a 50 % de opacidade (alfa 0,50 resolvido pixel a pixel entre capturas clara e escura).
- Geometria da aba/degrau: pontos de borda medidos nas linhas do recorte 256 e curvas ajustadas por busca de pequenos parâmetros (erro máximo ≈ 1,3 px na aba e 0,7 px no degrau, em unidades de 224×176).
- Variantes: `@16` (pasta 15×13 com borda inferior de 1 px; Documentos/Downloads/Imagens/Músicas/Vídeos/Área de Trabalho são **só o emblema** a 16 px, como o Windows mostra na lista) e `@32` (barras de 1 px) para a família da pasta; bibliotecas têm `@48` com proporção mais alta. Não há `@24` (o Explorer não oferece 24 px).
- Métricas: `compare.py` alinha pelas caixas de tinta (esconde erro de tamanho/posição; por isso a tabela de tamanho nativo abaixo), SSIM em luma (janela 7×7), IoU das máscaras, MAE por canal, ΔE76 do núcleo da tinta. Não há limiar de aceitação: servem para comparar variantes e acompanhar a evolução, e **nada aqui declara paridade com o Windows**.

### Escuro, 100 %

Each cell: SSIM / IoU / MAE (0-255) / dE76 of the ink core. `-` = no usable reference crop.

| icon | small (16 px) | content (32 px) | medium (48 px) | large (96 px) | xl (256 px) |
|---|---|---|---|---|---|
| `folder` | 0.989 / 1.000 / 2.3 / 0.7 | 0.947 / 0.998 / 3.0 / 2.4 | 0.932 / 0.993 / 3.6 / 0.3 | 0.963 / 0.997 / 2.7 / 0.4 | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-empty` | 0.989 / 1.000 / 2.3 / 0.7 | 0.947 / 0.998 / 3.0 / 2.4 | 0.932 / 0.993 / 3.6 / 0.3 | 0.963 / 0.997 / 2.7 / 0.4 | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-with-items` | 0.989 / 1.000 / 2.3 / 0.7 | 0.947 / 0.998 / 3.0 / 2.4 | 0.932 / 0.993 / 3.6 / 0.3 | 0.963 / 0.997 / 2.7 / 0.4 | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-hidden` | 0.991 / 1.000 / 1.2 / 0.4 | 0.962 / 1.000 / 1.5 / 1.4 | 0.947 / 0.993 / 1.8 / 0.1 | 0.986 / 0.998 / 1.1 / 0.2 | 0.994 / 0.999 / 0.5 / 0.3 |
| `folder-zip` | 0.613 / 0.938 / 20.9 / 6.8 | 0.826 / 0.968 / 10.6 / 1.8 | 0.693 / 0.957 / 13.1 / 2.4 | 0.863 / 0.987 / 8.8 / 1.6 | - |
| `desktop` | 0.894 / 1.000 / 6.5 / 0.4 | - | 0.914 / 0.978 / 3.8 / 1.1 | 0.967 / 0.996 / 2.8 / 0.6 | - |
| `downloads` | 0.734 / 0.689 / 9.8 / 2.6 | - | 0.871 / 0.980 / 7.3 / 1.1 | 0.971 / 0.998 / 3.8 / 0.7 | - |
| `documents` | 0.838 / 1.000 / 9.8 / 4.1 | - | 0.878 / 0.981 / 7.9 / 7.6 | 0.958 / 0.998 / 4.3 / 1.6 | - |
| `pictures` | 0.917 / 1.000 / 9.4 / 4.9 | - | 0.903 / 0.978 / 5.9 / 1.2 | 0.949 / 0.996 / 3.7 / 1.2 | - |
| `music` | 0.771 / 0.957 / 12.9 / 3.5 | - | 0.861 / 0.980 / 8.1 / 3.8 | 0.924 / 0.992 / 6.7 / 3.8 | - |
| `videos` | 0.910 / 1.000 / 9.2 / 3.9 | - | 0.878 / 0.978 / 7.2 / 1.5 | 0.948 / 0.996 / 4.8 / 0.8 | - |
| `favorites` | 0.989 / 1.000 / 2.3 / 0.7 | - | 0.914 / 0.978 / 4.5 / 1.2 | 0.957 / 0.997 / 3.3 / 0.6 | - |
| `folder-contacts` | 0.989 / 1.000 / 2.3 / 0.7 | - | 0.914 / 0.978 / 5.4 / 1.3 | 0.945 / 0.997 / 3.9 / 0.8 | - |
| `folder-saved-games` | 0.989 / 1.000 / 2.3 / 0.7 | - | 0.865 / 0.978 / 5.6 / 1.5 | 0.947 / 0.997 / 3.9 / 0.8 | - |
| `folder-links` | 0.989 / 1.000 / 2.3 / 0.7 | - | 0.846 / 0.978 / 6.9 / 1.3 | 0.921 / 0.997 / 5.1 / 0.8 | - |
| `folder-searches` | 0.988 / 1.000 / 2.3 / 0.7 | - | 0.883 / 0.978 / 5.7 / 1.3 | 0.932 / 0.997 / 4.2 / 0.8 | - |
| `library-documents` | 0.839 / 0.936 / 13.1 / 14.6 | - | 0.549 / 0.939 / 18.8 / 5.4 | 0.944 / 0.983 / 5.4 / 2.3 | 0.928 / 0.990 / 5.7 / 3.0 |
| `library-pictures` | 0.915 / 0.977 / 10.3 / 1.6 | - | 0.666 / 0.907 / 15.1 / 1.0 | 0.902 / 0.996 / 6.6 / 1.7 | - |
| `library-music` | 0.763 / 0.908 / 15.7 / 5.2 | - | 0.566 / 0.910 / 18.8 / 1.7 | 0.798 / 0.991 / 11.5 / 1.8 | - |
| `library-videos` | 0.833 / 0.984 / 17.0 / 7.4 | - | 0.618 / 0.946 / 17.3 / 4.6 | 0.896 / 0.996 / 8.2 / 2.9 | - |

### Escuro, 300 % (recorte de 256 px físicos, a melhor referência de detalhe)

Each cell: SSIM / IoU / MAE (0-255) / dE76 of the ink core. `-` = no usable reference crop.

| icon | xl (256 px) |
|---|---|
| `folder` | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-empty` | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-with-items` | 0.990 / 0.998 / 1.0 / 0.4 |
| `folder-hidden` | 0.994 / 0.999 / 0.5 / 0.2 |
| `folder-zip` | 0.857 / 0.979 / 9.0 / 1.9 |
| `desktop` | 0.976 / 0.998 / 2.0 / 0.7 |
| `downloads` | 0.983 / 0.998 / 3.0 / 0.6 |
| `documents` | 0.950 / 0.998 / 3.8 / 1.0 |
| `pictures` | 0.962 / 0.998 / 2.6 / 1.5 |
| `music` | 0.948 / 0.998 / 6.0 / 3.8 |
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
| `folder-zip` | 0.410 / 0.887 / 20.0 / 3.8 | 0.579 / 0.908 / 15.9 / 6.6 | - |
| `desktop` | 0.893 / 0.977 / 6.5 / 0.5 | 0.842 / 0.982 / 6.3 / 0.8 | - |
| `downloads` | 0.716 / 0.689 / 12.6 / 1.5 | 0.812 / 0.956 / 9.2 / 1.3 | - |
| `documents` | 0.794 / 0.913 / 9.9 / 3.1 | 0.681 / 0.902 / 11.7 / 1.5 | - |
| `pictures` | 0.920 / 0.922 / 9.6 / 3.2 | 0.588 / 0.810 / 15.2 / 0.9 | - |
| `music` | 0.718 / 0.818 / 11.7 / 6.2 | 0.801 / 0.953 / 9.7 / 6.8 | - |
| `videos` | 0.916 / 0.976 / 9.6 / 2.4 | 0.715 / 0.969 / 11.0 / 2.7 | - |
| `favorites` | 0.647 / 0.986 / 8.4 / 4.1 | 0.634 / 0.993 / 11.4 / 12.9 | - |
| `folder-contacts` | 0.647 / 0.986 / 8.4 / 4.1 | 0.537 / 0.993 / 12.9 / 13.4 | - |
| `folder-saved-games` | 0.647 / 0.986 / 8.4 / 4.1 | 0.556 / 0.993 / 14.9 / 15.3 | - |
| `folder-links` | 0.647 / 0.986 / 8.4 / 4.1 | 0.548 / 0.993 / 10.6 / 8.1 | - |
| `folder-searches` | 0.645 / 0.986 / 8.4 / 4.1 | 0.589 / 0.993 / 9.6 / 7.8 | - |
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
| `folder-zip` | 0.580 / 0.908 / 15.9 / 6.9 | 0.844 / 0.975 / 7.6 / 0.5 | 0.862 / 0.962 / 7.9 / 0.9 | 0.863 / 0.958 / 7.4 / 0.5 |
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

### Native size check (ink box of the SVG rendered at the physical size vs the reference crop, dark/100)

| icon | 16 | 32 | 48 | 96 | 256 |
|---|---|---|---|---|---|
| `folder` | 15x13 vs 15x13 | 28x22 vs 28x22 | 42x34 vs 42x33 | 84x66 vs 84x67 | 224x176 vs 224x176 |
| `folder-empty` | 15x13 vs 15x13 | 28x22 vs 28x22 | 42x34 vs 42x33 | 84x66 vs 84x67 | 224x176 vs 224x176 |
| `folder-with-items` | 15x13 vs 15x13 | 28x22 vs 28x22 | 42x34 vs 42x33 | 84x66 vs 84x67 | 224x176 vs 224x176 |
| `folder-hidden` | 15x13 vs 15x13 | 28x22 vs 28x22 | 42x33 vs 42x33 | 84x66 vs 84x67 | 224x176 vs 224x176 |
| `folder-zip` | 15x13 vs 15x14 | 29x22 vs 29x22 | 43x34 vs 43x33 | 85x66 vs 86x67 | - |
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
| `library-pictures` | 14x14 vs 14x14 | - | 42x41 vs 42x41 | 84x73 vs 84x72 | - |
| `library-music` | 14x14 vs 14x15 | - | 42x44 vs 42x44 | 84x81 vs 84x81 | - |
| `library-videos` | 14x14 vs 14x15 | - | 42x44 vs 42x44 | 84x81 vs 84x81 | - |

## Leitura

- Pasta amarela lisa (`folder`, `folder-empty`, `folder-with-items`, `folder-hidden`): SSIM ≈ 0,99 a 256 px e ≈ 0,96–0,99 a 96 px; ΔE do núcleo < 0,5; diferença visível só nos cantos/aba (≤ ~1 px). A 32 e 48 px o SSIM cai para ≈ 0,93–0,95 por causa de bordas de 1 px antialiasadas de forma diferente do rasterizador do Windows (o desenho em 16 px é pixel a pixel, mas não é *pixel perfect*).
- Pastas com emblema amarelo (`favorites`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`): SSIM 0,92–0,98 a 256 px; diferenças nas bordas do emblema e no degradê marrom (dois pontos), ΔE do núcleo ≈ 0,6–1,0.
- Coloridas (`desktop`, `downloads`, `documents`, `pictures`, `music`, `videos`): SSIM 0,94–0,98 a 256 px. `music` (ΔE ≈ 3,8) e `documents` têm gradientes não planares aproximados à mão e sombra suave do emblema feita com duas cópias opacas (sem desfoque).
- `folder-zip`: zíper desenhado à mão; SSIM 0,86 a 256/96 px e 0,6–0,8 a 16–48 px (os dentes de 1–2 px são o ponto fraco).
- Bibliotecas: 256 px só existe para Documentos (SSIM 0,93); as outras vêm de recortes de 96 px (geometria escalada). A 48 px o Windows usa linhas mais grossas/placa mais alta que o desenho escalado (SSIM 0,55–0,67): **não replicado**.
- `@16` dos emblemas isolados: SSIM 0,73–0,92 (IoU ≈ 0,69–1,0); `downloads@16` ainda é o pior (IoU 0,69: ponta da seta/espessura).

## Não medido / aproximado (UNMEASURED)

- `folder-open`: **UNCAPTURED** (pasta aberta nunca foi exercitada). Mesma arte da pasta fechada (é o que o painel de navegação do Win11 usa); não há métrica específica.
- `shared-folder`: **UNCAPTURED** (nenhuma pasta compartilhada local). Pasta + crachá genérico azul de pessoas, invenção nossa; o atalho da Área de Trabalho capturado mostra uma pasta comum. Sem métrica.
- `home` (Início, casa laranja/cinza) e `network` (Rede, monitor + globo): referência só a **16 px** (faixa do painel de navegação a 100 %); tamanhos maiores são o mesmo vetor ampliado, sem medida; sem recorte isolado, não entram nas tabelas.
- `favorites` = pasta de usuário “Favoritos” com estrela; a estrela do “Acesso rápido” do painel de navegação não foi capturada como ícone.
- OneDrive (`onedrive`): **não desenhado** (marca; registrar `trademark_omitted`). Também não desenhados: Lixeira, Este Computador e unidades (d3).
- Estado selecionado/hover: a arte não muda (só o fundo da célula); sem arquivos próprios. 200 %/300 %: os recortes “Extra grandes” continuam em 256 px; claro a 300 % é UNCAPTURED (`rejected/badview300`).
- `@16` de `folder-zip` e dos demais emblemas foram só conferidos por SSIM/IoU acima, sem comparação em 2×/3× físico.
- Recortes XL a 100 % dos itens de “home” são miniaturas de 20–50 px (ícone ainda não carregado na captura): inutilizáveis, descartados; o recorte de 300 % foi usado como referência 256 px.
- **Cuidado com as tabelas “Claro, 100 %”** para `favorites`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`: nessa captura clara o Explorer mostrou essas pastas como pasta amarela lisa (sem emblema) a 48 px, então o SSIM baixo (0,5–0,65) mede o emblema contra uma referência sem emblema, não um erro de desenho; as capturas escuras (100 % e 300 %) mostram os emblemas e são a referência. O SSIM de 16 px dessas linhas no claro (0,65, MAE 8) também destoa do escuro (0,99) sem causa investigada (recortes de 16 px do claro têm caixa/antialias diferentes): tratar como não conclusivo.
- Drop-shadow do emblema (Música/Documentos) e halos suaves não têm filtros (SVG limpo, sem `filter`).

## Arquivos

`icons/clean/svg/*.svg` (54), `icons/clean/fragments/d1.mapping.json`, `d1.provenance.json`, `tools/icons/drivers/d1_*.py`, `tests/icons/test_clean_d1.py`. Nomes novos propostos (marcados `new:true`): `folder-hidden`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`, `library-documents`, `library-pictures`, `library-music`, `library-videos`.
