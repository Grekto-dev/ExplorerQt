#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d1: writes icons/clean/fragments/d1.{mapping,provenance}.json from the SVGs present in icons/clean/svg
(only the files of this family) and the reference inventory (sha256 of the principal crop; the crops are not copied)."""
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SVG = ROOT / 'icons' / 'clean' / 'svg'
FR = ROOT / 'icons' / 'clean' / 'fragments'
REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref')
INV = json.loads((REF / 'inventory.json').read_text())
ST = json.loads((HERE / 'd1_styles.json').read_text())
DATE = '2026-11-21'
USER_REF = Path('/home/pedro/win11-explorer-qt/.state/p8/user/1-folder-reference.png')
# yellow-folder family: the bottom lip of the SCALABLE art follows the user's reference picture (2026-11-23); the VM crops show a darker
# gold lip (#E4A728, dE 13-22 away). The @16/@32 art keeps the VM lip (their only evidence).
YELLOW = {'folder', 'folder-open', 'folder-empty', 'folder-with-items', 'folder-zip', 'folder-hidden', 'favorites', 'folder-contacts',
          'folder-saved-games', 'folder-links', 'folder-searches', 'shared-folder'}

NAMES = ['folder', 'folder-open', 'folder-empty', 'folder-with-items', 'folder-zip', 'folder-hidden', 'desktop', 'downloads', 'documents',
         'pictures', 'music', 'videos', 'favorites', 'folder-contacts', 'folder-saved-games', 'folder-links', 'folder-searches',
         'shared-folder', 'home', 'library-documents', 'library-pictures', 'library-music', 'library-videos']
NEW = {'folder-hidden', 'folder-contacts', 'folder-saved-games', 'folder-links', 'folder-searches', 'library-documents', 'library-pictures',
       'library-music', 'library-videos'}
ALIASES = {'folder-hidden': [], 'folder-contacts': ['folder-contact'], 'folder-saved-games': ['folder-games'], 'folder-links': [],
           'folder-searches': ['folder-saved-searches'], 'library-documents': [], 'library-pictures': [], 'library-music': [], 'library-videos': []}
REFID = {
    'folder': 'shell/folder/empty', 'folder-open': 'shell/folder/empty', 'folder-empty': 'shell/folder/empty',
    'folder-with-items': 'shell/folder/many', 'folder-zip': 'shell/folder/folder-zip.zip', 'folder-hidden': 'shell/folder/hidden-folder',
    'desktop': 'shell/home/area-de-trabalho', 'downloads': 'shell/home/downloads', 'documents': 'shell/home/documentos',
    'pictures': 'shell/home/imagens', 'music': 'shell/home/musicas', 'videos': 'shell/home/videos', 'favorites': 'shell/home/favorites',
    'folder-contacts': 'shell/home/contatos', 'folder-saved-games': 'shell/home/jogos-salvos', 'folder-links': 'shell/home/links',
    'folder-searches': 'shell/home/pesquisas', 'library-documents': 'shell/libraries/documentos', 'library-pictures': 'shell/libraries/imagens',
    'library-music': 'shell/libraries/musicas', 'library-videos': 'shell/libraries/videos',
}
NOTES = {
    'folder': 'folder art in 224x176 units placed at translate(16 40) of a 256 box. Measured on the 256 px crop (dark/300): tab (back) '
              '#FEBE17->#F6B71E horizontal, rim 4 px #F6B71E, shadow under the tab to #D9A318, front panel linear gradient '
              '#FFEAAA (top-left) -> #FFC834 (bottom-right) (plane fit rms<1), highlight band 4 px #FFEDB8/#FFE59C, bottom band 4 px #E4A728 on the VM crops (scalable art: #FCBD18 as in the user reference picture, see lip_reference); '
              'same colours in light and dark (pixel-identical). Tab edge and the step to the front panel fitted to measured edge points.',
    'folder-open': 'NOT CAPTURED (UNCAPTURED.md): drawn identical to the closed folder (what the Win11 navigation pane shows); unmeasured.',
    'folder-empty': 'pixel-identical to folder in all captured sizes/themes (measured: max diff 0 at 16/48/96/256).',
    'folder-with-items': 'pixel-identical to folder in the captures (Win11 draws no paper inside); same art.',
    'folder-zip': 'folder + silver zipper (rail #B07A12->#8A5A08, white teeth, grey slider and pull tab with a hole) measured on the 256 px crop.',
    'folder-hidden': 'folder at 50 % opacity: measured alpha 0.50 (solving dark vs light captures per pixel).',
    'desktop': 'folder with cyan/blue gradient #41E8E9->#0363BA, dark taskbar band #0A4464, two white squares and two dots; @16 is the bare screen (Windows shows no folder at 16 px).',
    'downloads': 'green folder #38CE8E->#008DA9 + white arrow/bar #F8FFFF; @16 = bare arrow.',
    'documents': 'blue-grey folder #B3C4D6->#6986A4 (hand-set from samples) + white text/image lines with soft shadow; @16 = bare sheet.',
    'pictures': 'blue folder #2EBBF2->#005AB2 + white sun and mountain (#F8FAFF->#D4E2FF); @16 = bare picture.',
    'music': 'orange->pink folder (#F99050->#C97086) + radial purple overlay (#A568AA) + white note with soft shadow; @16 = round disc with note.',
    'videos': 'purple folder #BF84FE->#843FD9 + 6 dark film perforations + white play triangle; @16 = bare film clip.',
    'favorites': 'yellow folder + brown (#CF9600->#9F6A00) star; the user folder "Favoritos". The "Acesso rapido" star of the nav pane was not captured as an icon.',
    'folder-contacts': 'yellow folder + brown disc with person cut-outs.',
    'folder-saved-games': 'yellow folder + brown gamepad (cut-out plus and two dots).',
    'folder-links': 'yellow folder + brown chain (two stroked C shapes + bar).',
    'folder-searches': 'yellow folder + brown magnifier.',
    'shared-folder': 'APPROXIMATE / NOT CAPTURED (UNCAPTURED.md: no local shared folder was created): folder with a generic blue "people" badge; the captured desktop shortcut shows a plain folder. Unmeasured.',
    'home': 'APPROXIMATE: house of the nav-pane item "Inicio", measured only at 16 px (100 % strip: orange roof #EE8308->#D44700, grey body #CBCBCB->#A8A8A8); larger sizes are the same vector scaled, unmeasured.',
    'home@16': 'House measured against the P2 nav-pane icon at 16 px, dark and light at 100 % (normal-recolhido). '
               'Orange roof #EE8308->#D44700, grey body and 4 px doorway; the roof tips meet the viewBox sides without being clipped.',
    'library-documents': 'library: grey-blue sheet #B2C4D5->#6A87A5 with white lines on a blue platform (#35B8EB top face, #0175D0->#095FAF front); measured on the 256 crop.',
    'library-pictures': 'library: blue picture tile + platform; geometry scaled from the 96 px crop (no usable 256 crop).',
    'library-music': 'library: orange->purple disc with note on the platform; geometry scaled from the 96 px crop.',
    'library-videos': 'library: purple film tile on the platform; geometry scaled from the 96 px crop.',
}


def pick(iid, size, theme='dark', scale=None):
    cands = [e for e in INV if e['id'] == '%s@%s' % (iid, size) and e['theme'] == theme and e['state'] == 'normal']
    if scale:
        cands = [e for e in cands if e['scale'] == scale] or cands
    return cands[0] if cands else None


def entry_for(stem):
    base = stem.split('@')[0]
    size = stem.split('@')[1] if '@' in stem else None
    if stem == 'home@16':
        p2 = json.loads((REF / 'inventory.pass2.json').read_text())
        e = next(x for x in p2 if x['uid'] == 'navpane/inicio/icone|normal-recolhido|dark|100|S3-d1-base')
        return e, [e['id']]
    if base == 'home':
        e = [x for x in INV if x['id'] == 'chrome/navpane-strip' and x['theme'] == 'dark' and x['scale'] == 100][0]
        return e, ['chrome/navpane-strip']
    if base == 'shared-folder':
        e = [x for x in INV if x['id'] == 'shell/desktop/shared-folder-shortcut@desktop'][0]
        return e, [e['id']]
    iid = REFID[base]
    if size == '16':
        e = pick(iid, 16, 'dark', 100)
    elif size == '32':
        e = pick(iid, 32, 'dark', 100)
    elif size == '48' and not base.startswith('library-'):
        e = pick(iid, 48, 'dark', 100) or pick(iid, 96, 'dark', 100)
        if e is None:
            e = pick(iid, 256, 'dark', 300)
    elif size == '48' and base.startswith('library-'):
        e = next(x for x in INV if x['uid'] == f'{iid}@48|normal|dark|100|medium')
        return e, [e['id']]
    elif base.startswith('library'):
        e = pick(iid, 256, 'dark', 100) if base == 'library-documents' else pick(iid, 96, 'dark', 100)
    else:
        e = pick(iid, 256, 'dark', 300) or pick(iid, 96, 'dark', 100)
    if e is None:
        e = pick(iid, 96, 'dark', 100) or pick(iid, 48, 'dark', 100)
    ids = {x['id'] for x in INV}
    refs = sorted({'%s@%s' % (iid, s) for s in (16, 32, 48, 96, 256)} & ids)
    return e, refs or [e['id']]


def main():
    FR.mkdir(parents=True, exist_ok=True)
    mapping, prov = [], []
    for n in NAMES:
        files = sorted(p.name for p in SVG.glob(n + '*.svg') if p.stem.split('@')[0] == n)
        if not files:
            continue
        sizes = sorted({int(p.split('@')[1].split('.')[0]) for p in files if '@' in p})
        m = {'name': n, 'file': n + '.svg', 'sizes': sizes, 'colored': True}
        if n in ALIASES:
            m['aliases'] = ALIASES[n]
        if n in NEW:
            m['new'] = True
            m['category'] = 'place'
        mapping.append(m)
        for f in files:
            stem = f[:-4]
            e, refs = entry_for(stem)
            if stem in NOTES:
                note = NOTES[stem]
            elif n.startswith('library-') and stem.endswith('@48'):
                note = '48 px library variant drawn in pixel units from the dark/100 medium crop: larger emblem and thinner blue platform.'
            elif n in YELLOW and stem.split('@')[-1] in ('32', '48') and n not in ('folder', 'folder-open', 'folder-empty', 'folder-with-items', 'folder-zip', 'folder-hidden') or (
                    n in YELLOW and stem.endswith('@48')):
                note = NOTES[n] + (' [@%s variant: DERIVED grid variant (2026-11-24), not a new measurement: same hand-drawn outlines and colours as the 256 art, '
                                   'but the bottom lip is one whole pixel row and the ink box is pixel-aligned, because QtSvg draws a 4 unit lip as a sub-pixel line '
                                   'and the 3:1 gate of the light scheme needs a row that is darkened (lip colour of the VM crops at this size)]' % stem.split('@')[1])
            else:
                note = NOTES[n] + ' [@%s variant: simplified art]' % stem.split('@')[1]
            notes = {'text': note, 'main_ref': '%s %s/%s' % (e['id'], e['theme'], e['scale']), 'geometry': 'see tools/icons/drivers/d1_draw.py'}
            if n in ST:
                notes['measured_colours'] = {k: v for k, v in ST[n].items() if k in ('tab_left', 'rim', 'shade', 'band', 'hi_left', 'hi_right')}
                notes['measured_colours']['front_gradient'] = '%s -> %s' % (ST[n]['grad']['c0'], ST[n]['grad']['c1'])
            if n in YELLOW and '@' not in stem and USER_REF.is_file():
                import hashlib
                notes['lip_reference'] = {'colour': ST['folder']['band'], 'source': 'user picture 1-folder-reference.png (rows 280-283 of 401x347, identical along x)',
                                          'sha256': hashlib.sha256(USER_REF.read_bytes()).hexdigest(),
                                          'vm_colour_disagrees': ST['folder']['band_vm'], 'revised': '2026-11-23',
                                          'tab_shadow_ramp': 'non-linear opacity ramp read off the VM 256 crop column (d1_styles_hand.json shade_ramp)'}
            if n in ('shared-folder', 'folder-open') or stem == 'home':
                notes['unmeasured'] = True
            prov.append({'id': stem, 'family': 'F1', 'ref_sha256': e['sha256'], 'refs': refs, 'method': 'hand-drawn', 'author': 'p7-d1',
                         'date': DATE, 'notes': json.dumps(notes, sort_keys=True)})
    (FR / 'd1.mapping.json').write_text(json.dumps(mapping, indent=1) + '\n')
    (FR / 'd1.provenance.json').write_text(json.dumps(prov, indent=1) + '\n')
    print(len(mapping), 'mapping entries,', len(prov), 'provenance entries')


if __name__ == '__main__':
    main()
