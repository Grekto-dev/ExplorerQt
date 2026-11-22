#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d4 driver: measured comparison of the hand-drawn F4/F5 glyphs against the VM screenshot crops.

Does NOT trace anything: it renders our SVGs and compares them (SSIM/IoU/MAE/dE via tools/icons/compare.py) with
reference crops that live outside the repository (.state/p7/ref). Writes JSON + side-by-side sheets to
.state/p7/out/d4/ (also outside Git).

  /usr/bin/python3 tools/icons/drivers/d4_compare.py [--only name,name] [--out DIR]
"""
import argparse
import collections
import json
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'icons'))
import compare  # noqa: E402

REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref')
OUT = Path('/home/pedro/win11-explorer-qt/.state/p7/out/d4')
SVG_DIR = REPO / 'icons' / 'clean' / 'svg'

INK = {  # measured ink colours of currentColor (enabled state)
    ('cmd', 'light'): '#555555', ('cmd', 'dark'): '#E0DFDF',
    ('chrome', 'light'): '#1B1B1B', ('chrome', 'dark'): '#FFFFFF',
    ('nav', 'light'): '#8B8B8B', ('nav', 'dark'): '#8B8B8B',
}
DISABLED = 0.36   # measured: dark 100/300 and light 300 disabled glyphs = enabled colour x 0.36 on the background


def R(theme, scale, name, kind='glyph', state='enabled'):
    d = {'dark': 'd', 'light': 'l'}[theme]
    return dict(theme=theme, scale=scale, iid=f'chrome/{name}/{kind}', state=state, region=None)


# icon -> list of reference specs.  tone: cmd|chrome|nav.  dis: disabled state (opacity .36) in that capture.
SPECS = []


def add(icon, tone, refs):
    for r in refs:
        r = dict(r)
        r.update(icon=icon, tone=tone)
        SPECS.append(r)


def glyph_refs(name, kind='glyph', disabled_light=True, disabled_dark300=True, dark100_enabled=True):
    a = R('light', 300, name, kind); a['dis'] = disabled_light
    b = R('dark', 300, name, kind); b['dis'] = disabled_dark300
    c = R('dark', 100, name, kind); c['dis'] = not dark100_enabled
    return [a, b, c]


add('new', 'cmd', glyph_refs('novo', disabled_light=False, disabled_dark300=False))
add('cut', 'cmd', glyph_refs('recortar'))
add('copy', 'cmd', glyph_refs('copiar'))
add('paste', 'cmd', glyph_refs('colar', dark100_enabled=False))   # clipboard empty: the 100% crop is the disabled state
add('rename', 'cmd', glyph_refs('renomear'))
add('share', 'cmd', glyph_refs('compartilhar'))
add('delete', 'cmd', glyph_refs('excluir'))
add('sort', 'cmd', glyph_refs('classificar', disabled_light=False, disabled_dark300=False))
add('panel-details', 'cmd', glyph_refs('detalhes-2', disabled_light=False, disabled_dark300=False))
add('view', 'cmd', [dict(R('light', 300, 'visualizar'), dis=False), dict(R('dark', 100, 'visualizar'), dis=False)])
add('more', 'chrome', [dict(R('light', 300, 'mais-op-es', 'control-tight'), dis=False),
                       dict(R('dark', 300, 'mais-opcoes', 'control-tight'), dis=False),
                       dict(R('dark', 100, 'mais-opcoes', 'control-tight'), dis=False)])
add('see-more', 'chrome', [dict(R('light', 300, 'mais', 'control-tight'), dis=False),
                           dict(R('dark', 300, 'mais', 'control-tight'), dis=False)])
for icon, nm, dis in (('back', 'voltar', True), ('forward', 'avancar', True), ('up', 'ate-icons-ref-alt-seta-para-cima', False),
                      ('refresh', 'atualizar-files-f5', False), ('tab-new', 'adicionar-nova-guia', False),
                      ('tab-close', 'fechar-guia', False)):
    refs = []
    for th, sc in (('light', 300), ('dark', 300), ('dark', 100)):
        r = R(th, sc, nm, 'control-tight')
        r['dis'] = dis if (th, sc) != ('dark', 100) else False
        refs.append(r)
    if icon in ('back', 'forward'):    # dark 100 enabled crop still shows the disabled arrow in this capture
        refs[2]['dis'] = True
    add(icon, 'chrome', refs)
# segments of group/control crops (bbox in the stored crop, found by measuring)
add('chevron-right', 'chrome', [dict(R('dark', 300, 'files-2', 'control-tight'), dis=False, region=(131, 9, 144, 32))])
add('chevron-down', 'cmd', [dict(R('light', 300, 'novo', 'control'), dis=False, region=(218, 70, 233, 78), ink='#616161')])
add('sort-asc', 'chrome', [dict(iid='chrome/header-sort-chevron-row', theme='dark', scale=100, state='normal', dis=False,
                                region=(434, 8, 440, 12), pad=0, ink='#A8A8A8')])
add('expand', 'nav', [dict(iid='chrome/navpane-strip', theme='light', scale=300, state='normal', dis=False,
                           region=(46, 132, 60, 156))])
add('pin', 'nav', [dict(iid='chrome/navpane-strip', theme='light', scale=300, state='normal', dis=False,
                        region=(377, 321, 407, 351), ink='#959FA6')])

_inv = None


def inventory():
    global _inv
    if _inv is None:
        _inv = json.load(open(REF / 'inventory.json'))
    return _inv


def find(iid, theme, scale, state):
    alts = {'chrome/avancar/control-tight': 'chrome/avan-ar/control-tight',
            'chrome/ate-icons-ref-alt-seta-para-cima/control-tight': 'chrome/at-icons-ref-alt-seta-para-cima/control-tight',
            'chrome/mais-opcoes/control-tight': 'chrome/mais-op-es/control-tight'}
    for st in (state, 'normal'):
        for name in (iid, alts.get(iid, iid)):
            for i in inventory():
                if i['id'] == name and i['theme'] == theme and i['scale'] == scale and i['state'] == st:
                    return i
    raise KeyError((iid, theme, scale, state))


def border_bg(im):
    px = im.load()
    w, h = im.size
    cnt = collections.Counter()
    for x in range(w):
        cnt[px[x, 0]] += 1
        cnt[px[x, h - 1]] += 1
    for y in range(h):
        cnt[px[0, y]] += 1
        cnt[px[w - 1, y]] += 1
    c = cnt.most_common(1)[0][0]
    return '#%02X%02X%02X' % c[:3]


def make_svg(src, side_logical, dis):
    """copy of the svg whose viewBox is re-centred so that the canvas side == the crop side in logical px"""
    t = src.read_text(encoding='ascii')
    lo = 8 - side_logical / 2
    t = t.replace('viewBox="0 0 16 16"', 'viewBox="%.4f %.4f %.4f %.4f"' % (lo, lo, side_logical, side_logical), 1)
    if dis:
        t = re.sub(r'(<svg[^>]*>)', r'\1<g opacity="%s">' % DISABLED, t, 1).replace('</svg>', '</g></svg>')
    return t


def svg_for(icon, theme):
    dark = SVG_DIR / f'{icon}.dark.svg'
    return dark if theme == 'dark' and dark.is_file() else SVG_DIR / f'{icon}.svg'


def run_one(spec, outdir, tmp):
    inv = find(spec['iid'], spec['theme'], spec['scale'], spec['state'])
    src = Image.open(REF / inv['file']).convert('RGB')
    if spec.get('region'):
        x0, y0, x1, y1 = spec['region']
        pad = spec.get('pad', 4)
        src = src.crop((max(0, x0 - pad), max(0, y0 - pad), x1 + 1 + pad, y1 + 1 + pad))
    bg = border_bg(src)
    scale = spec['scale'] / 100.0
    side = max(src.size) / scale
    rp = tmp / 'ref.png'
    src.save(rp)
    svg = make_svg(svg_for(spec['icon'], spec['theme']), side, spec['dis'])
    sp = tmp / 'icon.svg'
    sp.write_text(svg, encoding='ascii')
    ink = spec.get('ink') or INK[(spec['tone'], spec['theme'])]
    tag = f"{spec['icon']}__{spec['theme'][0]}{spec['scale']}"
    res = {}
    for mode, align in (('aligned', True), ('placed', False)):
        sheet = outdir / 'sheets' / f'{tag}_{mode}.png'
        r = compare.compare(sp, rp, bg=bg, ref_scale=scale, align=align, ink=ink, sheet=sheet)
        for k in ('ref', 'svg'):
            r.pop(k, None)
        res[mode] = r
    return dict(icon=spec['icon'], theme=spec['theme'], scale=spec['scale'], ref_id=spec['iid'], ref_state=spec['state'],
                ref_sha256=inv['sha256'], disabled_render=spec['dis'], bg=bg, ink=ink, **res)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='')
    ap.add_argument('--out', default=str(OUT))
    a = ap.parse_args(argv)
    outdir = Path(a.out)
    (outdir / 'sheets').mkdir(parents=True, exist_ok=True)
    only = set(filter(None, a.only.split(',')))
    results = []
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        for spec in SPECS:
            if only and spec['icon'] not in only:
                continue
            if not svg_for(spec['icon'], spec['theme']).is_file():
                continue
            try:
                results.append(run_one(spec, outdir, tmp))
            except Exception as e:   # keep going, report
                results.append(dict(icon=spec['icon'], theme=spec['theme'], scale=spec['scale'], error=str(e)))
    (outdir / 'd4_results.json').write_text(json.dumps(results, indent=1))
    print(f"{'icon':14s} {'ref':6s} | aligned ssim  iou  dE  | placed ssim  iou  dE | size_ratio(w,h)  offset(px)")
    for r in results:
        if 'error' in r:
            print(r['icon'], r['theme'], r['scale'], 'ERROR', r['error'])
            continue
        A, P = r['aligned'], r['placed']
        f = lambda m: f"{m['metrics']['ssim']:.3f} {m['metrics']['iou']:.3f} {m['metrics']['delta_e_ink'] if m['metrics']['delta_e_ink'] is not None else -1:5.1f}"
        print(f"{r['icon']:14s} {r['theme'][0]}{r['scale']:<4d} | {f(A)} | {f(P)} | {A['ink_size_ratio']} {A['ink_offset_px']}")


if __name__ == '__main__':
    main()
