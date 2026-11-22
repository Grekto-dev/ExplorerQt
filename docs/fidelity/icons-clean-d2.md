# Ícones clean room F2 (arquivos) — relatório do agente d2 (fase 7)

Autor: p7-d2 · branch `phase7/draw-d2` · 2026-11-21. SVG desenhados à mão (`tools/icons/drivers/d2_build_svgs.py` só
monta texto SVG a partir de números escolhidos por mim; engrenagens são um polígono paramétrico). Nenhum traçado
automático, nenhum arquivo do Windows, referências só as capturas da VM em `.state/p7/ref/` (fora do Git).
Medição: `tools/icons/drivers/d2_compare.py` (saída em `.state/p7/out/d2/`: `metrics.json`, `summary.md`, folhas
referência | svg | diff). Fragmentos: `icons/clean/fragments/d2.{mapping,provenance}.json` (gerados por
`tools/icons/drivers/d2_fragments.py`). Teste: `tests/icons/test_clean_d2.py` (não usa capturas).

## O que a VM realmente mostra (decide o ícone-alvo)

- Folha genérica (cinza `#797774` 3 px a 256 px, preenchimento `#FAFAFA`, dobra 49 px) para: apk cfg csv docm/docx/odt/rtf
  pptx xlsx epub ico json md noext py qzx9 sh sqlite yml e 0 byte (`zero.qzx9`). **A VM não tem Office/Adobe/editor de
  código**: `document-word`, `spreadsheet`, `presentation`, `csv`, `code`, `unknown`, `file-unknown`, `file-zero` e
  `document-generic` são portanto a mesma folha (conteúdo idêntico, testado). Se um dia o app quiser a arte "com Office",
  ela não foi observada e não foi desenhada.
- Folha de texto (contorno 1 px suave, linhas `#ADADAD` a cada 8 px): txt/log (+ `zero.txt`); oculto = a mesma a ~50 % (`file-hidden`).
- Mídia: o mesmo glifo para mp3/wav/flac/ogg/mp4/mkv/avi/mov/ts (`audio` = `video`); imagem: jpg/png/gif/bmp/webp/heic.
- Arquivos compactados (zip/7z/gz/rar/tar/xz): pasta amarela com zíper (`archive`; a pasta F1 `folder-zip` é do d1).
- exe = janela com painel azul; bat/cmd = janela com duas engrenagens; dll/db = folha com duas engrenagens; css = folha
  com uma engrenagem; ini = folha com engrenagem grande à frente; iso = folha com disco; ttf = folha com "A" azul;
  pdf = faixa vermelha "PDF"; atalho (.lnk) = folha de texto com selo branco + seta azul no canto inferior esquerdo;
  .url = logo do navegador + seta; html/svg/xml = logo do navegador (sem folha).
- Claro e escuro usam a **mesma arte** (cores idênticas medidas nas duas capturas): não há `.dark.svg`. Fundo
  medido: claro `#FFFFFF`, escuro `#191919`.

## Entregas

84 SVG = 28 nomes × (base 256 px, `@32`, `@16`). A base vale para 48 px+ (a captura de 48 px tem folha 34x44 contra
31x42 do 256 reduzido; não criei `@48`). Nomes novos (não estão em mapping.json): `file-zero`, `file-hidden`, `file-dll`,
`file-css`, `file-config`, `file-bat`, `file-url`, `file-web` (listados em `d2.mapping.json` com `new:true`).
O `provenance.json` real não foi tocado: `cleanroom_check.py` sobre o repositório falha com "sem proveniência" até o
coordenador mesclar `d2.provenance.json`; o teste d2 valida os SVG contra os fragmentos num diretório temporário.

## Método de comparação

Para cada ícone × classe de tamanho × tema, o driver classifica os recortes da extensão pela caixa de tinta real (os
recortes de 16 px do tema escuro e vários "medium" escuros estão contaminados por vizinhos; os com razão w/h fora de
0,5–1,8 são rejeitados), copia o SVG trocando só o `viewBox` para a janela do recorte em escala natural
(1 unidade = 1 px do tamanho) com os centros das caixas de tinta coincidentes e roda `compare.py` sem realinhar
(`SSIM`, `IoU`, `MAE` por canal médio, ΔE76 do núcleo de tinta, ΔE76 médio por pixel). `SSIM fit`/`IoU fit` = modo
original de `compare.py` (caixa de tinta reescalada: mede só forma). `razão` = tinta do SVG ÷ referência (w × h).

Limites do método: a folha clara (`#FAFAFA` sobre `#FFFFFF`) tem contraste < limiar 32, então no tema claro só o contorno
conta como "tinta": IoU/ΔE claros são baixos mesmo para a folha igual — use as linhas escuras para a forma e as claras
só como indício; linhas de 1 px (texto) derrubam SSIM com meio pixel de erro.

### Resumo (médias das linhas medidas)

| tam | tema | n | SSIM | IoU | MAE |
|---|---|---|---|---|---|
| 256 | dark | 27 | 0.788 | 0.949 | 15.4 |
| 256 | light | 11 | 0.862 | 0.692 | 11.1 |
| 48 | dark | 27 | 0.638 | 0.899 | 17.7 |
| 48 | light | 27 | 0.425 | 0.359 | 15.0 |
| 32 | dark | 14 | 0.767 | 0.898 | 13.2 |
| 16 | light | 27 | 0.544 | 0.491 | 13.9 |

### Tabela por ícone × tamanho × tema

| ícone | tam | tema | view | SSIM | IoU | SSIM fit | MAE | ΔE tinta | ΔE px | razão w×h |
|---|---|---|---|---|---|---|---|---|---|---|
| document-generic | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| document-generic | 32 | dark | content | 0.908 | 0.947 | 0.877 | 6.2 | 1.675 | 4.214 | 1.00 x 1.00 |
| document-generic | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| document-generic | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| document-generic | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| document-generic | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| unknown | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| unknown | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| unknown | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| unknown | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| unknown | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| file-unknown | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| file-unknown | 32 | dark | content | 0.908 | 0.947 | 0.877 | 6.2 | 1.675 | 4.214 | 1.00 x 1.00 |
| file-unknown | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| file-unknown | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| file-unknown | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| file-unknown | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| file-zero | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| file-zero | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| file-zero | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| file-zero | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| file-zero | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| document-word | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| document-word | 32 | dark | content | 0.908 | 0.947 | 0.877 | 6.2 | 1.675 | 4.214 | 1.00 x 1.00 |
| document-word | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| document-word | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| document-word | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| document-word | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| spreadsheet | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| spreadsheet | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| spreadsheet | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| spreadsheet | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| spreadsheet | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| presentation | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| presentation | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| presentation | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| presentation | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| presentation | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| csv | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| csv | 32 | dark | content | 0.908 | 0.947 | 0.877 | 6.2 | 1.675 | 4.214 | 1.00 x 1.00 |
| csv | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| csv | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| csv | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| csv | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| code | 16 | light | small | 0.771 | 0.635 | 0.960 | 8.6 | 7.002 | 16.209 | 1.00 x 1.00 |
| code | 48 | dark | tiles | 0.743 | 0.901 | 0.953 | 13.1 | 0.01 | 5.786 | 0.93 x 0.94 |
| code | 48 | light | medium | 0.403 | 0.090 | 0.908 | 11.8 | 23.506 | 18.956 | 0.93 x 0.95 |
| code | 256 | dark | xl | 0.981 | 0.992 | 0.995 | 1.9 | 0.022 | 0.698 | 1.00 x 1.00 |
| code | 256 | light | xl | 0.977 | 0.835 | 0.995 | 2.2 | 1.343 | 7.361 | 1.00 x 1.00 |
| text-document | 16 | light | small | 0.361 | 0.314 | 0.433 | 17.1 | 5.332 | 8.742 | 1.06 x 1.05 |
| text-document | 48 | dark | tiles | 0.511 | 0.987 | 0.268 | 14.9 | 2.817 | 8.938 | 0.98 x 1.00 |
| text-document | 48 | light | xl | 0.218 | 0.006 | 0.108 | 16.9 | 25.474 | 24.468 | 0.98 x 1.00 |
| text-document | 256 | dark | xl | 0.796 | 0.993 | 0.821 | 7.4 | 1.31 | 2.936 | 1.00 x 1.00 |
| file-hidden | 16 | light | small | 0.431 | 0.183 | 0.457 | 8.4 | 2.3 | 2.423 | 1.04 x 1.03 |
| file-hidden | 32 | dark | content | 0.500 | 0.851 | 0.342 | 14.0 | 2.36 | 7.414 | 1.11 x 1.08 |
| file-hidden | 48 | dark | tiles | 0.562 | 0.987 | 0.340 | 7.5 | 1.458 | 5.099 | 0.98 x 1.00 |
| file-hidden | 48 | light | xl | 0.293 | 0.000 | 0.193 | 8.5 | None | None | 0.98 x 1.00 |
| file-hidden | 256 | dark | xl | 0.846 | 0.997 | 0.872 | 3.7 | 0.456 | 1.772 | 1.00 x 1.00 |
| audio | 16 | light | small | 0.251 | 0.233 | 0.308 | 27.8 | 5.403 | 35.973 | 1.50 x 1.45 |
| audio | 32 | dark | content | 0.735 | 0.743 | 0.870 | 24.1 | 1.732 | 14.312 | 1.10 x 1.07 |
| audio | 48 | dark | tiles | 0.835 | 0.921 | 0.817 | 12.4 | 1.372 | 9.959 | 0.98 x 0.99 |
| audio | 48 | light | xl | 0.790 | 0.809 | 0.771 | 11.7 | 5.387 | 17.369 | 0.98 x 1.00 |
| audio | 256 | dark | xl | 0.717 | 0.935 | 0.727 | 17.7 | 0.638 | 8.283 | 1.00 x 0.99 |
| video | 16 | light | small | 0.251 | 0.233 | 0.308 | 27.8 | 5.403 | 35.973 | 1.50 x 1.45 |
| video | 32 | dark | content | 0.735 | 0.743 | 0.870 | 24.1 | 1.732 | 14.312 | 1.10 x 1.07 |
| video | 48 | dark | tiles | 0.835 | 0.921 | 0.817 | 12.4 | 1.372 | 9.959 | 0.98 x 0.99 |
| video | 48 | light | xl | 0.790 | 0.809 | 0.771 | 11.7 | 5.387 | 17.369 | 0.98 x 1.00 |
| video | 256 | dark | xl | 0.717 | 0.935 | 0.727 | 17.7 | 0.638 | 8.283 | 1.00 x 0.99 |
| image | 16 | light | small | 0.701 | 0.608 | 0.773 | 13.8 | 7.115 | 16.899 | 1.00 x 1.00 |
| image | 32 | dark | content | 0.771 | 0.947 | 0.642 | 13.9 | 11.15 | 14.497 | 1.00 x 1.00 |
| image | 48 | dark | tiles | 0.660 | 0.901 | 0.713 | 18.0 | 6.53 | 11.922 | 0.93 x 0.94 |
| image | 48 | light | xl | 0.324 | 0.580 | 0.668 | 16.7 | 4.745 | 17.274 | 0.93 x 0.95 |
| image | 256 | dark | xl | 0.858 | 0.992 | 0.867 | 9.4 | 5.819 | 6.395 | 1.00 x 1.00 |
| pdf | 16 | light | small | 0.431 | 0.453 | 0.300 | 23.9 | 6.69 | 33.514 | 1.04 x 1.23 |
| pdf | 48 | dark | tiles | 0.520 | 0.956 | 0.343 | 25.3 | 14.178 | 25.4 | 0.92 x 0.99 |
| pdf | 48 | light | xl | 0.428 | 0.584 | 0.241 | 27.6 | 4.795 | 23.398 | 0.92 x 1.00 |
| pdf | 256 | dark | xl | 0.428 | 0.980 | 0.408 | 27.2 | 1.516 | 15.974 | 0.99 x 0.99 |
| file-dll | 16 | light | small | 0.491 | 0.465 | 0.718 | 16.1 | 8.436 | 15.823 | 1.00 x 1.14 |
| file-dll | 32 | dark | content | 0.798 | 0.947 | 0.680 | 11.6 | 1.801 | 8.761 | 1.00 x 1.00 |
| file-dll | 48 | dark | tiles | 0.652 | 0.901 | 0.787 | 16.9 | 0.009 | 8.626 | 0.93 x 0.94 |
| file-dll | 48 | light | xl | 0.317 | 0.405 | 0.741 | 15.6 | 9.215 | 8.291 | 0.93 x 0.95 |
| file-dll | 256 | dark | xl | 0.833 | 0.992 | 0.837 | 8.8 | 0.127 | 3.754 | 1.00 x 1.00 |
| database | 16 | light | small | 0.491 | 0.465 | 0.718 | 16.1 | 8.436 | 15.823 | 1.00 x 1.14 |
| database | 32 | dark | content | 0.798 | 0.947 | 0.680 | 11.6 | 1.801 | 8.761 | 1.00 x 1.00 |
| database | 48 | dark | tiles | 0.652 | 0.901 | 0.787 | 16.9 | 0.009 | 8.626 | 0.93 x 0.94 |
| database | 48 | light | xl | 0.317 | 0.405 | 0.741 | 15.6 | 9.215 | 8.291 | 0.93 x 0.95 |
| database | 256 | dark | xl | 0.833 | 0.992 | 0.837 | 8.8 | 0.127 | 3.754 | 1.00 x 1.00 |
| file-css | 16 | light | small | 0.466 | 0.423 | 0.741 | 15.1 | 10.42 | 13.854 | 1.00 x 1.14 |
| file-css | 32 | dark | content | 0.866 | 0.947 | 0.820 | 8.6 | 2.03 | 6.176 | 1.00 x 1.00 |
| file-css | 48 | dark | tiles | 0.702 | 0.901 | 0.856 | 14.8 | 0.296 | 7.084 | 0.93 x 0.94 |
| file-css | 48 | light | xl | 0.362 | 0.437 | 0.811 | 13.6 | 18.214 | 5.293 | 0.93 x 0.95 |
| file-css | 256 | dark | xl | 0.888 | 0.992 | 0.895 | 5.0 | 0.183 | 2.03 | 1.00 x 1.00 |
| disk-image | 16 | light | small | 0.395 | 0.421 | 0.631 | 16.0 | 7.922 | 15.582 | 1.00 x 1.14 |
| disk-image | 32 | dark | content | 0.810 | 0.947 | 0.715 | 9.6 | 2.913 | 7.105 | 1.00 x 1.00 |
| disk-image | 48 | dark | tiles | 0.603 | 0.901 | 0.720 | 16.9 | 0.958 | 8.613 | 0.93 x 0.94 |
| disk-image | 48 | light | xl | 0.267 | 0.429 | 0.675 | 15.6 | 24.853 | 8.899 | 0.93 x 0.95 |
| disk-image | 256 | dark | xl | 0.889 | 0.992 | 0.894 | 7.1 | 0.805 | 3.001 | 1.00 x 1.00 |
| font | 16 | light | small | 0.166 | 0.054 | 0.063 | 17.2 | 46.658 | 27.368 | 0.86 x 1.60 |
| font | 48 | dark | tiles | 0.244 | 0.623 | 0.580 | 56.4 | 1.824 | 14.392 | 0.67 x 1.09 |
| font | 48 | light | xl | 0.224 | 0.049 | 0.557 | 17.2 | 12.528 | 28.101 | 0.66 x 1.08 |
| font | 256 | dark | xl | 0.498 | 0.649 | 0.733 | 83.7 | 2.084 | 14.79 | 0.67 x 1.05 |
| file-config | 16 | light | small | 0.153 | 0.168 | 0.086 | 13.6 | 5.685 | 9.839 | 1.27 x 1.15 |
| file-config | 32 | dark | content | 0.566 | 0.811 | 0.554 | 21.1 | 0.97 | 8.389 | 1.04 x 1.15 |
| file-config | 48 | dark | tiles | 0.590 | 0.882 | 0.550 | 17.5 | 1.305 | 7.477 | 0.91 x 1.02 |
| file-config | 48 | light | xl | 0.572 | 0.504 | 0.489 | 10.0 | 14.164 | 12.169 | 0.94 x 1.03 |
| file-config | 256 | dark | xl | 0.645 | 0.866 | 0.680 | 31.2 | 1.36 | 7.234 | 0.91 x 1.01 |
| archive | 16 | light | small | 0.538 | 0.822 | 0.359 | 12.2 | 20.798 | 23.322 | 1.02 x 0.89 |
| archive | 48 | dark | tiles | 0.662 | 0.941 | 0.590 | 14.7 | 4.426 | 14.977 | 1.00 x 1.00 |
| archive | 48 | light | xl | 0.626 | 0.924 | 0.549 | 12.7 | 13.104 | 14.835 | 1.00 x 1.00 |
| archive | 256 | dark | xl | 0.673 | 0.944 | 0.672 | 23.8 | 4.211 | 14.853 | 1.00 x 1.00 |
| executable | 16 | light | small | 0.623 | 0.485 | 0.827 | 11.1 | 0.188 | 6.296 | 1.02 x 1.15 |
| executable | 48 | dark | tiles | 0.750 | 1.000 | 0.650 | 11.6 | 3.836 | 8.082 | 1.00 x 1.00 |
| executable | 48 | light | xl | 0.682 | 0.705 | 0.621 | 12.8 | 0.556 | 7.032 | 1.00 x 1.00 |
| executable | 256 | dark | xl | 0.739 | 1.000 | 0.719 | 13.6 | 3.311 | 6.557 | 1.00 x 1.00 |
| file-bat | 16 | light | small | 0.500 | 0.443 | 0.770 | 10.3 | 4.895 | 12.376 | 1.02 x 1.15 |
| file-bat | 48 | dark | tiles | 0.780 | 1.000 | 0.693 | 10.0 | 0.073 | 6.108 | 1.00 x 1.00 |
| file-bat | 48 | light | xl | 0.720 | 0.744 | 0.672 | 11.2 | 0.835 | 10.959 | 1.00 x 1.00 |
| file-bat | 256 | dark | xl | 0.769 | 1.000 | 0.752 | 13.8 | 0.031 | 5.674 | 1.00 x 1.00 |
| shortcut | 16 | light | small | 0.418 | 0.346 | 0.138 | 13.0 | 10.536 | 9.572 | 1.04 x 1.00 |
| shortcut | 32 | dark | content | 0.524 | 0.904 | 0.360 | 21.2 | 3.309 | 15.908 | 1.03 x 0.99 |
| shortcut | 48 | dark | tiles | 0.494 | 0.923 | 0.381 | 20.5 | 1.971 | 11.712 | 0.99 x 0.99 |
| shortcut | 48 | light | medium | 0.312 | 0.015 | 0.170 | 14.8 | 33.45 | 23.342 | 0.98 x 0.99 |
| shortcut | 256 | dark | xl | 0.310 | 0.941 | 0.304 | 18.2 | 0.359 | 6.527 | 0.99 x 0.99 |
| shortcut | 256 | light | xl | 0.278 | 0.015 | 0.278 | 12.8 | 9.103 | 17.111 | 0.99 x 0.99 |
| file-url | 16 | light | small | 0.584 | 0.675 | 0.579 | 18.0 | 27.911 | 46.576 | 1.02 x 0.94 |
| file-url | 48 | dark | tiles | 0.208 | 0.745 | 0.157 | 39.7 | 36.855 | 43.672 | 0.94 x 0.96 |
| file-url | 48 | light | medium | 0.283 | 0.730 | 0.257 | 34.8 | 18.88 | 42.697 | 0.94 x 0.96 |
| file-url | 256 | dark | xl | 0.500 | 0.738 | 0.545 | 51.2 | 34.218 | 41.812 | 0.94 x 0.96 |
| file-url | 256 | light | xl | 0.415 | 0.084 | 0.384 | 89.7 | 12.573 | 43.305 | 1.05 x 1.05 |
| file-web | 16 | light | small | 0.496 | 0.737 | 0.474 | 21.5 | 13.686 | 42.762 | 0.97 x 0.91 |
| file-web | 48 | dark | tiles | 0.266 | 0.759 | 0.218 | 34.1 | 34.937 | 42.515 | 0.94 x 0.96 |
| file-web | 48 | light | xl | 0.316 | 0.760 | 0.295 | 33.3 | 16.667 | 42.085 | 0.94 x 0.96 |
| file-web | 256 | dark | xl | 0.522 | 0.742 | 0.563 | 49.0 | 35.039 | 42.413 | 0.94 x 0.96 |

## Limitações / honestidade

- Paridade **não** declarada. Folha genérica a 256 px: SSIM 0,98 / IoU 0,99 (escuro); texto 256 px: SSIM ≈ 0,8;
  os ícones com emblema são aproximados à mão; SSIM a 256 px (escuro): disco 0,89, css 0,89, imagem 0,86, oculto 0,85, dll 0,83,
  bat 0,77, exe 0,74, mídia 0,72, zíper 0,67, config 0,65, globo 0,5, fonte 0,5, pdf 0,43, atalho 0,31 (pior: linhas
  de texto e selo do atalho desalinhados; não corrigido); os do navegador/globo (`file-url`, `file-web`) são genéricos de propósito (marca omitida) e medem mal.
- Marcas omitidas (`trademark_omitted`): logo do reprodutor de mídia (anel/degradê simplificados), logo do visualizador de
  fotos (azulejo azul com montanha e sol genéricos), logo do navegador (globo), faixa PDF sem logo do fabricante.
- @32 e @16 são a mesma arte reduzida com contorno de 1 px e emblemas simplificados, não cópia pixel a pixel das capturas
  pequenas; a 16 px as razões de tamanho e as cores dos emblemas ainda divergem (ver SSIM baixo nas linhas de 16 px).
- Medidos só em 100 %: capturas 200 %/300 % (arte de 32/48 px físicos) não foram usadas; selecionado (fundo de destaque)
  não medido; sem `@48`.
- UNMEASURED / não desenhados: `.js` (rolo de script amarelo), `.ps1` (janela azul com `>_`), `.msi` (monitor com CD),
  `.ico`/`.epub`/`.apk` (a VM mostra a folha genérica, coberto), `lnk-exe`/`lnk-folder` (atalho sobre exe/pasta),
  sobreposição de nuvem (UNCAPTURED), fontes `.otf`, `.sqlite` com ícone próprio (a VM mostra folha genérica; `database`
  usa as engrenagens do `.db`), `file-hidden` no escuro sobre fundo real (só 50 % de opacidade; não medido o valor exato).
- `code` mapeia py/js/ts/html/css/json/xml/yml/sh/ps1, mas o Windows da VM mostra folha genérica para py/json/sh/yml: o
  alvo medido é a folha em branco; css/js/ps1/html têm arte própria nos nomes novos (`file-css`, …) quando desenhados.
- `file-lnk-overlay` não tem referência isolada (medido indiretamente pelo `shortcut`).
