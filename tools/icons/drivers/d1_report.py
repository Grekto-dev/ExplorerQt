#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d1: renders docs/fidelity/icons-clean-d1.md (tables) from the comparison results of d1_compare.py (numbers only)."""
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUTDIR = Path('/home/pedro/win11-explorer-qt/.state/p7/out/d1')
DOC = HERE.parents[2] / 'docs' / 'fidelity' / 'icons-clean-d1.md'
rows = [r for r in json.loads((OUTDIR / 'results.json').read_text()) if 'error' not in r]

ORDER = ['folder', 'folder-empty', 'folder-with-items', 'folder-hidden', 'folder-zip', 'desktop', 'downloads', 'documents', 'pictures', 'music',
         'videos', 'favorites', 'folder-contacts', 'folder-saved-games', 'folder-links', 'folder-searches', 'library-documents',
         'library-pictures', 'library-music', 'library-videos']


def cell(r):
    return '%.3f / %.3f / %.1f / %.1f' % (r['ssim'], r['iou'], r['mae'], r['dE_ink'] if r['dE_ink'] is not None else float('nan'))


def pick(icon, theme, scale, view):
    for r in rows:
        if (r['icon'], r['theme'], r['scale'], r['view']) == (icon, theme, scale, view):
            return r
    return None


def table(theme, scale, views, title):
    out = ['### %s' % title, '', 'Each cell: SSIM / IoU / MAE (0-255) / dE76 of the ink core. `-` = no usable reference crop.', '',
           '| icon | ' + ' | '.join('%s (%s px)' % (v, n) for v, n in views) + ' |', '|---|' + '---|' * len(views)]
    for ic in ORDER:
        cs = []
        for v, n in views:
            r = pick(ic, theme, scale, v)
            cs.append(cell(r) if r else '-')
        out.append('| `%s` | ' % ic + ' | '.join(cs) + ' |')
    out.append('')
    return out


def native_table():
    out = ['### Native size check (ink box of the SVG rendered at the physical size vs the reference crop, dark/100)', '',
           '| icon | 16 | 32 | 48 | 96 | 256 |', '|---|---|---|---|---|---|']
    for ic in ORDER:
        cs = []
        for v in ('small', 'content', 'medium', 'large', 'xl'):
            r = pick(ic, 'dark', 100, v)
            cs.append('%sx%s vs %sx%s' % (r['svg_native_ink_px'][0], r['svg_native_ink_px'][1], r['ref_ink_px'][0], r['ref_ink_px'][1]) if r else '-')
        out.append('| `%s` | ' % ic + ' | '.join(cs) + ' |')
    out.append('')
    return out


def agg():
    sel = [r for r in rows if r['view'] in ('xl', 'large') and r['scale'] in (100, 200, 300)]
    import statistics as st
    return (min(r['ssim'] for r in sel), st.median(r['ssim'] for r in sel), len(rows))


lo, med, n = agg()
L = []
L += ['# Ícones clean room F1 (pastas e pastas especiais): relatório de medição (agente d1)', '',
      'Gerado por `tools/icons/drivers/d1_report.py` a partir de `/home/pedro/win11-explorer-qt/.state/p7/out/d1/results.json` '
      '(driver `tools/icons/drivers/d1_compare.py`, que usa `tools/icons/compare.py`). As capturas e as folhas lado a lado '
      '(`out/d1/sheets/*.png`) ficam fora do Git; aqui só números. %d comparações (ícone × tamanho × tema/escala).' % n, '',
      '## Método', '',
      '- SVG escritos à mão por `tools/icons/drivers/d1_draw.py` (primitivas, arcos, cúbicas e gradientes lineares/radiais com coordenadas digitadas; '
      'nenhuma conversão pixel→caminho). A pasta usa um único grupo base (caixa de 224×176 unidades em `translate(16 40)` de um viewBox 256): '
      'costas (aba + borda 4 px), sombra sob a aba, painel frontal com gradiente linear, faixa de brilho de 4 px e faixa inferior de 4 px. '
      'As pastas especiais reaproveitam exatamente o contorno do painel frontal e trocam só cores + emblema.',
      '- Cores por amostragem do recorte 256 px (escuro 300 %): planos de gradiente ajustados por mínimos quadrados (rms < 1 nível na pasta amarela), '
      'pixels isolados (aba, borda, sombra, faixas), em `tools/icons/drivers/d1_styles.json` (gerado por `d1_styles.py` + sobrescritas manuais '
      '`d1_styles_hand.json` para Documentos e Músicas, cujos gradientes não são planos). Claro e escuro são idênticos pixel a pixel (medido), '
      'por isso não há `*.dark.svg`; a pasta oculta é a mesma arte a 50 % de opacidade (alfa 0,50 resolvido pixel a pixel entre capturas clara e escura).',
      '- Geometria da aba/degrau: pontos de borda medidos nas linhas do recorte 256 e curvas ajustadas por busca de pequenos parâmetros '
      '(erro máximo ≈ 1,3 px na aba e 0,7 px no degrau, em unidades de 224×176).',
      '- Variantes: `@16` (pasta 15×13 com borda inferior de 1 px; Documentos/Downloads/Imagens/Músicas/Vídeos/Área de Trabalho são **só o emblema** '
      'a 16 px, como o Windows mostra na lista) e `@32` (barras de 1 px) para a família da pasta; bibliotecas têm `@48` com proporção mais alta. '
      'Não há `@24` (o Explorer não oferece 24 px).',
      '- Métricas: `compare.py` alinha pelas caixas de tinta (esconde erro de tamanho/posição; por isso a tabela de tamanho nativo abaixo), '
      'SSIM em luma (janela 7×7), IoU das máscaras, MAE por canal, ΔE76 do núcleo da tinta. Não há limiar de aceitação: servem para comparar '
      'variantes e acompanhar a evolução, e **nada aqui declara paridade com o Windows**.', '']
L += table('dark', 100, [('small', 16), ('content', 32), ('medium', 48), ('large', 96), ('xl', 256)], 'Escuro, 100 %')
L += table('dark', 300, [('xl', 256)], 'Escuro, 300 % (recorte de 256 px físicos, a melhor referência de detalhe)')
L += table('light', 100, [('small', 16), ('medium', 48), ('xl', 256)], 'Claro, 100 %')
L += table('light', 200, [('small', 16), ('medium', 48), ('large', 96), ('xl', 256)], 'Claro, 200 %')
L += native_table()
L += ['## Leitura', '',
      '- Pasta amarela lisa (`folder`, `folder-empty`, `folder-with-items`, `folder-hidden`): SSIM ≈ 0,99 a 256 px e ≈ 0,96–0,99 a 96 px; '
      'ΔE do núcleo < 0,5; diferença visível só nos cantos/aba (≤ ~1 px). A 32 e 48 px o SSIM cai para ≈ 0,93–0,95 por causa de bordas de '
      '1 px antialiasadas de forma diferente do rasterizador do Windows (o desenho em 16 px é pixel a pixel, mas não é *pixel perfect*).',
      '- Pastas com emblema amarelo (`favorites`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`): SSIM 0,92–0,98 a 256 px; '
      'diferenças nas bordas do emblema e no degradê marrom (dois pontos), ΔE do núcleo ≈ 0,6–1,0.',
      '- Coloridas (`desktop`, `downloads`, `documents`, `pictures`, `music`, `videos`): SSIM 0,94–0,98 a 256 px. `music` (ΔE ≈ 3,8) e `documents` '
      'têm gradientes não planares aproximados à mão e sombra suave do emblema feita com duas cópias opacas (sem desfoque).',
      '- `folder-zip`: zíper desenhado à mão; SSIM 0,86 a 256/96 px e 0,6–0,8 a 16–48 px (os dentes de 1–2 px são o ponto fraco).',
      '- Bibliotecas: 256 px só existe para Documentos (SSIM 0,93); as outras vêm de recortes de 96 px (geometria escalada). A 48 px o Windows usa '
      'linhas mais grossas/placa mais alta que o desenho escalado (SSIM 0,55–0,67): **não replicado**.',
      '- `@16` dos emblemas isolados: SSIM 0,73–0,92 (IoU ≈ 0,69–1,0); `downloads@16` ainda é o pior (IoU 0,69: ponta da seta/espessura).', '',
      '## Não medido / aproximado (UNMEASURED)', '',
      '- `folder-open`: **UNCAPTURED** (pasta aberta nunca foi exercitada). Mesma arte da pasta fechada (é o que o painel de navegação do Win11 usa); '
      'não há métrica específica.',
      '- `shared-folder`: **UNCAPTURED** (nenhuma pasta compartilhada local). Pasta + crachá genérico azul de pessoas, invenção nossa; o atalho da '
      'Área de Trabalho capturado mostra uma pasta comum. Sem métrica.',
      '- `home` (Início, casa laranja/cinza) e `network` (Rede, monitor + globo): referência só a **16 px** (faixa do painel de navegação a 100 %); '
      'tamanhos maiores são o mesmo vetor ampliado, sem medida; sem recorte isolado, não entram nas tabelas.',
      '- `favorites` = pasta de usuário “Favoritos” com estrela; a estrela do “Acesso rápido” do painel de navegação não foi capturada como ícone.',
      '- OneDrive (`onedrive`): **não desenhado** (marca; registrar `trademark_omitted`). Também não desenhados: Lixeira, Este Computador e unidades (d3).',
      '- Estado selecionado/hover: a arte não muda (só o fundo da célula); sem arquivos próprios. 200 %/300 %: os recortes “Extra grandes” continuam em 256 px; '
      'claro a 300 % é UNCAPTURED (`rejected/badview300`).',
      '- `@16` de `folder-zip` e dos demais emblemas foram só conferidos por SSIM/IoU acima, sem comparação em 2×/3× físico.',
      '- Recortes XL a 100 % dos itens de “home” são miniaturas de 20–50 px (ícone ainda não carregado na captura): inutilizáveis, descartados; o '
      'recorte de 300 % foi usado como referência 256 px.',
      '- **Cuidado com as tabelas “Claro, 100 %”** para `favorites`, `folder-contacts`, `folder-saved-games`, `folder-links`, `folder-searches`: '
      'nessa captura clara o Explorer mostrou essas pastas como pasta amarela lisa (sem emblema) a 48 px, então o SSIM baixo (0,5–0,65) mede '
      'o emblema contra uma referência sem emblema, não um erro de desenho; as capturas escuras (100 % e 300 %) mostram os emblemas e são a referência. '
      'O SSIM de 16 px dessas linhas no claro (0,65, MAE 8) também destoa do escuro (0,99) sem causa investigada (recortes de 16 px do claro têm '
      'caixa/antialias diferentes): tratar como não conclusivo.',
      '- Drop-shadow do emblema (Música/Documentos) e halos suaves não têm filtros (SVG limpo, sem `filter`).', '',
      '## Arquivos', '',
      '`icons/clean/svg/*.svg` (54), `icons/clean/fragments/d1.mapping.json`, `d1.provenance.json`, `tools/icons/drivers/d1_*.py`, '
      '`tests/icons/test_clean_d1.py`. Nomes novos propostos (marcados `new:true`): `folder-hidden`, `folder-contacts`, `folder-saved-games`, '
      '`folder-links`, `folder-searches`, `library-documents`, `library-pictures`, `library-music`, `library-videos`.', '']
DOC.write_text('\n'.join(L))
print(DOC, len(L), 'lines;', 'xl/large ssim min %.3f median %.3f' % (lo, med))
