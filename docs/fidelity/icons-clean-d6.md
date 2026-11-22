# Ícones clean room — F6 + menus/barras especiais/diálogos (segunda passada, agente p7-d6)

Glifos dos menus (menu de contexto moderno claro/escuro, menus da barra Novo/Classificar/Visualizar/"…"), das barras de
comando especiais (Lixeira, imagens, ZIP, unidades) e dos diálogos, desenhados à mão (SVG escrito por nós, coordenadas
em pixels de tela a 100 %) e medidos contra os recortes de `.state/p7/ref/` (`inventory.pass2.json`, fora do Git).
Nenhum traçado automático: o bitmap só serve para **medir** (caixa de tinta, espessura, cores) e **comparar**. Formas
regulares (estrela, engrenagem) usam duas funções paramétricas escritas por nós (`_star`, `_gear`); os parâmetros da
engrenagem foram ajustados por varredura de SSIM (ajuste fino, não vetorização).

## Entregas

- `icons/clean/svg/*.svg`: **45 nomes, 71 arquivos** (`.dark.svg` nos 25 duotônicos + `send-to-phone`).
- `icons/clean/fragments/d6.mapping.json` e `d6.provenance.json` (gerados por `tools/icons/drivers/d6_fragments.py`; o
  coordenador mescla; **não** editei `mapping.json`/`provenance.json`). 28 nomes novos (`new:true`, família F6),
  17 nomes já existentes no mapeamento (F4/F5/F6) agora com arquivo.
- `tools/icons/drivers/d6_build_svgs.py` (as fontes dos SVG, coordenadas digitadas), `d6_compare.py` (medição; escreve
  JSON e folhas lado a lado em `.state/p7/out/d6/`), `d6_fragments.py`.
- `tests/icons/test_clean_d6.py` (12 testes, sem capturas; passa na branch e na árvore mesclada).

## Resultado (SSIM alinhado, referência escura; a tabela completa está abaixo)

- **Prontos (SSIM ≥ 0,90)** — 31: `add-to-favorites` (0.95), `compress-to-zip` (0.94), `copy-as-path` (0.93), `eject` (0.96), `menu-chevron-right` (0.94), `menu-view-details` (0.98), `menu-view-large-icons` (0.96), `open-file-location` (0.91), `open-in-new-tab` (0.97), `open-in-new-window` (0.96), `open-with` (0.94), `panel-nav` (0.98), `panel-preview` (0.98), `recycle-empty` (0.92), `recycle-restore-all` (0.93), `recycle-restore-selected` (0.95), `select-none` (0.95), `send-to-phone` (0.98), `set-as-wallpaper` (0.92), `show-file-extensions` (0.98), `show-hidden-items` (0.91), `show-item-checkboxes` (0.92), `show-more-options` (0.91), `terminal` (0.94), `view-compact` (0.94), `view-content` (0.97), `view-extra-large-icons` (0.95), `view-list` (0.98), `view-medium-icons` (0.97), `view-small-icons` (0.98), `view-tiles` (0.97).
- **Próximos (0,80–0,90)** — 10: `ai-actions` (0.83), `dialog-warning` (0.85), `extract-all` (0.87), `group-by` (0.90), `menu-check` (0.87), `properties` (0.82), `radio-bullet` (0.81), `rotate-left` (0.84), `rotate-right` (0.84), `select-all` (0.86).
- **Aproximados (< 0,80)** — 4: `dialog-file-delete` (0.66), `invert-selection` (0.48), `pin-to-quick-access` (0.79), `settings` (0.55).
- `terminal` no escuro mede 0,94 alinhado mas o recorte escuro tem o corpo quase igual ao fundo (limiar de tinta 32/255 esconde o corpo), então
  o `placed` escuro (0,58) é artefato de medição; no claro: 0,95 alinhado / 0,97 `placed`.

## Medições (100 %, 1 px lógico = 1 px físico)

- **Tamanho/arte**: os glifos do menu de contexto moderno têm **exatamente a mesma caixa de tinta e as mesmas cores** que os da barra de
  comandos do d4 (Recortar 14×16, Copiar 14×14, Renomear 16×16, Compartilhar 15×14, Excluir 16×16, Novo 15×15, Classificar 16×12…): tinta **#E0DFDF**
  (escuro) / **#555555** (claro); acento **#4CC2FF** / **#0078D4** (confirmado também no claro). Logo **não há arte própria de
  16 px sem acento**: reutilizamos os nomes do d4 (`cut copy paste rename share delete new sort view panel-details`) e só
  medimos a coincidência (tabela "glifos do d4"). Os recortes do Windows têm margem de 4 px: a caixa de tinta é o recorte − 8.
- **Diferem por contexto (nomes novos)**: a seta de submenu do menu é maior que o chevron do breadcrumb do d4
  (6×10 px, cor de pico #BCBCBC escuro / #7F7F7F claro vs 4,7×8): `menu-chevron-right` (o alias `submenu-arrow` continua apontando para
  `chevron-right`); a lixeira da barra da Lixeira (`recycle-empty`, tampa em y=2,5 com largura total 16, alça mais larga) difere da
  `delete` do d4 (tampa y=3, 15,3 de largura): SSIM 0,92 contra 0,82 do `delete` sobre o mesmo recorte; o marcador de seleção do menu
  (`radio-bullet` Ø6: #CFCFCF escuro / #606060 claro; `menu-check` 10×7) é mais apagado que a tinta dos glifos.
- **Nomes do d4 que ficaram aproximados em contexto novo**: `share` (SSIM 0,57 sobre o menu; seta/aro do d4 simplificados) e
  `cut` (0,80), `delete` (0,82), `copy` (0,88) — **não redesenhados aqui** (nome do d4); sugiro ao coordenador priorizar `share`.
- Medidas dos novos (px de tinta): ver `EXPECTED_INK` em `tests/icons/test_clean_d6.py` (tolerância ±1 px). Espessura de traço 1,0 px
  (0,85–0,9 em chevron, setas e raios de IA; 1,5 no `>` do terminal; 3,2 na cruz do diálogo de exclusão).
- **Cores medidas (hex)**: ícone do telefone `send-to-phone`: #8BD3E4 (escuro, ciano, **não** é o acento) e #636363 (claro);
  `terminal`: barra de título #CCCCCC/#999999/#666666 (segmentos 5/6/5 px), corpo #404040, prompt #E6E6E6 (igual no claro e no escuro);
  `dialog-warning`: gradiente #FFCA00→#FFB900, "!" #000000; `dialog-file-delete`: folha #FAFAFA, sombra #686764, contorno
  #C8C7C6, dobra #EAE9E9, cruz #E0572B (laranja).
- Diálogos: caixa de tinta 32×36 (folha com ✕) e 28×28 (triângulo ⚠), desenhados em `viewBox` 36/32 (a posição na célula de 32 px é UNMEASURED).

## Comparação medida (nossos nomes)

Driver `tools/icons/drivers/d6_compare.py`: renderiza o SVG com a `viewBox` recentrada no recorte (1 unidade = 1 px), compara com
`compare.py` em dois modos — **aligned** (caixas de tinta alinhadas; `razão` = tamanho de tinta svg ÷ ref) e **placed** (sem alinhar).
SSIM sobre luma 7×7, IoU da máscara de tinta, MAE médio RGB, ΔE76 do núcleo da tinta. Linhas idênticas (mesma arte em várias linhas de
menu) aparecem uma vez.

| ícone | referência (id) | tema | SSIM | IoU | MAE | ΔE | SSIM placed | razão w×h |
|---|---|---|---|---|---|---|---|---|
| open-in-new-tab | cm/folder/row03/icone | escuro | 0.970 | 0.919 | 8.5 | 4.6 | 0.970 | 1.00×1.00 |
| open-in-new-tab | cm/zip/row04/icone | claro | 0.971 | 0.919 | 7.9 | 33.2 | 0.971 | 1.00×1.00 |
| open-in-new-window | cm/folder/row04/icone | escuro | 0.964 | 0.956 | 5.4 | 2.7 | 0.959 | 1.00×1.00 |
| open-in-new-window | cm/zip/row05/icone | claro | 0.965 | 0.956 | 5.0 | 1.4 | 0.959 | 1.00×1.00 |
| show-more-options | cm/folder/row11/icone | escuro | 0.910 | 0.841 | 8.7 | 2.9 | 0.936 | 1.00×1.00 |
| show-more-options | cm/folder/row11/icone | claro | 0.915 | 0.841 | 8.2 | 1.1 | 0.937 | 1.00×1.00 |
| pin-to-quick-access | cm/folder/row05/icone | escuro | 0.791 | 0.698 | 9.7 | 1.8 | 0.821 | 0.98×0.98 |
| pin-to-quick-access | cm/folder/row05/icone | claro | 0.795 | 0.719 | 10.0 | 2.4 | 0.818 | 0.98×0.98 |
| compress-to-zip | cm/folder/row07/icone | escuro | 0.940 | 0.919 | 7.4 | 5.6 | 0.950 | 1.00×1.00 |
| compress-to-zip | cm/folder/row07/icone | claro | 0.943 | 0.908 | 7.1 | 6.2 | 0.952 | 1.00×1.00 |
| copy-as-path | cm/folder/row08/icone | escuro | 0.931 | 0.859 | 9.2 | 5.6 | 0.949 | 1.00×1.00 |
| copy-as-path | cm/folder/row08/icone | claro | 0.932 | 0.850 | 7.5 | 1.5 | 0.953 | 1.00×1.00 |
| properties | cm/folder/row09/icone | escuro | 0.820 | 0.738 | 11.1 | 3.6 | 0.894 | 1.00×1.00 |
| properties | cm/folder/row09/icone | claro | 0.822 | 0.709 | 10.3 | 4.0 | 0.895 | 1.00×1.00 |
| terminal | cm/folder/row10/icone | escuro | 0.944 | 0.848 | 8.3 | 2.5 | 0.582 | 1.00×1.00 |
| terminal | cm/folder/row10/icone | claro | 0.949 | 0.953 | 6.5 | 0.3 | 0.968 | 1.00×1.00 |
| open-with | cm/png/row03/icone | escuro | 0.943 | 0.912 | 8.4 | 3.2 | 0.960 | 1.00×1.00 |
| open-with | cm/png/row03/icone | claro | 0.959 | 0.946 | 7.5 | 2.2 | 0.967 | 1.00×1.00 |
| send-to-phone | cm/zip/row06/marcador | escuro | 0.977 | 0.840 | 5.8 | 5.4 | 0.971 | 1.00×1.00 |
| send-to-phone | cm/zip/row06/marcador | claro | 0.977 | 0.776 | 5.6 | 4.6 | 0.964 | 1.00×1.00 |
| open-file-location | cm/lnk/row06/icone | escuro | 0.905 | 0.857 | 10.4 | 3.9 | 0.926 | 1.00×1.00 |
| open-file-location | cm/lnk/row06/icone | claro | 0.908 | 0.846 | 9.5 | 6.6 | 0.927 | 1.00×1.00 |
| add-to-favorites | cm/zip/row10/icone | escuro | 0.947 | 0.860 | 4.8 | 1.9 | 0.963 | 1.00×0.97 |
| add-to-favorites | cm/zip/row10/icone | claro | 0.948 | 0.903 | 5.1 | 1.2 | 0.962 | 1.00×0.97 |
| extract-all | cm/zip/row08/icone | escuro | 0.867 | 0.779 | 14.9 | 4.5 | 0.706 | 1.00×1.00 |
| extract-all | cm/zip/row08/icone | claro | 0.876 | 0.819 | 13.8 | 3.1 | 0.724 | 1.00×1.00 |
| extract-all | cmdbar/S7/extrair-tudo | escuro | 0.872 | 0.785 | 16.2 | 4.5 | 0.707 | 1.00×1.00 |
| ai-actions | cm/png/row04/icone | escuro | 0.832 | 0.768 | 8.4 | 4.6 | 0.883 | 0.95×0.97 |
| ai-actions | cm/png/row04/icone | claro | 0.850 | 0.745 | 8.2 | 3.5 | 0.887 | 0.95×0.97 |
| set-as-wallpaper | cm/png/row07/icone | escuro | 0.922 | 0.910 | 10.9 | 2.2 | 0.926 | 1.00×1.00 |
| set-as-wallpaper | cm/png/row07/icone | claro | 0.923 | 0.903 | 10.7 | 1.7 | 0.928 | 1.00×1.00 |
| rotate-right | cm/png/row08/icone | escuro | 0.844 | 0.824 | 10.1 | 1.8 | 0.896 | 1.00×1.00 |
| rotate-right | cm/png/row08/icone | claro | 0.858 | 0.833 | 9.6 | 5.5 | 0.901 | 1.00×1.00 |
| rotate-left | cm/png/row09/icone | escuro | 0.843 | 0.824 | 10.2 | 1.9 | 0.896 | 1.00×1.00 |
| rotate-left | cm/png/row09/icone | claro | 0.857 | 0.847 | 9.6 | 5.2 | 0.901 | 1.00×1.00 |
| group-by | cm/fundo/row02/icone | escuro | 0.899 | 0.875 | 9.2 | 7.5 | 0.933 | 0.96×1.00 |
| group-by | cm/fundo/row02/icone | claro | 0.914 | 0.848 | 9.0 | 2.9 | 0.940 | 0.96×1.00 |
| recycle-empty | cmdbar/S9/esvaziar-lixeira | escuro | 0.917 | 0.848 | 11.9 | 6.3 | 0.897 | 1.00×1.00 |
| recycle-empty | cm/zip/row00/icone4 | escuro | 0.918 | 0.856 | 10.7 | 4.1 | 0.901 | 1.00×1.00 |
| recycle-empty | cm/zip/row00/icone4 | claro | 0.699 | 0.617 | 17.8 | 7.4 | 0.907 | 1.07×1.00 |
| view-extra-large-icons | menu/vis/icones-extra-grandes/icone | escuro | 0.946 | 0.903 | 6.5 | 4.6 | 0.945 | 1.00×1.00 |
| menu-view-large-icons | menu/vis/icones-grandes/icone | escuro | 0.961 | 0.929 | 6.6 | 4.2 | 0.965 | 1.00×1.00 |
| view-medium-icons | menu/vis/icones-medios/icone | escuro | 0.968 | 0.889 | 8.2 | 4.3 | 0.964 | 1.00×1.00 |
| view-small-icons | menu/vis/icones-pequenos/icone | escuro | 0.984 | 1.000 | 6.1 | 0.8 | 0.985 | 1.00×1.00 |
| view-list | menu/vis/lista/icone | escuro | 0.984 | 1.000 | 7.1 | 4.4 | 0.983 | 1.00×1.00 |
| menu-view-details | menu/vis/detalhes/icone | escuro | 0.984 | 1.000 | 7.8 | 5.2 | 0.983 | 1.00×1.00 |
| view-tiles | menu/vis/blocos/icone | escuro | 0.969 | 0.968 | 7.4 | 0.6 | 0.969 | 0.97×1.00 |
| view-content | menu/vis/conteudo/icone | escuro | 0.970 | 0.840 | 7.9 | 3.9 | 0.972 | 0.96×1.00 |
| panel-preview | menu/vis/painel-visualizacao/icone | escuro | 0.976 | 0.889 | 4.7 | 3.8 | 0.981 | 1.00×1.00 |
| panel-nav | menu/vis/mostrar/painel-navegacao/icone | escuro | 0.977 | 0.889 | 4.7 | 3.6 | 0.981 | 1.00×1.00 |
| view-compact | menu/vis/mostrar/exibicao-compacta/icone | escuro | 0.938 | 0.900 | 6.1 | 4.8 | 0.967 | 0.97×1.00 |
| show-item-checkboxes | menu/vis/mostrar/caixas-selecao/icone | escuro | 0.917 | 0.954 | 8.9 | 3.2 | 0.768 | 1.00×1.00 |
| show-file-extensions | menu/vis/mostrar/extensoes-nomes/icone | escuro | 0.981 | 0.938 | 6.1 | 5.1 | 0.980 | 1.00×1.00 |
| show-hidden-items | menu/vis/mostrar/itens-ocultos/icone | escuro | 0.913 | 0.789 | 7.8 | 3.4 | 0.929 | 1.00×0.97 |
| select-all | menu/mais/selecionar-tudo/icone | escuro | 0.860 | 0.896 | 14.6 | 5.1 | 0.804 | 1.00×1.00 |
| select-none | menu/mais/limpar-selecao/icone | escuro | 0.951 | 0.833 | 9.9 | 6.0 | 0.954 | 1.00×1.00 |
| invert-selection | menu/mais/inverter-selecao/icone | escuro | 0.485 | 0.587 | 26.3 | 2.6 | 0.650 | 1.00×1.00 |
| settings | menu/mais/opcoes/icone | escuro | 0.552 | 0.595 | 28.8 | 2.9 | 0.645 | 0.97×0.97 |
| radio-bullet | menu/cls/nome/marcador | escuro | 0.810 | 0.750 | 18.3 | 3.5 | 0.741 | 1.00×1.00 |
| radio-bullet | menu/cls/nome/marcador | claro | 0.978 | 1.000 | 7.2 | 2.9 | 0.668 | 1.50×1.50 |
| menu-check | menu/vis/mostrar/painel-navegacao/marcador | escuro | 0.869 | 0.818 | 6.1 | 4.3 | 0.807 | 1.00×0.93 |
| menu-chevron-right | cm/zip/row03/chevron | escuro | 0.942 | 0.909 | 5.2 | 11.4 | 0.950 | 0.96×0.95 |
| menu-chevron-right | cm/zip/row03/chevron | claro | 0.689 | 1.000 | 10.2 | 10.4 | 0.489 | 1.15×0.95 |
| recycle-restore-all | cmdbar/S9/restaurar-todos-os-itens | escuro | 0.933 | 0.788 | 10.6 | 5.6 | 0.914 | 1.02×1.00 |
| recycle-restore-selected | cmdbar/S9/restaurar-os-itens-selecionados | escuro | 0.950 | 0.793 | 4.9 | 4.6 | 0.973 | 0.98×0.98 |
| eject | cmdbar/S9/ejetar | escuro | 0.961 | 0.941 | 5.8 | 4.0 | 0.967 | 1.00×1.00 |
| dialog-warning | dialog/rename-ext/icone0 | escuro | 0.845 | 0.998 | 6.1 | 2.7 | 0.866 | 0.98×1.00 |
| dialog-file-delete | dialog/delperm/icone0 | escuro | 0.665 | 0.902 | 21.1 | 1.4 | 0.664 | 1.01×1.00 |

### Glifos do d4 medidos nos menus/barras especiais (não redesenhados)

| ícone | referência (id) | tema | SSIM | IoU | MAE | ΔE | SSIM placed | razão w×h |
|---|---|---|---|---|---|---|---|---|
| panel-details | menu/vis/painel-detalhes/icone | escuro | 0.884 | 0.779 | 7.7 | 3.7 | 0.938 | 1.00×1.00 |
| cut | cm/zip/row00/icone0 | escuro | 0.796 | 0.796 | 11.0 | 4.8 | 0.874 | 1.00×1.00 |
| cut | cm/zip/row00/icone0 | claro | 0.808 | 0.818 | 10.6 | 4.6 | 0.879 | 1.00×1.00 |
| copy | cm/zip/row00/icone1 | escuro | 0.884 | 0.786 | 7.7 | 4.7 | 0.887 | 1.00×0.98 |
| copy | cm/zip/row00/icone1 | claro | 0.909 | 0.792 | 7.5 | 7.1 | 0.903 | 1.00×0.98 |
| rename | cm/zip/row00/icone2 | escuro | 0.940 | 0.792 | 9.2 | 5.3 | 0.932 | 1.00×1.00 |
| rename | cm/zip/row00/icone2 | claro | 0.933 | 0.785 | 9.2 | 9.2 | 0.926 | 1.00×1.00 |
| share | cm/zip/row00/icone3 | escuro | 0.571 | 0.588 | 20.7 | 4.2 | 0.777 | 0.97×1.00 |
| share | cm/zip/row00/icone3 | claro | 0.556 | 0.597 | 20.5 | 3.0 | 0.773 | 0.97×1.00 |
| share | cm/zip/row07/icone | escuro | 0.570 | 0.588 | 20.7 | 4.2 | 0.777 | 0.97×1.00 |
| delete | cm/zip/row00/icone4 | escuro | 0.822 | 0.678 | 16.2 | 5.7 | 0.912 | 0.94×1.00 |
| delete | cm/zip/row00/icone4 | claro | 0.626 | 0.589 | 21.6 | 6.8 | 0.914 | 1.00×1.00 |
| delete | cmdbar/S9/esvaziar-lixeira | escuro | 0.819 | 0.680 | 17.9 | 8.0 | 0.909 | 0.94×1.00 |
| new | cm/fundo/row03/icone | escuro | 0.983 | 0.906 | 4.8 | 17.1 | 0.986 | 1.00×1.00 |
| new | cm/fundo/row03/icone | claro | 0.984 | 0.906 | 4.4 | 5.8 | 0.988 | 1.00×1.00 |
| view | cmdbar/S9/visualizar | escuro | 0.984 | 1.000 | 8.8 | 5.7 | 0.982 | 1.00×1.00 |
| sort | cm/fundo/row01/icone | escuro | 0.942 | 0.803 | 6.6 | 3.9 | 0.961 | 0.98×1.00 |
| sort | cm/fundo/row01/icone | claro | 0.946 | 0.744 | 6.4 | 5.3 | 0.959 | 0.98×1.00 |

## Nomes e tratamento especial

- `pin-to-quick-access` (alias `pin-to-start`): Fixar no Acesso rápido e Fixar em Iniciar têm os mesmos pixels (cabeça acento, agulha tinta). O `pin` do d4 (alfinete cinza do painel de navegação) é outra arte.
- Para evitar colisão com o d5 (status bar/checkbox), os glifos de menu se chamam `menu-check` (tique do menu), `menu-view-details` (mesma arte do `view` do d4) e `menu-view-large-icons` (monitor com base); os demais `view-*` (`view-extra-large-icons`, `view-medium-icons`, `view-small-icons`, `view-list`, `view-tiles`, `view-content`) não colidem. O `restore` já era o botão de janela: Lixeira = `recycle-restore-all` e `recycle-restore-selected`.
- Duotônicos: `colored:true`, `.svg` (acento #0078D4) e `.dark.svg` (acento #4CC2FF), tinta = `currentColor`; monocromáticos: `currentColor`.
- Máscaras (`<mask>`) para o recorte da seta dentro do disco azul (`open-with`, `extract-all`) e da montanha (`set-as-wallpaper`); passam no `cleanroom_check`.
- `trademark_omitted` (na proveniência): `terminal` (o Explorer mostra o logo do Windows Terminal; desenhado um prompt `>_` genérico numa janela de 3 segmentos). Logotipos de aplicativos mostrados no menu (Bloco de Notas, Fotos, Paint, Clipchamp, Copilot, Meu Telefone como app) **não foram desenhados**: são ícones de aplicativo/tipo de arquivo, não glifos de menu; `ai-actions` é um brilho genérico.

## UNCAPTURED / UNMEASURED (não inventado)

- `dialog-error`, `dialog-info`, `dialog-question`: a referência só mostra ⚠ (renomear/alterar extensão) e a folha com ✕ (Excluir / Esvaziar a Lixeira). `dialog/empty-confirm/icone1` é recorte heurístico (texto), `dialog/rename-exists` não tem ícone.
- `map-drive`, `add-network-location`, `properties`/`settings` **na barra de comandos** do Este Computador: nas capturas (`cmdbar/S9`) a barra com unidade selecionada só tem Novo/recortar/…/Classificar/Visualizar/"…" (e Ejetar no CD); esses botões não aparecem. Os glifos de chave (Propriedades) e engrenagem (Opções) vêm do menu "…" e do menu de contexto, não da barra.
- `give-access-to`, `send-to` (menu clássico "Enviar para"): não existem no menu moderno capturado. `open-with` foi desenhado (menu moderno).
- Submenus Classificar>Mais e Agrupar por: itens sem ícone (só painéis). Visualizar>Mostrar: desenhados os 5 ícones. Submenu Novo: ícones por tipo de arquivo = arte F1/F2 (não aqui).
- Claro: só ctxmenu-moderno e algumas cmdbar/menus; `menu/visualizar/*` claro tem rótulos deslocados (heurística) → usado só o escuro. Hover/pressionado dos itens de menu: não medido.
- 200 %/300 %: não capturado para os menus; os glifos são medidos a 100 % (16 px), sem variantes `@N`.
- Posição do glifo dentro da célula de 16 px do item de menu e o espaçamento texto/ícone: UNMEASURED (centrados em 8,8).
- Cor do `menu-check` além do pico de 1 px (#ABABAB): UNMEASURED; `show-hidden-items` (olho com pálpebra inferior curta) foi lido do recorte escuro.

## Limitações

- Os recortes são bitmaps de 16 px com antialias; o SVG é vetorial com traços em coordenadas de 0,5 px, então SSIM > 0,98 só ocorre nos glifos de retas
  ortogonais (`view-*`, `panel-*`). Glifos com curvas oblíquas finas (`properties` 0,82, `pin-to-quick-access` 0,79, `settings` 0,55,
  `invert-selection` 0,48 com tracejado que o SVG não casa de fase) ficaram **aproximados**; não declaro paridade.
- `invert-selection`/`select-all`: o tracejado do quadro (3 px de traço, 1 de vão) é aproximado por `stroke-dasharray`.
- `dialog-file-delete`: o SSIM baixo (0,67) vem do gradiente/sombra finos da folha; a forma casa (IoU 0,90).

## Reprodução

```sh
/usr/bin/python3 tools/icons/drivers/d6_build_svgs.py     # regrava icons/clean/svg/*.svg
/usr/bin/python3 tools/icons/drivers/d6_compare.py        # precisa de .state/p7/ref (fora do Git); escreve .state/p7/out/d6/
/usr/bin/python3 tools/icons/drivers/d6_fragments.py      # fragmentos (precisa da referência para o sha256)
/usr/bin/python3 tests/icons/test_clean_d6.py             # sem capturas
```
