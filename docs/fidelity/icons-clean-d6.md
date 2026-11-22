# Ícones clean room — D6: menus, barras especiais e diálogos

45 nomes, 71 SVG desenhados à mão; 26 nomes têm dupla `.svg`/`.dark.svg` (25 duotônicos e `send-to-phone`).
A entrega cobre arte, referência e medição, não o acionamento desses comandos no app. Nenhuma captura entra no Git.
Os fragmentos D6 são locais; a regeneração dos arquivos compartilhados foi validada apenas em scratch.

## Resultados D6 (referência escura principal)

Faixas descritivas de **SSIM aligned**, com três casas: ≥ 0,900; 0,800 ≤ SSIM < 0,900; < 0,800. A classificação usa
os valores antes da formatação. Não são critérios de aceitação nem prova de paridade. Não se misturam temas
ou referências secundárias para escolher a melhor pontuação.

- **≥ 0,900 — 30:** `add-to-favorites` (0,947), `compress-to-zip` (0,940), `copy-as-path` (0,931), `eject` (0,961), `menu-chevron-right` (0,942), `menu-view-details` (0,984), `menu-view-large-icons` (0,961), `open-file-location` (0,905), `open-in-new-tab` (0,970), `open-in-new-window` (0,964), `open-with` (0,943), `panel-nav` (0,977), `panel-preview` (0,976), `recycle-empty` (0,917), `recycle-restore-all` (0,933), `recycle-restore-selected` (0,950), `select-none` (0,951), `send-to-phone` (0,977), `set-as-wallpaper` (0,922), `show-file-extensions` (0,981), `show-hidden-items` (0,913), `show-item-checkboxes` (0,917), `show-more-options` (0,910), `view-compact` (0,938), `view-content` (0,970), `view-extra-large-icons` (0,946), `view-list` (0,984), `view-medium-icons` (0,968), `view-small-icons` (0,984), `view-tiles` (0,969).
- **[0,800; 0,900) — 10:** `ai-actions` (0,832), `dialog-warning` (0,845), `extract-all` (0,867), `group-by` (0,899), `menu-check` (0,869), `properties` (0,820), `radio-bullet` (0,810), `rotate-left` (0,843), `rotate-right` (0,844), `select-all` (0,860).
- **< 0,800 — 5:** `dialog-file-delete` (0,665), `invert-selection` (0,485), `pin-to-quick-access` (0,791), `settings` (0,552), `terminal` (0,134).

## Método e limites

`tools/icons/drivers/d6_compare.py` renderiza a 100% (1 unidade = 1 px) com o `viewBox` centrado no recorte.
**Aligned** compara as caixas de tinta depois de alinhá-las e redimensioná-las; **placed** usa o mesmo recorte
sem esse alinhamento. O centro do recorte não é uma origem de controle verificada: `placed` não comprova
posição na UI, tamanho da célula ou espaçamento do texto. SSIM mede luma (janela 7×7), IoU mede a sobreposição
das máscaras, MAE é a média RGB (0–255) e ΔE76 compara o núcleo da tinta. O tamanho relativo e o deslocamento
ficam no JSON. Não se usaram traçados de bitmap, arquivos do Windows ou caminhos de outros temas.

- **Esvaziar a Lixeira:** `recycle-empty` na **barra da Lixeira** (escuro, `cmdbar/S9/esvaziar-lixeira`) mede
  **0,917 aligned / 0,897 placed**; `delete` D4 no mesmo recorte mede 0,819 / 0,909. A tampa do desenho D6 é
  de 16 px, com a linha em y=2,5; a de D4 é de 15,3 px em y=3. Já o recorte de **Excluir no menu** do ZIP não
  é outra captura de Esvaziar: `recycle-empty` comparado com ele dá 0,918 / 0,901 no escuro e 0,699 / 0,907
  no claro. Não há medida da barra da Lixeira no claro.
- **`pin-to-start`** é alias do mesmo SVG de `pin-to-quick-access`. Não torna as ações equivalentes e não
  afirma que os bitmaps das duas linhas são idênticos. O `pin` da navegação tem outra arte.
- **Diálogos:** triângulo ⚠ de 28×28 em `viewBox` 32; folha com cruz de 32×36 em `viewBox` 36.
  Não medimos posição numa célula de 32 px. `dialog-file-delete`: SSIM aligned 0,665, embora IoU seja 0,902.
- Sem medidas de 200%/300%, hover ou pressionado para menus; não há SVG `@N` D6. `dialog-error`,
  `dialog-info`, `dialog-question`, `map-drive`, `add-network-location`, `give-access-to` e `send-to` não
  têm referência utilizável no contexto deste estudo. O ícone de Propriedades vem do menu, não da barra
  de unidade. Classificar > Mais / Agrupar por foram capturados como painéis, sem glifos próprios a desenhar.
- As máscaras de `open-with`, `extract-all` e `set-as-wallpaper` fazem recortes internos; os duotônicos usam
  `currentColor` para a tinta e, em geral, #0078D4/#4CC2FF para o acento. `send-to-phone` usa #636363/#8BD3E4.

## Terminal: omissão da marca

A folha lado a lado (referência, D6 anterior e D6 atual a 16 px, nos dois temas) mostra a faixa superior de
três segmentos no Windows Terminal e no desenho anterior. A versão nova elimina **a faixa inteira**, usa
um contorno contínuo, corpo azul-escuro e cursor verde junto ao prompt genérico `>_`. As cores são decisão
de desenho; `trademark_omitted` registra a omissão. A distinção visual prevalece sobre SSIM.

No desenho **anterior** (`b9233a45bb260d4a9a4c83bb0765ce87a4f94e1d`), no recorte escuro da pasta de 24×18,
o centro da tinta do SVG estava 1 px acima do centro da referência. Mover a janela de recorte **1 px para
baixo no mesmo quadro** (mesmo tamanho e mesmo SVG) zerou esse desvio e elevou `placed` de **0,582 a 0,946**.
Variar o limiar de tinta em 8/16/24/32 não alterou o SSIM `placed` de nenhuma dessas duas posições. O 1 px
explica o `placed` baixo **no recorte antigo**, não um erro de posição na UI nem de limiar. A tabela abaixo
mantém os recortes originais para a arte nova; não usa o recorte deslocado para melhorar a nota.

## Diagnóstico D4: mesmos recortes e método, duas revisões

As quatro variantes de `cut`/`share` usadas no relatório D6 original (`b9233a45bb260d4a9a4c83bb0765ce87a4f94e1d`)
são byte a byte as de D4 `28fb9655695d655fbeaca581e98edc63cac10364`. A arte D4 atual é
`1d61cc610ff7e866b7e2da12594c51e090520cde`, com os mesmos bytes na base integrada
`c9e095ea7c91823be2e18a35c04261b1e0fbff0a`. D6 não redesenhou esses arquivos. A comparação abaixo troca
apenas os SVGs: os UIDs, hashes, recortes, fundos e modos de medição são os mesmos para cada par de linhas.

| Ícone | Recorte de menu | Tema | Aligned anterior | Aligned atual | Placed anterior | Placed atual |
| --- | --- | --- | --- | --- | --- | --- |
| `cut` | `cm/zip/row00/icone0` | escuro | 0,796 | 0,918 | 0,874 | 0,934 |
| `cut` | `cm/zip/row00/icone0` | claro | 0,808 | 0,921 | 0,879 | 0,937 |
| `share` | `cm/zip/row00/icone3` | escuro | 0,571 | 0,876 | 0,777 | 0,608 |
| `share` | `cm/zip/row00/icone3` | claro | 0,556 | 0,856 | 0,773 | 0,599 |
| `share` | `cm/zip/row07/icone` | escuro | 0,570 | 0,874 | 0,777 | 0,607 |
| `share` | `cm/png/row06/icone` | escuro | 0,570 | 0,874 | 0,777 | 0,607 |

`cut` melhorou em SSIM nos dois modos no menu do ZIP, ainda que o IoU alinhado tenha caído. `share` melhorou
em `aligned`, mas piorou em `placed` no menu (sem origem independente). Isso não equivale a uma piora na
barra de comandos: em `d4_native.py`, na célula indicada por UIA de `cmdbar/S7/{recortar,compartilhar}`
(estado `ctx-pass2-txt`, sem alinhamento de tinta), os mesmos recortes dão:

| Ícone | Tema | SSIM nativo anterior | SSIM nativo atual | IoU nativo anterior | IoU nativo atual |
| --- | --- | --- | --- | --- | --- |
| `cut` | claro | 0,835 | 0,920 | 0,786 | 0,735 |
| `cut` | escuro | 0,827 | 0,915 | 0,802 | 0,737 |
| `share` | claro | 0,554 | 0,931 | 0,496 | 0,867 |
| `share` | escuro | 0,565 | 0,941 | 0,478 | 0,867 |

## Proveniência e verificação

Em cada dupla, `refs[0]` = `notes.primary_ref_uid`; `ref_sha256` é o do **mesmo registro**. Das 26 duplas,
23 têm primário claro direto e as 26 têm primário escuro direto. `eject`, `recycle-restore-all` e
`recycle-restore-selected` não têm recorte claro utilizável; os claros registram `derived_from_theme: dark`
e não recebem métricas claras. A variante SVG continua obrigatória. Os diálogos também não têm recorte claro,
mas usam um único desenho. Nas três capturas claras de painéis (*Visualizar*, *Mostrar*, *Mais opções*),
os rótulos foram conferidos no painel; 20 recortes de glifo usam a caixa local no PNG em vez dos rótulos
heurísticos deslocados. Quando um deles é primário, `notes.primary_ref_box_in_crop` identifica o subrecorte,
e o SHA é do painel original, não do PNG temporário gerado pelo driver.

A auditoria fez a ligação UID → caminho e SHA em `inventory.pass2.json` → PNG → caixa no quadro do
`manifest.pass2.json`: 71 entradas D6, 105 PNGs de origem e 28 quadros completos. Recalculou hashes dos dois
arquivos e comparou pixels dos recortes e dos 20 subrecortes com seus quadros. Entradas antigas em inventários
de teste repetiam alguns UIDs/hashes/geometrias sob caminhos não mais presentes; só os arquivos canônicos
existentes da Passada 2 foram usados. O `cleanroom_check --require-refs` complementa isso, não audita o vínculo
por si só: com o mapping/proveniência regenerados em scratch, verificou 284 SVG, sem problemas.

O driver validou 54 alvos, 125 medições e 250 folhas únicas (sem erros); `--no-sheets` mantém os dois modos no
JSON. `--only` desconhecido, inventário vazio, arquivo ausente/inválido, zero medições e cobertura parcial
retornam falha, mesmo quando há medições válidas de outros alvos ou temas. Não se usa o SVG claro como
substituto da variante escura obrigatória.

```sh
/usr/bin/python3 tests/icons/test_clean_d6.py -v
/usr/bin/python3 tools/icons/drivers/d6_compare.py --out "$TMPDIR/d6-medicoes"
/usr/bin/python3 tools/icons/drivers/d6_fragments.py   # regrava apenas os fragmentos D6; usa as referências externas
```

## Tabelas de medições (100%)

`cm/` abrevia `ctxmenu-moderno/`. A tabela inclui referências secundárias, e o JSON do driver contém
os UIDs/sha256, as caixas de painel quando aplicáveis e os caminhos das folhas.

### D6

| Ícone | Referência | Tema | SSIM aligned | IoU aligned | MAE aligned | ΔE aligned | SSIM placed | IoU placed |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `open-in-new-tab` | `cm/folder/row03/icone` | escuro | 0,970 | 0,919 | 8,5 | 4,6 | 0,970 | 0,919 |
| `open-in-new-tab` | `cm/zip/row04/icone` | escuro | 0,970 | 0,919 | 8,5 | 4,6 | 0,970 | 0,919 |
| `open-in-new-tab` | `cm/zip/row04/icone` | claro | 0,971 | 0,919 | 7,9 | 33,2 | 0,971 | 0,919 |
| `open-in-new-window` | `cm/folder/row04/icone` | escuro | 0,964 | 0,956 | 5,4 | 2,7 | 0,959 | 0,956 |
| `open-in-new-window` | `cm/zip/row05/icone` | escuro | 0,964 | 0,956 | 5,2 | 2,1 | 0,959 | 0,956 |
| `open-in-new-window` | `cm/zip/row05/icone` | claro | 0,965 | 0,956 | 5,0 | 1,4 | 0,959 | 0,956 |
| `show-more-options` | `cm/folder/row11/icone` | escuro | 0,910 | 0,841 | 8,7 | 2,9 | 0,936 | 0,841 |
| `show-more-options` | `cm/folder/row11/icone` | claro | 0,915 | 0,841 | 8,2 | 1,1 | 0,937 | 0,841 |
| `show-more-options` | `cm/png/row19/icone` | escuro | 0,910 | 0,841 | 8,7 | 2,9 | 0,936 | 0,841 |
| `pin-to-quick-access` | `cm/folder/row05/icone` | escuro | 0,791 | 0,698 | 9,7 | 1,8 | 0,821 | 0,716 |
| `pin-to-quick-access` | `cm/folder/row05/icone` | claro | 0,795 | 0,719 | 10,0 | 2,4 | 0,818 | 0,719 |
| `pin-to-quick-access` | `cm/folder/row06/icone` | escuro | 0,791 | 0,698 | 9,6 | 1,8 | 0,821 | 0,716 |
| `compress-to-zip` | `cm/folder/row07/icone` | escuro | 0,940 | 0,919 | 7,4 | 5,6 | 0,950 | 0,919 |
| `compress-to-zip` | `cm/folder/row07/icone` | claro | 0,943 | 0,908 | 7,1 | 6,2 | 0,952 | 0,908 |
| `compress-to-zip` | `cm/zip/row11/icone` | escuro | 0,940 | 0,919 | 7,4 | 5,6 | 0,950 | 0,919 |
| `copy-as-path` | `cm/folder/row08/icone` | escuro | 0,931 | 0,859 | 9,2 | 5,6 | 0,949 | 0,859 |
| `copy-as-path` | `cm/folder/row08/icone` | claro | 0,932 | 0,850 | 7,5 | 1,5 | 0,953 | 0,850 |
| `copy-as-path` | `cm/png/row12/icone` | escuro | 0,931 | 0,859 | 9,2 | 5,6 | 0,949 | 0,859 |
| `properties` | `cm/folder/row09/icone` | escuro | 0,820 | 0,738 | 11,1 | 3,6 | 0,894 | 0,738 |
| `properties` | `cm/folder/row09/icone` | claro | 0,822 | 0,709 | 10,3 | 4,0 | 0,895 | 0,709 |
| `properties` | `cm/fundo/row04/icone` | escuro | 0,820 | 0,738 | 11,1 | 3,6 | 0,894 | 0,738 |
| `terminal` | `cm/folder/row10/icone` | escuro | 0,134 | 0,337 | 38,2 | 15,3 | 0,116 | 0,178 |
| `terminal` | `cm/folder/row10/icone` | claro | 0,546 | 0,921 | 36,3 | 9,6 | 0,651 | 0,921 |
| `terminal` | `cm/fundo/row05/icone` | escuro | 0,134 | 0,337 | 38,2 | 15,3 | 0,116 | 0,178 |
| `open-with` | `cm/png/row03/icone` | escuro | 0,943 | 0,912 | 8,4 | 3,2 | 0,960 | 0,912 |
| `open-with` | `cm/png/row03/icone` | claro | 0,959 | 0,946 | 7,5 | 2,2 | 0,967 | 0,946 |
| `open-with` | `cm/lnk/row03/icone` | escuro | 0,943 | 0,912 | 8,4 | 3,2 | 0,960 | 0,912 |
| `send-to-phone` | `cm/zip/row06/marcador` | escuro | 0,977 | 0,840 | 5,8 | 5,4 | 0,971 | 0,840 |
| `send-to-phone` | `cm/zip/row06/marcador` | claro | 0,977 | 0,776 | 5,6 | 4,6 | 0,964 | 0,776 |
| `send-to-phone` | `cm/lnk/row04/marcador` | escuro | 0,977 | 0,840 | 5,8 | 5,4 | 0,971 | 0,840 |
| `open-file-location` | `cm/lnk/row06/icone` | escuro | 0,905 | 0,857 | 10,4 | 3,9 | 0,926 | 0,857 |
| `open-file-location` | `cm/lnk/row06/icone` | claro | 0,908 | 0,846 | 9,5 | 6,6 | 0,927 | 0,846 |
| `add-to-favorites` | `cm/zip/row10/icone` | escuro | 0,947 | 0,860 | 4,8 | 1,9 | 0,963 | 0,857 |
| `add-to-favorites` | `cm/zip/row10/icone` | claro | 0,948 | 0,903 | 5,1 | 1,2 | 0,962 | 0,902 |
| `add-to-favorites` | `cm/png/row10/icone` | escuro | 0,947 | 0,860 | 4,8 | 1,9 | 0,963 | 0,857 |
| `extract-all` | `cm/zip/row08/icone` | escuro | 0,867 | 0,779 | 14,9 | 4,5 | 0,706 | 0,649 |
| `extract-all` | `cm/zip/row08/icone` | claro | 0,876 | 0,819 | 13,8 | 3,1 | 0,724 | 0,671 |
| `extract-all` | `cmdbar/S7/extrair-tudo` | escuro | 0,872 | 0,785 | 16,2 | 4,5 | 0,707 | 0,655 |
| `extract-all` | `cmdbar/S7/extrair-tudo` | claro | 0,876 | 0,819 | 14,0 | 2,5 | 0,725 | 0,671 |
| `ai-actions` | `cm/png/row04/icone` | escuro | 0,832 | 0,768 | 8,4 | 4,6 | 0,883 | 0,766 |
| `ai-actions` | `cm/png/row04/icone` | claro | 0,850 | 0,745 | 8,2 | 3,5 | 0,887 | 0,761 |
| `set-as-wallpaper` | `cm/png/row07/icone` | escuro | 0,922 | 0,910 | 10,9 | 2,2 | 0,926 | 0,910 |
| `set-as-wallpaper` | `cm/png/row07/icone` | claro | 0,923 | 0,903 | 10,7 | 1,7 | 0,928 | 0,903 |
| `set-as-wallpaper` | `cmdbar/S7/definir-como-fundo-de-tela` | escuro | 0,922 | 0,910 | 12,1 | 2,0 | 0,925 | 0,910 |
| `rotate-right` | `cm/png/row08/icone` | escuro | 0,844 | 0,824 | 10,1 | 1,8 | 0,896 | 0,824 |
| `rotate-right` | `cm/png/row08/icone` | claro | 0,858 | 0,833 | 9,6 | 5,5 | 0,901 | 0,833 |
| `rotate-right` | `cmdbar/S7/girar-para-a-direita` | escuro | 0,844 | 0,824 | 11,2 | 1,7 | 0,895 | 0,824 |
| `rotate-left` | `cm/png/row09/icone` | escuro | 0,843 | 0,824 | 10,2 | 1,9 | 0,896 | 0,824 |
| `rotate-left` | `cm/png/row09/icone` | claro | 0,857 | 0,847 | 9,6 | 5,2 | 0,901 | 0,847 |
| `rotate-left` | `cmdbar/S7/girar-para-a-esquerda` | escuro | 0,843 | 0,824 | 11,4 | 1,5 | 0,895 | 0,824 |
| `group-by` | `cm/fundo/row02/icone` | escuro | 0,899 | 0,875 | 9,2 | 7,5 | 0,933 | 0,875 |
| `group-by` | `cm/fundo/row02/icone` | claro | 0,914 | 0,848 | 9,0 | 2,9 | 0,940 | 0,875 |
| `recycle-empty` | `cmdbar/S9/esvaziar-lixeira` | escuro | 0,917 | 0,848 | 11,9 | 6,3 | 0,897 | 0,848 |
| `recycle-empty` | `cm/zip/row00/icone4` | escuro | 0,918 | 0,856 | 10,7 | 4,1 | 0,901 | 0,856 |
| `recycle-empty` | `cm/zip/row00/icone4` | claro | 0,699 | 0,617 | 17,8 | 7,4 | 0,907 | 0,863 |
| `view-extra-large-icons` | `menu/visualizar/icones-extra-grandes/icone` | escuro | 0,946 | 0,903 | 6,5 | 4,6 | 0,945 | 0,903 |
| `view-extra-large-icons` | `menu/visualizar/panel` | claro | 0,950 | 0,903 | 6,0 | 4,9 | 0,946 | 0,903 |
| `menu-view-large-icons` | `menu/visualizar/icones-grandes/icone` | escuro | 0,961 | 0,929 | 6,6 | 4,2 | 0,965 | 0,929 |
| `menu-view-large-icons` | `menu/visualizar/panel` | claro | 0,963 | 0,929 | 6,1 | 4,7 | 0,312 | 0,227 |
| `view-medium-icons` | `menu/visualizar/icones-medios/icone` | escuro | 0,968 | 0,889 | 8,2 | 4,3 | 0,964 | 0,889 |
| `view-medium-icons` | `menu/visualizar/panel` | claro | 0,967 | 0,923 | 7,6 | 5,4 | 0,397 | 0,351 |
| `view-small-icons` | `menu/visualizar/icones-pequenos/icone` | escuro | 0,984 | 1,000 | 6,1 | 0,8 | 0,985 | 1,000 |
| `view-small-icons` | `menu/visualizar/panel` | claro | 0,986 | 1,000 | 5,4 | 1,4 | 0,986 | 1,000 |
| `view-list` | `menu/visualizar/lista/icone` | escuro | 0,984 | 1,000 | 7,1 | 4,4 | 0,983 | 1,000 |
| `view-list` | `menu/visualizar/panel` | claro | 0,985 | 1,000 | 6,7 | 4,7 | 0,983 | 1,000 |
| `menu-view-details` | `menu/visualizar/detalhes/icone` | escuro | 0,984 | 1,000 | 7,8 | 5,2 | 0,983 | 1,000 |
| `menu-view-details` | `menu/visualizar/panel` | claro | 0,985 | 1,000 | 7,2 | 5,4 | 0,983 | 1,000 |
| `view-tiles` | `menu/visualizar/blocos/icone` | escuro | 0,969 | 0,968 | 7,4 | 0,6 | 0,969 | 1,000 |
| `view-tiles` | `menu/visualizar/panel` | claro | 0,969 | 0,968 | 6,8 | 1,6 | 0,970 | 1,000 |
| `view-content` | `menu/visualizar/conteudo/icone` | escuro | 0,970 | 0,840 | 7,9 | 3,9 | 0,972 | 0,887 |
| `view-content` | `menu/visualizar/panel` | claro | 0,968 | 0,863 | 7,6 | 5,3 | 0,970 | 1,000 |
| `panel-preview` | `menu/visualizar/painel-visualizacao/icone` | escuro | 0,976 | 0,889 | 4,7 | 3,8 | 0,981 | 0,889 |
| `panel-preview` | `menu/visualizar/panel` | claro | 0,977 | 0,865 | 4,6 | 5,7 | 0,981 | 0,865 |
| `panel-nav` | `menu/visualizar/mostrar/painel-navegacao/icone` | escuro | 0,977 | 0,889 | 4,7 | 3,6 | 0,981 | 0,889 |
| `panel-nav` | `menu/visualizar/mostrar/panel` | claro | 0,977 | 0,865 | 4,6 | 5,1 | 0,981 | 0,865 |
| `view-compact` | `menu/visualizar/mostrar/exibicao-compacta/icone` | escuro | 0,938 | 0,900 | 6,1 | 4,8 | 0,967 | 1,000 |
| `view-compact` | `menu/visualizar/mostrar/panel` | claro | 0,944 | 0,875 | 6,0 | 2,3 | 0,966 | 1,000 |
| `show-item-checkboxes` | `menu/visualizar/mostrar/caixas-selecao/icone` | escuro | 0,917 | 0,954 | 8,9 | 3,2 | 0,768 | 0,747 |
| `show-item-checkboxes` | `menu/visualizar/mostrar/panel` | claro | 0,785 | 0,931 | 11,8 | 6,1 | 0,729 | 0,735 |
| `show-file-extensions` | `menu/visualizar/mostrar/extensoes-nomes/icone` | escuro | 0,981 | 0,938 | 6,1 | 5,1 | 0,980 | 0,938 |
| `show-file-extensions` | `menu/visualizar/mostrar/panel` | claro | 0,982 | 0,894 | 5,6 | 41,9 | 0,980 | 0,884 |
| `show-hidden-items` | `menu/visualizar/mostrar/itens-ocultos/icone` | escuro | 0,913 | 0,789 | 7,8 | 3,4 | 0,929 | 0,806 |
| `show-hidden-items` | `menu/visualizar/mostrar/panel` | claro | 0,922 | 0,784 | 7,0 | 2,4 | 0,933 | 0,806 |
| `select-all` | `menu/mais-opcoes/selecionar-tudo/icone` | escuro | 0,860 | 0,896 | 14,6 | 5,1 | 0,804 | 0,883 |
| `select-all` | `menu/mais-opcoes/panel` | claro | 0,913 | 0,871 | 13,5 | 2,2 | 0,845 | 0,865 |
| `select-none` | `menu/mais-opcoes/limpar-selecao/icone` | escuro | 0,951 | 0,833 | 9,9 | 6,0 | 0,954 | 0,833 |
| `select-none` | `menu/mais-opcoes/panel` | claro | 0,950 | 0,833 | 9,5 | 6,8 | 0,953 | 0,833 |
| `invert-selection` | `menu/mais-opcoes/inverter-selecao/icone` | escuro | 0,485 | 0,587 | 26,3 | 2,6 | 0,650 | 0,581 |
| `invert-selection` | `menu/mais-opcoes/panel` | claro | 0,597 | 0,581 | 24,1 | 2,1 | 0,706 | 0,581 |
| `settings` | `menu/mais-opcoes/opcoes/icone` | escuro | 0,552 | 0,595 | 28,8 | 2,9 | 0,645 | 0,605 |
| `settings` | `menu/mais-opcoes/panel` | claro | 0,610 | 0,569 | 25,6 | 7,2 | 0,673 | 0,571 |
| `radio-bullet` | `menu/classificar/nome/marcador` | escuro | 0,810 | 0,750 | 18,3 | 3,5 | 0,741 | 0,750 |
| `radio-bullet` | `menu/classificar/nome/marcador` | claro | 0,978 | 1,000 | 7,2 | 2,9 | 0,668 | 0,500 |
| `menu-check` | `menu/visualizar/mostrar/painel-navegacao/marcador` | escuro | 0,869 | 0,818 | 6,1 | 4,3 | 0,807 | 0,682 |
| `menu-check` | `menu/visualizar/mostrar/panel` | claro | 0,869 | 0,783 | 7,2 | 17,4 | 0,834 | 0,625 |
| `menu-chevron-right` | `cm/zip/row03/chevron` | escuro | 0,942 | 0,909 | 5,2 | 11,4 | 0,950 | 0,909 |
| `menu-chevron-right` | `cm/zip/row03/chevron` | claro | 0,689 | 1,000 | 10,2 | 10,4 | 0,489 | 0,357 |
| `menu-chevron-right` | `menu/classificar/mais/chevron` | escuro | 0,942 | 0,909 | 5,5 | 11,5 | 0,950 | 0,909 |
| `recycle-restore-all` | `cmdbar/S9/restaurar-todos-os-itens` | escuro | 0,933 | 0,788 | 10,6 | 5,6 | 0,914 | 0,778 |
| `recycle-restore-selected` | `cmdbar/S9/restaurar-os-itens-selecionados` | escuro | 0,950 | 0,793 | 4,9 | 4,6 | 0,973 | 0,890 |
| `eject` | `cmdbar/S9/ejetar` | escuro | 0,961 | 0,941 | 5,8 | 4,0 | 0,967 | 0,941 |
| `dialog-warning` | `dialog/rename-ext/icone0` | escuro | 0,845 | 0,998 | 6,1 | 2,7 | 0,866 | 0,951 |
| `dialog-file-delete` | `dialog/delperm/icone0` | escuro | 0,665 | 0,902 | 21,1 | 1,4 | 0,664 | 0,902 |
| `dialog-file-delete` | `dialog/empty-confirm/icone0` | escuro | 0,665 | 0,902 | 21,1 | 1,4 | 0,664 | 0,902 |

### Arte D4 reutilizada, na revisão atual

| Ícone | Referência | Tema | SSIM aligned | IoU aligned | MAE aligned | ΔE aligned | SSIM placed | IoU placed |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `panel-details` | `menu/visualizar/painel-detalhes/icone` | escuro | 0,884 | 0,779 | 7,7 | 3,7 | 0,938 | 0,779 |
| `panel-details` | `menu/visualizar/panel` | claro | 0,884 | 0,787 | 7,8 | 5,5 | 0,938 | 0,787 |
| `cut` | `cm/zip/row00/icone0` | escuro | 0,918 | 0,753 | 6,9 | 0,9 | 0,934 | 0,774 |
| `cut` | `cm/zip/row00/icone0` | claro | 0,921 | 0,755 | 6,6 | 1,9 | 0,937 | 0,812 |
| `copy` | `cm/zip/row00/icone1` | escuro | 0,884 | 0,786 | 7,7 | 4,7 | 0,887 | 0,824 |
| `copy` | `cm/zip/row00/icone1` | claro | 0,909 | 0,792 | 7,5 | 7,1 | 0,903 | 0,792 |
| `rename` | `cm/zip/row00/icone2` | escuro | 0,940 | 0,792 | 9,2 | 5,3 | 0,932 | 0,792 |
| `rename` | `cm/zip/row00/icone2` | claro | 0,933 | 0,785 | 9,2 | 9,2 | 0,926 | 0,785 |
| `share` | `cm/zip/row00/icone3` | escuro | 0,876 | 0,800 | 9,9 | 4,6 | 0,608 | 0,493 |
| `share` | `cm/zip/row00/icone3` | claro | 0,856 | 0,800 | 9,9 | 5,1 | 0,599 | 0,493 |
| `share` | `cm/zip/row07/icone` | escuro | 0,874 | 0,800 | 9,8 | 4,7 | 0,607 | 0,493 |
| `share` | `cm/png/row06/icone` | escuro | 0,874 | 0,800 | 9,8 | 4,7 | 0,607 | 0,493 |
| `delete` | `cm/zip/row00/icone4` | escuro | 0,822 | 0,678 | 16,2 | 5,7 | 0,912 | 0,735 |
| `delete` | `cm/zip/row00/icone4` | claro | 0,626 | 0,589 | 21,6 | 6,8 | 0,914 | 0,781 |
| `delete` | `cmdbar/S9/esvaziar-lixeira` | escuro | 0,819 | 0,680 | 17,9 | 8,0 | 0,909 | 0,703 |
| `new` | `cm/fundo/row03/icone` | escuro | 0,983 | 0,906 | 4,8 | 17,1 | 0,694 | 0,547 |
| `new` | `cm/fundo/row03/icone` | claro | 0,984 | 0,906 | 4,4 | 5,8 | 0,697 | 0,553 |
| `view` | `cmdbar/S9/visualizar` | escuro | 0,984 | 1,000 | 8,8 | 5,7 | 0,982 | 1,000 |
| `view` | `cmdbar/S7/visualizar` | claro | 0,984 | 1,000 | 7,4 | 5,7 | 0,983 | 1,000 |
| `sort` | `cm/fundo/row01/icone` | escuro | 0,942 | 0,803 | 6,6 | 3,9 | 0,961 | 0,824 |
| `sort` | `cm/fundo/row01/icone` | claro | 0,946 | 0,744 | 6,4 | 5,3 | 0,959 | 0,897 |
