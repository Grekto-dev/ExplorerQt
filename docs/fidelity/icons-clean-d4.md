# Ícones clean room — família F4/F5, primeira leva (agente p7-d4)

Glifos monocromáticos/duotônicos da barra de comandos e da moldura/navegação **já capturados** na VM, desenhados à mão
(SVG escrito por nós, `viewBox 0 0 16 16`) e medidos contra os recortes de `.state/p7/ref/` (fora do Git). Nenhum
traçado automático; as capturas só servem para **medir** (caixa de tinta, espessura, cores) e **comparar**.

## Entregas

- `icons/clean/svg/*.svg`: 27 nomes, 35 arquivos (`.dark.svg` só nos 8 duotônicos).
- `icons/clean/fragments/d4.mapping.json` e `d4.provenance.json` (o coordenador mescla; este ramo **não** editou
  `mapping.json`/`provenance.json`; por isso `tests/icons/test_clean_icons.py` — que exige a árvore real vazia — falha
  aqui até a mescla, esperado). `notes` da proveniência é uma string JSON (o validador exige string).
- `tools/icons/drivers/d4_compare.py` (driver de medição; escreve JSON e folhas em `.state/p7/out/d4/`).
- `tests/icons/test_clean_d4.py` (não depende das capturas).

Prontos (medidos, forma fiel): `new`, `view`, `back`, `forward`, `up`, `tab-close`, `tab-new`/`plus`, `chevron-down`,
`chevron-right`, `sort`, `rename`, `panel-details`, `refresh`, `copy`, `delete`, `more`, `see-more`.
Aproximados (SSIM < 0,8 ou forma simplificada): `cut`, `paste`, `share` (seta/aro simplificados), `pin`, `expand`,
`sort-asc`. Derivados sem captura própria (espelhos, **UNMEASURED**): `chevron-left`, `chevron-up`, `sort-desc`
(`forward` é espelho de `back`, mas foi comparado com a captura de Avançar).

## Medições (do que foi capturado)

- **Tamanho real**: todos os glifos da barra de comandos/moldura têm a mesma caixa de tinta em px lógicos a 100% e a 300%
  (ex. Novo 15×15 nos dois), logo **uma só arte em `viewBox 0 0 16 16`** (sem variantes `@N`; o Explorer não usa 20/24 px
  para estes). Caixas de tinta lógicas: Novo 15×15, Recortar 14×16, Copiar 14×14, Colar 14×16, Renomear 16×16,
  Compartilhar 14,7×14, Excluir 15,3×16, Classificar 16×12, Visualizar 16×10, Detalhes 16×12, Mais opções 16×3,
  "…" do breadcrumb 11,3×2,7, Voltar/Avançar 12×11,3, Subir 11,3×12, Atualizar 12×12, nova aba 10×10, fechar aba 8,7×8,7,
  chevron do breadcrumb 4,7×8, chevron do menu suspenso 5,3×3, chevron do painel de navegação 5×8,3, chevron do
  cabeçalho de ordenação 7×4,7 (a 100%), alfinete 10,3×10,3. O recorte guarda 4 px de margem em volta da tinta.
- **Espessura de traço** (lógica): barra de comandos 1,0 px (3 px a 300%); setas/atualizar 0,8; "+" da aba e "×" 0,75;
  chevrons 0,75–0,85; chevron do painel de navegação ≈1,2.
- **Cores** (amostradas; `currentColor` = tinta do tema, acento em hex):
  - barra de comandos, habilitado: tinta **#555555** (claro) / **#E0DFDF** (escuro); acento **#0078D4** (claro) / **#4CC2FF** (escuro).
  - desabilitado = a mesma cor × **0,36** sobre o fundo (verificado: #616060 sobre #191919 no escuro, #C2C2C2 e #A3CEEF sobre
    branco no claro); o app já usa 0,36.
  - moldura/navegação (Voltar/Subir/Atualizar/+/×/…): **#1B1B1B** (claro) / **#FFFFFF** (escuro), medido nos recortes a 300%.
  - chevron de menu suspenso: #616161 (claro, medido); painel de navegação (chevron): #8B8B8B (claro); alfinete: #959FA6 (claro).
  - **UNMEASURED**: tintas do tema escuro para chevron suspenso, chevron do painel e alfinete (`#C8C8C8`, `#9D9D9D`,
    `#959FA6` são estimativas) e tinta clara do chevron de ordenação (`#1B1B1B`); o escuro dele (`#ABABAB`) é o pico medido
    a 100% (traço de 1 px antialiased).
- Duotônicos: tinta + acento: Novo (anel tinta, "+" acento), Recortar (lâminas tinta, argolas acento), Copiar (folha de
  trás tinta, da frente acento), Colar (prancheta tinta, folha acento), Renomear (moldura tinta, "A" e cursor I acento),
  Compartilhar (moldura tinta, seta acento), Classificar (seta ↑ tinta, ↓ acento), Detalhes (moldura tinta, painel
  direito acento). No mapeamento são `colored:true` com `fill_light/fill_dark` = tinta medida (o acento fica em hex nos
  `.svg`/`.dark.svg`).

## Comparação medida (resultados históricos da leva 1)

Driver: `tools/icons/drivers/d4_compare.py` (usa `tools/icons/compare.py`; reescala a `viewBox` para que o recorte e o SVG
estejam na mesma escala lógica, aplica opacidade 0,36 quando a captura mostra o estado desabilitado). Duas leituras:
**aligned** (caixas de tinta alinhadas; `ink_size_ratio` mostra o erro de tamanho) e **placed** (sem alinhar; o centro
do SVG sobre o do recorte, mede também a posição). SSIM sobre luma 7×7; IoU da máscara de tinta; MAE médio RGB;
ΔE76 do núcleo da tinta. Coluna `ref`: l300 = claro 300 %, d300 = escuro 300 %, d100 = escuro 100 % nativo; `opac` =
opacidade com que renderizamos o SVG para casar o estado da captura.

| ícone | ref | opac | SSIM | IoU | MAE | ΔE | SSIM placed | razão w×h |
|---|---|---|---|---|---|---|---|---|
| new | l300 | 1 | 0.981 | 0.952 | 4.5 | 3.9 | 0.985 | 1.00×1.00 |
| new | d300 | 1 | 0.982 | 0.945 | 3.6 | 1.0 | 0.985 | 1.00×1.00 |
| new | d100 | 1 | 0.982 | 0.886 | 5.3 | 12.9 | 0.985 | 1.00×1.00 |
| cut | l300 | 0.36 | 0.711 | 0.576 | 6.6 | 0.2 | 0.790 | 0.99×0.99 |
| cut | d300 | 0.36 | 0.701 | 0.585 | 7.4 | 0.6 | 0.784 | 0.99×0.99 |
| cut | d100 | 1 | 0.795 | 0.800 | 12.3 | 5.8 | 0.873 | 1.00×1.00 |
| copy | l300 | 0.36 | 0.854 | 0.794 | 4.1 | 0.1 | 0.886 | 1.00×0.98 |
| copy | d300 | 0.36 | 0.849 | 0.793 | 3.9 | 0.4 | 0.880 | 1.00×0.98 |
| copy | d100 | 1 | 0.887 | 0.778 | 8.5 | 5.3 | 0.887 | 1.00×0.98 |
| paste | l300 | 0.36 | 0.747 | 0.661 | 7.2 | 0.0 | 0.787 | 1.02×1.00 |
| paste | d300 | 0.36 | 0.735 | 0.667 | 7.8 | 0.1 | 0.778 | 1.02×1.00 |
| paste | d100 | 0.36 | 0.805 | 0.663 | 5.7 | 2.6 | 0.827 | 1.02×1.00 |
| rename | l300 | 0.36 | 0.887 | 0.809 | 4.2 | 1.1 | 0.894 | 1.00×1.00 |
| rename | d300 | 0.36 | 0.890 | 0.787 | 4.1 | 0.8 | 0.897 | 1.00×1.00 |
| rename | d100 | 1 | 0.939 | 0.785 | 10.3 | 6.0 | 0.929 | 1.00×1.00 |
| share | l300 | 0.36 | 0.510 | 0.499 | 10.1 | 0.8 | 0.555 | 0.97×0.98 |
| share | d300 | 0.36 | 0.511 | 0.508 | 10.8 | 0.6 | 0.552 | 0.97×0.98 |
| share | d100 | 1 | 0.565 | 0.595 | 23.2 | 5.0 | 0.773 | 0.97×1.00 |
| delete | l300 | 0.36 | 0.812 | 0.704 | 5.8 | 0.5 | 0.861 | 1.02×1.00 |
| delete | d300 | 0.36 | 0.802 | 0.728 | 6.5 | 0.7 | 0.854 | 1.02×1.00 |
| delete | d100 | 1 | 0.819 | 0.680 | 17.9 | 8.0 | 0.909 | 0.94×1.00 |
| sort | l300 | 1 | 0.915 | 0.796 | 6.7 | 4.3 | 0.915 | 0.98×1.00 |
| sort | d300 | 1 | 0.912 | 0.795 | 7.6 | 1.9 | 0.911 | 0.98×1.00 |
| sort | d100 | 1 | 0.961 | 0.838 | 6.5 | 4.4 | 0.959 | 1.00×1.00 |
| panel-details | l300 | 1 | 0.871 | 0.870 | 9.1 | 2.6 | 0.909 | 1.00×1.00 |
| panel-details | d300 | 1 | 0.869 | 0.869 | 8.3 | 1.8 | 0.907 | 1.00×1.00 |
| panel-details | d100 | 1 | 0.882 | 0.775 | 8.7 | 4.1 | 0.937 | 1.00×1.00 |
| view | l300 | 1 | 0.993 | 1.000 | 4.8 | 2.5 | 0.986 | 1.00×1.00 |
| view | d100 | 1 | 0.984 | 1.000 | 8.8 | 5.7 | 0.982 | 1.00×1.00 |
| more | l300 | 1 | 0.845 | 0.864 | 12.8 | 2.2 | 0.763 | 1.00×1.00 |
| more | d300 | 1 | 0.824 | 0.857 | 13.0 | 0.1 | 0.754 | 1.00×1.00 |
| more | d100 | 1 | 0.921 | 0.765 | 11.7 | 0.4 | 0.931 | 1.00×1.00 |
| see-more | l300 | 1 | 0.741 | 0.689 | 25.2 | 0.3 | 0.693 | 1.00×1.00 |
| see-more | d300 | 1 | 0.805 | 0.711 | 20.2 | 0.2 | 0.763 | 1.00×1.00 |
| back | l300 | 0.36 | 0.971 | 0.851 | 2.0 | 1.9 | 0.934 | 0.99×0.97 |
| back | d300 | 0.36 | 0.968 | 0.799 | 1.9 | 0.6 | 0.933 | 0.99×0.97 |
| back | d100 | 0.36 | 0.961 | 0.815 | 2.3 | 4.2 | 0.840 | 0.98×1.00 |
| forward | l300 | 0.36 | 0.971 | 0.851 | 2.0 | 1.8 | 0.935 | 0.99×0.97 |
| forward | d300 | 0.36 | 0.968 | 0.799 | 1.9 | 0.6 | 0.934 | 0.99×0.97 |
| forward | d100 | 0.36 | 0.961 | 0.815 | 2.3 | 4.4 | 0.841 | 0.98×1.00 |
| up | l300 | 1 | 0.960 | 0.816 | 4.2 | 0.7 | 0.958 | 0.97×1.01 |
| up | d300 | 1 | 0.952 | 0.823 | 4.9 | 0.1 | 0.949 | 0.97×1.01 |
| up | d100 | 1 | 0.732 | 0.688 | 13.6 | 7.7 | 0.819 | 0.92×1.02 |
| refresh | l300 | 1 | 0.852 | 0.798 | 13.3 | 3.0 | 0.882 | 1.01×1.01 |
| refresh | d300 | 1 | 0.869 | 0.802 | 13.1 | 0.1 | 0.886 | 1.01×1.01 |
| refresh | d100 | 1 | 0.907 | 0.763 | 10.4 | 9.6 | 0.921 | 1.00×1.02 |
| tab-new | l300 | 1 | 0.954 | 0.741 | 3.5 | 2.7 | 0.957 | 1.00×1.00 |
| tab-new | d300 | 1 | 0.924 | 0.743 | 5.7 | 0.4 | 0.938 | 1.00×1.00 |
| tab-new | d100 | 1 | 0.947 | 1.000 | 5.9 | 10.3 | 0.962 | 0.91×0.91 |
| tab-close | l300 | 1 | 0.984 | 0.881 | 4.8 | 2.3 | 0.960 | 1.00×1.00 |
| tab-close | d300 | 1 | 0.965 | 0.890 | 6.4 | 2.8 | 0.959 | 1.00×1.00 |
| tab-close | d100 | 1 | 0.923 | 0.867 | 9.6 | 6.4 | 0.932 | 1.00×1.00 |
| chevron-right | d300 | 1 | 0.911 | 0.982 | 9.4 | 4.7 | 0.917 | 1.00×1.00 |
| chevron-down | l300 | 1 | 0.962 | 0.733 | 5.8 | 4.1 | 0.842 | 0.97×1.03 |
| sort-asc | d100 | 1 | 0.836 | 1.000 | 8.2 | 10.8 | 0.958 | 1.00×0.80 |
| expand | l300 | 1 | 0.847 | 0.727 | 10.0 | 3.2 | 0.855 | 1.05×1.02 |
| pin | l300 | 1 | 0.675 | 0.778 | 9.1 | 0.7 | 0.737 | 0.95×1.00 |

Leitura honesta: formas simples (Novo, Visualizar, Voltar/Avançar, ×, +, chevrons) chegam a SSIM 0,92–0,99. Formas
com muitos traços finos (Recortar, Colar, Compartilhar, Alfinete) ficam em 0,5–0,8: **não declaramos paridade** com
elas. ΔE a 100% é alto (6–13) onde o antialiasing de 1 px dos recortes nativos não é reproduzido exatamente por rsvg.
SSIM/IoU não são limiares de aceitação, só acompanham a evolução. Folhas lado a lado (ref | svg | diff) em
`.state/p7/out/d4/sheets/`.

## Limitações / UNMEASURED

- Posição do glifo dentro da célula de 16 px do Explorer: não há retângulo UIA do ícone isolado nos recortes; os glifos
  estão **centrados** em 8,8 (erro de posição não medido além do que `placed` revela).
- Estados hover/pressionado: só mudam o fundo do botão (a tinta é idêntica nas capturas); não há arte própria.
- Claro 100 % e 200 %: não capturados; usamos 300 % (claro) e 100/300 % (escuro) — as caixas lógicas coincidem.
- `sort-asc` medido só em escuro 100 % (linha de cabeçalho); `sort-desc`, `chevron-left`, `chevron-up` são espelhos.
- Em 100 % escuro o recorte `Voltar/Avançar` mostra o estado desabilitado (sem histórico); comparamos com opacidade 0,36.
- Alfinete e seta do Compartilhar são aproximações (muitos traços finos; ver SSIM).

## Pendências para a 2ª passada de capturas (NÃO desenhados aqui)

`search` (lupa), `search-clear`, `close`/`minimize`/`maximize`/`restore` (botões de janela individuais), caixas de seleção
(`check`/`select-*`), `collapse` (seta recolher do painel de navegação — só `expand` apareceu), `panel-nav`,
`panel-preview`, `properties`, `open`, `new-folder`, `filter`, `link`, submenus (Classificar>Mais, Agrupar por,
Visualizar>Mostrar) e `view-*` de modo de exibição (os ícones dos 7 modos no menu Visualizar existem em `menu/menu-visualizar/*`,
mas a segmentação é heurística e não foi tratada nesta leva), claro 100 %/200 %.

## Reprodução

```sh
/usr/bin/python3 tools/icons/drivers/d4_compare.py        # precisa de .state/p7/ref (fora do Git)
/usr/bin/python3 tests/icons/test_clean_d4.py              # sem capturas
```


## Leva 3 — refinamento com as capturas a 100 % (claro e escuro), grade nativa

Novas referências: `.state/p7/ref/inventory.pass2.json` (recortes `cmdbar/S7`, `tab/*`, `header/sort-*`, `navpane/*`, `menu/*`).
Driver novo `tools/icons/drivers/d4_native.py`: renderiza o SVG (`viewBox 0 0 16 16`) **1:1 sobre a célula UIA de 16×16**
(`extra.uia_rect` dos recortes da barra de comandos) com supersampling 8× e filtro de caixa, **sem alinhar por caixa de tinta**
— então mede forma, espessura **e posição**. Para recortes sem retângulo UIA (aba, cabeçalho, painel de navegação, chevron de
menu) a célula é centrada na caixa de tinta (deslocamento **UNMEASURED**). SSIM 7×7 em luma; `iou` = máscara de tinta
(limiar 24/255); `mae` = erro absoluto médio RGB 0–255. `ctx-pass2-txt` identifica o contexto de captura, não o estado do
comando. Os dois recortes de **Colar** (claro e escuro) mostram o comando desabilitado; o driver aplica opacidade 0,36
ao SVG de Colar, tanto no “antes” quanto no “depois”. Os demais renders usam opacidade 1, inclusive Recortar habilitado.

### Antes → depois (SSIM nativo 100 %, claro | escuro; "antes" = SVG da leva 1 medido pelo mesmo driver)

| ícone | claro | escuro | IoU médio (depois) | MAE médio (depois) |
|---|---|---|---|---|
| new | 0.659 → 0.986 | 0.662 → 0.988 | 0.84 | 4.0 |
| cut | 0.8352 → 0.9198 | 0.8269 → 0.9152 | 0.736 | 4.341 |
| copy | 0.891 → 0.891 | 0.872 → 0.872 | 0.79 | 4.6 |
| paste (desabilitado, opac. 0,36) | 0.8274 → 0.9940 | 0.8059 → 0.9941 | 0.919 | 1.069 |
| rename | 0.958 → 0.958 | 0.963 → 0.963 | 0.79 | 4.9 |
| share | 0.554 → 0.931 | 0.565 → 0.941 | 0.87 | 4.2 |
| delete | 0.909 → 0.909 | 0.907 → 0.907 | 0.78 | 8.4 |
| sort | 0.984 → 0.984 | 0.983 → 0.983 | 0.94 | 2.1 |
| view | 0.995 → 0.995 | 0.995 → 0.995 | 1.00 | 0.9 |
| panel-details | 0.930 → 0.930 | 0.931 → 0.931 | 0.80 | 4.7 |
| tab-close | 0.971 → 0.971 | 0.898 → 0.898 | 0.93 | 4.7 |
| tab-new | 0.997 → 0.997 | 0.987 → 0.987 | 1.00 | 0.9 |
| sort-asc | 0.781 → 0.982 | 0.779 → 0.982 | 0.93 | 2.6 |
| sort-desc | 0.838 → 0.977 | 0.838 → 0.972 | 0.93 | 2.8 |
| expand | 0.933 → 0.990 | 0.882 → 0.993 | 1.00 | 1.2 |
| collapse | — → 0.999 | — → 0.988 | 1.00 | 1.1 |
| pin | 0.821 → 0.946 | 0.810 → 0.940 | 0.83 | 3.0 |
| chevron-right | 0.945 → 0.945 | 0.927 → 0.927 | 0.73 | 2.8 |

O “antes” e o “depois” da tabela usam o mesmo driver nativo, os mesmos recortes e as mesmas opacidades: só o SVG muda.
Os resultados históricos a 300 %, com alinhamento por caixa de tinta, não são comparáveis aos da grade nativa a 100 %.
A inclusão dos SVG no tema `win11-clean` comprova sua disponibilidade nesse tema, não que o aplicativo os selecione
ou exiba em execução. Resumo do que mudou:

- **Novo**: anel e "+" voltaram à caixa 15×15 (centro 7,5; antes 16×16): 0,66 → 0,99.
- **Colar**: medi no recorte 300 % a prancheta (x 0,2–12, y 0–15,7, raio ≈1,7), o clipe (retângulo 4,6×2, r 1) e a folha da frente
  (x 6,5–14, y 5–15,7, r ≈1,2), traço 1,0. O SSIM nativo de ≈0,994 vale só para o estado desabilitado; não mede o estado habilitado.
- **Compartilhar**: moldura com cantos r 1,7 e abertura de 7 a 13,5 no topo/direita; seta **contornada** (cabeça 4,5 px, cauda curva
  saindo de (5,7;10,3)); 0,56 → 0,93–0,94.
- **Recortar**: argolas centradas em (4;13) e (12;13), r 2,5 (antes 2,3), lâminas cruzando em ≈(8;7,7) e começando em
  y 0,5 para a ponta não sair do `viewBox`. Na grade nativa, o SSIM sobe e o MAE cai em ambos os temas em relação à
  leva 1, mas o IoU cai: 0,7864 → 0,7347 no claro e 0,8019 → 0,7374 no escuro.
- **Alfinete**: silhueta preenchida em caixa 11×11, tinta #95A0A6 **igual no claro e no escuro**: 0,82 → 0,94–0,95.
- **Expandir (›)**: traço 1,5 (antes 1,2), caixa 6×9 do recorte 100 %: 0,93/0,88 → 0,99. Cores medidas: #8B8B8B claro,
  #D9D9D9 escuro.
- **Recolher (v, novo)**: chevron para baixo do nó expandido, **captura real** (`navpane/este-computador-expandido`), caixa 9×6,
  traço 1,5; cor medida #1B1B1B/#FFFFFF (o nó expandido usa a tinta do texto, o recolhido a cinza): 0,999 / 0,988.
- **Sort-asc / sort-desc**: agora há capturas reais **claro e escuro** em `header/sort-up|down` (antes só escuro 100 %). Traço
  ≈1,0 a 45°, caixas 8×5 e 7×4, cores medidas no pixel mais forte (#595959 claro, #ABABAB escuro): 0,78/0,84 → 0,97–0,98.
  `sort-desc` deixou de ser espelho de `sort-asc` (tem captura própria).
- **Sem alteração**: copy 0,87–0,89, rename 0,96, delete 0,91, sort 0,98, view 0,995, panel-details 0,93, tab-new 0,99–1,0,
  tab-close 0,90–0,97 (o × escuro tem 1 px de antialiasing a mais no recorte), chevron-right 0,93–0,95 (comparado ao chevron
  de submenu `menu/classificar/agrupar-por`, ainda com cor #767676/#C3C3C3 UNMEASURED no tema do app).

### Posição do glifo na célula de 16 px (medida)

- **Barra de comandos**: a célula UIA é 16×16 e as caixas de tinta ficam em: Novo 0–15×0–15, Recortar 1–15×0–16, Copiar 1–15×1–15,
  Colar 1–15×0–16, Renomear 0–16×0–16, Compartilhar 1–16×1–15, Excluir 0–16×0–16 (≈15,3 largura), Classificar 0–16×2–14,
  Visualizar 0–16×3–13, Detalhes 0–16×2–14. Os SVG foram desenhados **nessas coordenadas**; a coluna `svg_ink_box_in_cell` do
  JSON confere (iguais às do recorte, ±0,5 px de antialiasing).
- **Controles `control-tight` (32×32 lógicos)**: deslocamento do centro da tinta ao centro do controle a 300 %: Voltar/Avançar
  (0; −0,33), Subir (−0,33; 0), Atualizar (0; 0), nova aba/fechar aba (−0,33; −0,33), alternar ícones grandes (−0,17; −0,17).
  Ou seja, **≤ 1 px físico a 300 % e não representável a 100 %**: os glifos ficam centrados em (8; 8) e o deslocamento fica só
  registrado aqui (aplicá-lo piorou a comparação nativa: tab-close 0,97 → 0,71).
- Mais opções (`more`, controle de 48×46 a 300 %) e "…" do caminho (`see-more`) estão em controles de largura variável:
  deslocamento −2,0/+1,17 e +0,5/−1,0 em relação ao controle, **não** usado (dependente do layout).

### Espelhos — procurei capturas reais

- `collapse`, `sort-desc`, `expand`: **captura real** agora.
- `chevron-left`: nenhuma captura mostra uma seta esquerda isolada (nem voltar é chevron). Continua **espelho de `chevron-right`**
  (que é real); UNMEASURED como forma independente.
- `chevron-up`: não há chevron para cima fora do cabeçalho de ordenação (já coberto por `sort-asc`, 8×5). Continua **espelho de
  `chevron-down`** (dropdown da barra de comandos, 5,3×3, real); UNMEASURED.
- `back`/`forward`: `forward` continua espelho de `back` (as duas capturas medidas coincidem na caixa 12×11,3).

### Reprodução

```sh
/usr/bin/python3 tools/icons/drivers/d4_native.py   # grade 1:1 a 100 %, JSON em .state/p7/out/d4/d4_native.json
/usr/bin/python3 tools/icons/drivers/d4_compare.py  # comparação 300 % da leva 1 (alinhada + posicionada)
/usr/bin/python3 tests/icons/test_clean_d4.py       # só os arquivos do d4; passa com ou sem a árvore mesclada
```
