# Ícones clean room F3 — unidades e locais de sistema (agente d3, fase 7)

Branch `phase7/draw-d3`. SVG desenhados à mão (coordenadas medidas nos recortes de `.state/p7/ref/`, que **não** estão no
repositório); nenhum traçado automático; sem `<image>`. Fragmentos para o coordenador mesclar:
`icons/clean/fragments/d3.mapping.json` e `d3.provenance.json` (as `notes` são uma string JSON, como o validador exige).
Driver de medida: `tools/icons/drivers/d3_compare.py` (saída em `.state/p7/out/d3/`: `results.json` + `sheets/*.png`
referência | svg | diff). Teste: `tests/icons/test_clean_d3.py` (não usa as capturas).

## Entregas

| Nome | Arquivos | Estado |
|---|---|---|
| `drive` (+aliases `drive-harddisk`, `drive-fixed`) | `drive.svg`, `drive@16.svg` | pronto (medido) |
| `drive-system` (novo) | `drive-system.svg`, `drive-system@16.svg` | pronto (medido); **idêntico a `drive`**, logotipo do Windows omitido (`trademark_omitted`) |
| `optical-drive` | `optical-drive.svg`, `@16` | pronto, desenho do disco aproximado |
| `drive-network-disconnected` (novo) | `.svg`, `@16` | pronto (Z: capturado **desconectado**: corpo cinza + X laranja) |
| `drive-network` (novo) | `.svg`, `@16` | **aproximado / unmeasured**: a unidade de rede conectada não foi capturada; derivada do corpo medido de Z: sem o X e com o LED verde |
| `computer` | `.svg`, `@16` | pronto na arte de 16 px; arte escalável é extrapolação (ver limitações) |
| `network` | `.svg`, `@16` | idem; globo aproximado |
| `recycle-bin-empty` (novo), `trash` | `.svg`, `@16` | comparação medida com a Área de Trabalho (48 px) e a aba (16 px); opacidade é ajuste do SVG; `trash` = mesma arte |
| `recycle-bin-full` (novo) | `.svg`, `@16` | comparação medida com a Área de Trabalho (48 px), pilha de papel aproximada; **@16 UNMEASURED** (derivada da vazia; cheia a 16 px não capturada) |
| `usb` / `drive-removable` | — | **NÃO FEITO**: removível não capturado (UNCAPTURED); não inventado, cai no Fluent |

Claro/escuro: as capturas de C:, D:, Z: no tema claro e escuro têm a mesma arte (diferença média < 0,5/255, só
antialias): não há `.dark.svg`. Para a Lixeira as referências são só do tema escuro (Área de Trabalho e aba); claro **UNMEASURED**.
As `notes` de `d3.provenance.json` distinguem cores amostradas de escolhas do SVG; resumo: face `#E1E3E6`, aro `#5C5C5C→#B3B3B3`,
painel `#2C2C2C→#666666`, LED `#00FF00/#00B300`, Z: face `#C1C1C1` e X `#E8601F→#D03904`, tela do computador
`#3CDDE5→#27B0D5→#0F7CC3`, símbolo da lixeira `#0091E6`, pasta Favoritos `#FFE9A8→#FFC931` e estrela `#C08A02→#B07A00`.

## Métricas (compare.py: SSIM janela 7×7, IoU de máscara de tinta, ΔE76 do núcleo da tinta, MAE RGB)

Alinhamento por caixa de tinta (como `compare.py`); `razão` = tinta do SVG ÷ tinta da referência (célula nominal, após
o alinhamento: ≈1 significa tamanho certo). Na linha `drive-system` a região do logotipo do Windows é apagada nas duas
imagens antes de medir. As células `xl` a 100 % de D: e Z: contêm arte de 48 px (o Explorer não a ampliou): medidas como 48 px.
Em `navpane-xl300` (`computer` e `network`), 48 px é a célula nominal **física** da medição a 300 %, correspondente a 16 px **lógicos**.

| SVG | tema/escala | visão | SSIM | IoU | ΔE (tinta) | MAE | razão | nota |
|---|---|---|---|---|---|---|---|---|
| drive-system | dark 100% | xl | 0.965 | 0.981 | 0.97 | 2.5 | 1.002×1.002 | logo excluído |
| drive-system | dark 100% | large | 0.956 | 0.998 | 1.97 | 3.7 | 1.004×0.988 | logo excluído |
| drive-system | dark 100% | medium | 0.918 | 0.882 | 4.48 | 6.4 | 1.008×1.005 | logo excluído |
| drive-system@16 | dark 100% | small | 0.994 | 0.921 | 3.45 | 2.2 | 1.000×1.000 | logo excluído |
| drive-system@16 | dark 100% | details | 0.992 | 0.921 | 4.02 | 2.4 | 1.007×1.007 | logo excluído |
| drive-system | light 100% | xl | 0.933 | 0.966 | 0.42 | 3.9 | 1.002×0.983 | logo excluído |
| drive-system | light 100% | medium | 0.938 | 0.966 | 1.14 | 4.5 | 1.008×1.008 | logo excluído |
| drive-system@16 | light 100% | small | 0.857 | 0.882 | 1.24 | 12.6 | 1.000×1.400 | logo excluído |
| drive-system | dark 300% | xl | 0.965 | 0.981 | 0.97 | 2.5 | 1.002×1.002 | logo excluído |
| optical-drive | dark 100% | xl | 0.907 | 0.980 | 1.86 | 7.7 | 1.018×1.022 | ref 48 px |
| optical-drive | dark 100% | large | 0.908 | 0.985 | 0.61 | 6.4 | 1.002×0.993 |  |
| optical-drive | dark 100% | medium | 0.907 | 0.980 | 1.86 | 7.7 | 1.018×1.022 |  |
| optical-drive@16 | dark 100% | small | 0.930 | 0.869 | 1.74 | 9.6 | 1.043×0.983 |  |
| optical-drive@16 | dark 100% | details | 0.969 | 0.875 | 0.81 | 6.6 | 0.973×0.983 |  |
| optical-drive | light 100% | xl | 0.799 | 0.833 | 1.0 | 8.1 | 1.012×1.022 | ref 48 px |
| optical-drive | light 100% | medium | 0.799 | 0.833 | 1.0 | 8.1 | 1.012×1.022 |  |
| optical-drive@16 | light 100% | small | 0.715 | 0.798 | 2.0 | 9.4 | 1.043×0.983 |  |
| optical-drive | dark 300% | xl | 0.923 | 0.980 | 0.9 | 4.9 | 0.997×1.001 |  |
| drive-network-disconnected | dark 100% | xl | 0.718 | 0.871 | 3.74 | 15.8 | 0.976×0.959 | ref 48 px |
| drive-network-disconnected | dark 100% | large | 0.916 | 0.952 | 3.42 | 6.9 | 0.997×0.989 |  |
| drive-network-disconnected | dark 100% | medium | 0.718 | 0.871 | 3.74 | 15.8 | 0.976×0.959 |  |
| drive-network-disconnected@16 | dark 100% | small | 0.848 | 0.884 | 7.68 | 14.8 | 1.053×0.995 |  |
| drive-network-disconnected@16 | dark 100% | details | 0.704 | 0.827 | 5.23 | 22.0 | 0.917×0.987 |  |
| drive-network-disconnected | light 100% | xl | 0.812 | 0.974 | 2.75 | 11.7 | 0.997×0.979 | ref 48 px |
| drive-network-disconnected | light 100% | medium | 0.812 | 0.974 | 2.75 | 11.7 | 0.997×0.979 |  |
| drive-network-disconnected@16 | light 100% | small | 0.877 | 0.957 | 12.05 | 13.8 | 1.053×0.995 |  |
| drive-network-disconnected | dark 300% | xl | 0.887 | 0.957 | 3.29 | 6.3 | 0.998×0.999 |  |
| computer | dark 300% | navpane-xl300 | 0.955 | 0.944 | 3.87 | 5.9 | 1.006×1.007 |  |
| network | dark 300% | navpane-xl300 | 0.879 | 0.998 | 2.47 | 9.1 | 0.939×0.934 |  |
| recycle-bin-empty | dark 100% | desktop-selected | 0.892 | 0.868 | 4.74 | 6.1 | 1.000×0.994 |  |
| recycle-bin-full | dark 100% | desktop-selected | 0.761 | 0.919 | 7.29 | 10.2 | 1.000×0.997 |  |
| favorites | dark 300% | xl | 0.979 | 0.998 | 0.65 | 1.7 | 1.000×1.000 |  |
| computer@16 | dark 100% | navpane-16 | 0.944 | 1.000 | 5.87 | 5.6 | 1.000×1.000 |  |
| network@16 | dark 100% | navpane-16 | 0.875 | 0.984 | 4.61 | 9.1 | 1.000×1.000 |  |
| recycle-bin-empty@16 | dark 100% | tab-16 (bg #1A2126) | 0.841 | 0.934 | 4.89 | 14.1 | 1.000×1.016 |  |
| recycle-bin-empty@16 | dark 100% | tab-16 p2 (bg #261D1A) | 0.838 | 0.899 | 11.8 | 20.7 | 1.000×0.948 |  |
| computer@16 | dark 100% | p2-navpane-16 | 0.955 | 1.000 | 5.58 | 5.7 | 1.000×1.000 |  |
| computer@16 | light 100% | p2-navpane-16 | 0.950 | 1.000 | 5.4 | 6.0 | 1.000×1.000 |  |
| network@16 | dark 100% | p2-navpane-16 | 0.875 | 0.984 | 4.69 | 8.6 | 1.000×1.000 |  |
| network@16 | light 100% | p2-navpane-16 | 0.867 | 1.000 | 3.72 | 8.7 | 1.000×1.000 |  |

Leitura: corpo do disco (C:/D:) ≈ SSIM 0,92–0,99; computador 0,94–0,96; globo/rede 0,84–0,88; lixeira vazia 48 px 0,89, cheia 0,76.
Pior: lixeira cheia (pilha de papel amassado só aproximada) e unidade Z: 16 px/48 px (0,70–0,85: desenho do cabo/X por pixel). Os números de tema claro
são afetados pelo limiar de tinta (32/255): a face `#E1E3E6` sobre branco quase não conta como tinta, então IoU/razão
claro de 16 px ficam pouco confiáveis. Usar as métricas para acompanhar variantes, não como limiar de aceitação.

## Limitações / UNMEASURED

- **Barra de uso do disco**: não faz parte do ícone (o Explorer a desenha como controle de progresso ao lado do ícone, UI/d4);
  não foi desenhada nem medida.
- **Logotipo do Windows** sobre C: não foi desenhado (`trademark_omitted`); `drive-system` = `drive`.
- **Este Computador / Rede**: não há referência de arte maior que 16 px lógicos (janelas Rede/Lixeira vazias; Este Computador só como ícone
  do painel de navegação e glifo do endereço). A referência de maior resolução é a do painel a 300 %: 48 px físicos nominais para os mesmos
  16 px lógicos. A arte escalável extrapola dessa referência (por exemplo, a haste e o globo).
  Claro a 300 % foi rejeitado (UNCAPTURED); o painel no tema claro a 100 % foi comparado na passada 2 (ver tabela).
- **Glifo contorno do monitor** (breadcrumb/aba, monocromático) existe nas capturas (`chrome/este-computador/glyph`); fica
  para a família F5 (d4), não foi desenhado aqui.
- **Lixeira**: as métricas avaliam a aparência composta sobre os fundos das capturas; a opacidade do ícone de referência não foi
  determinada. Tema claro e `recycle-bin-full@16` **UNMEASURED**; pilha de papel aproximada. O símbolo de reciclagem é desenho próprio
  (setas genéricas), sem arte da Microsoft.
- **Unidade de rede conectada** (`drive-network`), **removível** (`usb`) e **atalho de pasta compartilhada**: o atalho
  capturado no Desktop é pasta + seta de atalho (F1/F2: d1 + `file-lnk-overlay`), não overlay de rede; não desenhado aqui.
- **Acesso rápido / `favorites`**: decisão do coordenador — `favorites` é de d1; removido do fragmento d3 e do teste. O ícone `favorites.svg` da árvore é o de d1.
- Disco óptico: as faixas rosa/verde e as cunhas do disco são aproximações desenhadas (SSIM 0,91–0,92 a 48 px/256 px).

## Leva 3 (refinamento, antes → depois)

Árvore mesclada (`phase7/int`): `tests/icons/test_clean_d3.py` passa (7 testes) e `cleanroom_check` (126 nomes/191 SVG, fragmentos
mesclados localmente por `merge_fragments.py`, sem comitar `mapping.json`/`provenance.json`) dá 0 problemas. Os testes d1, d2, d4 e
`test_clean_icons.py` falham na árvore mesclada por razões alheias à F3 (nomes F4 `back`/`plus`, limiar de contraste do `chevron-down`,
fallback do tema); não foram tocados.

| Ícone | Antes (SSIM/IoU) | Depois | O que mudou |
|---|---|---|---|
| `recycle-bin-empty` 48 px | 0,544 → 0,635 (leva 2 já em 0,64) | **0,892** / 0,868, ΔE 4,7 | setas de reciclagem redesenhadas (3 setas dobradas, dobra mais escura `#0068BA`), gradiente do vidro no SVG (`#FEFDFC`→`#BBCBD5`), α=0,85 por escolha de desenho, aro/borda sombreada, base `#B3BAC0→#9CA1A6` |
| `recycle-bin-full` 48 px | 0,537 → 0,611 | **0,761** / 0,919 | mesmo vidro/símbolo; pilha de papel amassado ainda aproximada |
| `recycle-bin-empty@16` | 0,832 (1 fundo) | 0,841 (fundo `#1A2126`) e 0,838 (fundo `#261D1A`) | corpo translúcido com α≈0,8 por ajuste visual (`fill-opacity=".82"` no SVG); os dois fundos servem para comparar a aparência, não para medir alfa |
| `recycle-bin-full@16` | derivado | derivado, **UNMEASURED** | usa a arte da vazia, deslocada 1 px para baixo, com papel aproximado; sem captura da Lixeira cheia a 16 px |
| `computer@16` | 0,944 | 0,955 escuro / **0,950 claro** | referência nova do painel (passada 2), claro medido na captura inteira: mesma arte |
| `network@16` | 0,875 | 0,876 escuro / **0,867 claro** | idem |

**Vidro da Lixeira — aparência medida, opacidade não medida.** Na aba de 16 px, o pixel `(30,19)` nas duas capturas inteiras muda de
`(195,200,203)` para `(240,243,244)` quando o fundo muda de `#1A2126` para `#261D1A`. Com a mesma cor de origem e o mesmo alfa, a
diferença esperada seria `Δpixel = (1−α)·Δfundo`: a observada é `(+45,+43,+41)`, mas a do fundo é `(+12,−4,−12)`. Além de maior,
a diferença vai no sentido oposto em verde e azul. Portanto, esse par não permite inferir alfa fixo do corpo, do aro ou das bordas.
O α≈0,8 em 16 px é ajuste visual do corpo do SVG. A 48 px só há um fundo de referência (realce da Área de Trabalho, `#83ACC8` usado na
comparação); `fill-opacity=".85"` é apenas uma opção de desenho para o vidro, não uma medida nem uma propriedade inferida do Windows.

**Referências da Lixeira.** Para 48 px, os IDs `shell/special/recycle-bin-empty@desktop` (vazia e `trash`) e
`shell/special/recycle-bin-full@desktop` (cheia) apontam, no `inventory.json`, para `F1-pastas/desktop/bin-empty.png` e
`F1-pastas/desktop/bin-full.png`. A 16 px, a vazia e `trash@16` usam o recorte `[24,15,40,33]` da aba da Lixeira vazia em
`full/recycle-dark-100-v1-p0.png` e `full/p2-S9-d1-bin-none.png`. A cheia de 16 px herda essas referências da vazia, sem captura própria.
Quando o recorte é feito pelo driver a partir de uma captura inteira, `refs` usa as chaves de `full_captures` dos manifestos
(`manifest.json` e `manifest.pass2.json`), e `ref_sha256` identifica a captura principal, não o recorte.

**Unidade de rede conectada:** nas novas capturas (painel de navegação e `Este Computador` expandido) o Z: continua mostrado
desconectado (cinza + X laranja). `drive-network`/`@16` continuam **unmeasured**.

**Arte escalável de `computer`/`network`:** nenhuma captura nova tem arte maior que 16 px lógicos (conferido nos painéis de navegação,
nas barras de comando, no diálogo "Esvaziar Lixeira" — este mostra um ícone de documento com X, não a lixeira — e na página Este
Computador, que mostra só as unidades). A arte escalável continua extrapolada do painel de 16 px lógicos a 300 % (48 px físicos nominais);
arte acima de 16 px lógicos permanece **UNMEASURED**.

**Barra de uso do disco:** nas visões de ícones grandes e médios de Este Computador (`thispc-dark-100-v1/v3`) não há barra; nenhuma
captura a mostra isolada. Registrado: é controle separado (progress), fora do ícone; não desenhado.

**Não alterado:** `drive-network-disconnected@16` (SSIM 0,70–0,85): uma tentativa de reposicionar o X não passou do ruído por pixel;
a referência de 16 px está cortada à direita (vizinho). `optical-drive` claro: IoU/SSIM de claro dependem do limiar de tinta (face
`#E1E3E6` sobre branco).
