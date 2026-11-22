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


LIGHT_NO_EMBLEM = {'favorites', 'folder-contacts', 'folder-saved-games', 'folder-links', 'folder-searches'}
BASE = json.loads((HERE / 'd1_baseline_leva2.json').read_text())
NAVROWS = json.loads((OUTDIR / 'results_navpane.json').read_text())


def table(theme, scale, views, title):
    out = ['### %s' % title, '', 'Each cell: SSIM / IoU / MAE (0-255) / dE76 of the ink core. `-` = no usable reference crop.', '',
           '| icon | ' + ' | '.join('%s (%s px)' % (v, n) for v, n in views) + ' |', '|---|' + '---|' * len(views)]
    for ic in ORDER:
        cs = []
        for v, n in views:
            r = pick(ic, theme, scale, v)
            cs.append('excl.*' if (theme == 'light' and ic in LIGHT_NO_EMBLEM and r) else (cell(r) if r else '-'))
        out.append('| `%s` | ' % ic + ' | '.join(cs) + ' |')
    out.append('')
    return out


def before_after():
    cols = [('small', 'Escuro 100 % 16 px', 'Escuro, 100 %', 0), ('content', '32 px', 'Escuro, 100 %', 1), ('medium', '48 px', 'Escuro, 100 %', 2),
            ('large', '96 px', 'Escuro, 100 %', 3), ('xl', '256 px (300 %)', 'Escuro, 300 % (recorte de 256 px físicos, a melhor referência de detalhe)', 0)]
    out = ['### Antes → depois da leva 3 (SSIM, escuro; antes = relatório da leva 2)', '', '| icon | ' + ' | '.join(c[1] for c in cols) + ' |', '|---|' + '---|' * len(cols)]
    for ic in ORDER:
        cs = []
        for v, _, sec, k in cols:
            r = pick(ic, 'dark', 300 if v == 'xl' else 100, v)
            old = BASE.get(sec, {}).get(ic, ['-'] * 5)[k]
            o = old.split(' / ')[0] if old not in ('-', '') else '-'
            cs.append('%s → %s' % (o, ('%.3f' % r['ssim']) if r else '-'))
        out.append('| `%s` | ' % ic + ' | '.join(cs) + ' |')
    out.append('')
    return out


def nav_table():
    out = ['### P2 — ícones de 16 px do painel de navegação (100 %, `P2-crops/F5/navpane__*__icone__normal-recolhido`)', '',
           'SSIM / IoU / MAE / dE76 do núcleo. Os recortes escuros repetem os de 16 px da passada 1; os claros são novos.', '',
           '| icon | escuro | claro |', '|---|---|---|']
    for ic in ('home', 'desktop', 'downloads', 'documents', 'pictures', 'music', 'videos'):
        cs = []
        for th in ('dark', 'light'):
            r = [x for x in NAVROWS if x['icon'] == ic and x['theme'] == th]
            cs.append(cell(r[0]) if r else '-')
        out.append('| `%s` | %s | %s |' % ('home@16' if ic == 'home' else ic, cs[0], cs[1]))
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
      'a 16 px, como o Windows mostra na lista) e `@32` (barras de 1 px) para a família da pasta; bibliotecas têm `@48` redesenhado em unidades de pixel (leva 3). '
      'Não há `@24` (o Explorer não oferece 24 px).',
      '- Métricas: `compare.py` alinha pelas caixas de tinta (esconde erro de tamanho/posição; por isso a tabela de tamanho nativo abaixo), '
      'SSIM em luma (janela 7×7), IoU das máscaras, MAE por canal, ΔE76 do núcleo da tinta. Não há limiar de aceitação: servem para comparar '
      'variantes e acompanhar a evolução, e **nada aqui declara paridade com o Windows**.', '']
L += table('dark', 100, [('small', 16), ('content', 32), ('medium', 48), ('large', 96), ('xl', 256)], 'Escuro, 100 %')
L += table('dark', 300, [('xl', 256)], 'Escuro, 300 % (recorte de 256 px físicos, a melhor referência de detalhe)')
L += table('light', 100, [('small', 16), ('medium', 48), ('xl', 256)], 'Claro, 100 %')
L += table('light', 200, [('small', 16), ('medium', 48), ('large', 96), ('xl', 256)], 'Claro, 200 %')
L += before_after()
L += nav_table()
L += native_table()
L += (HERE / 'd1_report_text.md').read_text().split('\n')
DOC.write_text('\n'.join(L))
print(DOC, len(L), 'lines;', 'xl/large ssim min %.3f median %.3f' % (lo, med))
