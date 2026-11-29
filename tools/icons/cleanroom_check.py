#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Clean-room validator for the hand-drawn icon set (docs/fidelity/icon-cleanroom-process.md).

Checks, for every SVG in <root>/svg (default icons/clean/svg):
  * only the allowed elements (svg g defs path rect circle ellipse line polyline polygon linearGradient
    radialGradient stop); no <image>/<text>/<style>/<script>/<use>/<metadata>/<foreignObject>;
  * nothing QtSvg (the renderer of the application) ignores or draws differently from rsvg: no clipPath/clip-path, filter, pattern,
    marker, symbol, switch, mix-blend-mode, paint-order, vector-effect, fr (QtSvg draws the unclipped shape: the 2026-11-24
    flat-brown folder); write the cut geometry out as explicit paths.  <mask> is allowed: QtSvg 6.8.3 draws it like rsvg (guarded
    by the QtSvg-vs-rsvg parity test tests/icons/test_clean_d1_qt.py);
  * no href / xlink, no DOCTYPE / entities / CDATA / comments / processing instructions, no editor metadata
    (sodipodi, inkscape, rdf, ...) and no namespace other than SVG itself, ASCII only;
  * attributes from an allow-list only; paint values are hex colours, none, currentColor, the {{ink}} token or an
    internal url(#id) that exists in the file; path data uses only path characters; viewBox is mandatory;
  * a maximum file size, element count and nesting depth;
  * every id (file stem: `name`, `name.dark`, `name@16`, ...) has an entry in <root>/provenance.json with
    id, family, ref_sha256, method="hand-drawn", author, date, notes; no file without an entry and no entry
    without a file (optionally the ref_sha256 must be one of the captures in --ref-dir);
and, for tools/ and scripts/ (plus any --scan-log file), that there are no calls to automatic bitmap tracers
(potrace, autotrace, vtracer, img2svg, Inkscape trace-bitmap).  The scan skips this file, which defines the patterns.

Exit status 1 when anything is found.  Offline, read-only.
"""
import argparse
import hashlib
import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SVG_NS = 'http://www.w3.org/2000/svg'
ALLOWED_ELEMENTS = frozenset('svg g defs path rect circle ellipse line polyline polygon linearGradient radialGradient '
                             'stop clipPath mask'.split())
ALLOWED_ATTRS = frozenset(
    'id viewBox width height version preserveAspectRatio d x y rx ry cx cy r x1 y1 x2 y2 points transform '
    'gradientTransform gradientUnits spreadMethod offset fx fy fr fill fill-opacity fill-rule clip-rule stroke '
    'stroke-width stroke-linecap stroke-linejoin stroke-miterlimit stroke-dasharray stroke-dashoffset '
    'stroke-opacity opacity stop-color stop-opacity mask maskUnits maskContentUnits color shape-rendering'.split())
# What the application's renderer (QtSvg 6.8.3, via QSvgIconEngine) does NOT draw like a spec renderer. rsvg honours all of these, so
# a picture can look right in every tool here and still be wrong in the app (2026-11-24: clip-path made the whole folder front panel a
# flat brown). Draw the resulting geometry explicitly instead. `mask` is NOT in the list: QtSvg 6.8.3 draws it like rsvg (the three
# masked glyphs open-with, extract-all, set-as-wallpaper are pixel-compared by tests/icons/test_clean_d1_qt.py, QtSvg vs rsvg).
QTSVG_IGNORED_ELEMENTS = frozenset('clipPath filter pattern marker symbol use style image text switch'.split())
QTSVG_IGNORED_ATTRS = frozenset('clip-path clip-rule clipPathUnits filter mix-blend-mode isolation '
                                'paint-order vector-effect fr style class'.split())
PAINT_ATTRS = frozenset('fill stroke stop-color color'.split())
URL_ATTRS = frozenset('fill stroke clip-path mask'.split())
FAMILIES = frozenset(f'F{i}' for i in range(1, 7))
DEFAULT_MAX_BYTES = 16 * 1024
MAX_ELEMENTS = 400
MAX_DEPTH = 12
STEM_RE = re.compile(r'^[a-z0-9]+(?:-[a-z0-9]+)*(?:@\d{1,3})?(?:\.dark)?$')
HEX_RE = re.compile(r'^#(?:[0-9a-fA-F]{3,4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$')
URL_RE = re.compile(r'^url\(#([A-Za-z_][\w.-]*)\)$')
PATH_RE = re.compile(r'^[MmLlHhVvCcSsQqTtAaZz0-9eE+\-.,\s]*$')
NUM_RE = re.compile(r'^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?(?:px|%)?$')
TRANSFORM_RE = re.compile(r'^(?:\s*(?:matrix|translate|scale|rotate|skewX|skewY)\([0-9eE+\-.,\s]*\)\s*)*$')
POINTS_RE = re.compile(r'^[0-9eE+\-.,\s]*$')
SHA_RE = re.compile(r'^[0-9a-f]{64}$')
DATE_RE = re.compile(r'^\d{4}-\d{2}-\d{2}(?:T\d{2}:\d{2}(?::\d{2})?(?:Z|[+-]\d{2}:?\d{2})?)?$')
EDITOR_RE = re.compile(r'sodipodi|inkscape|<metadata|rdf:|illustrator|adobe|sketch:|serif:|figma|<foreignobject', re.I)

# Automatic tracing is forbidden; the patterns live here only (this file is exempt from the scan).
FORBIDDEN_TOOL_RE = re.compile(
    r'\b(?:potrace|pypotrace|autotrace|vtracer|img2svg|imagetracer|bitmap2svg)\b'
    r'|inkscape\b[^\n]*--?(?:\w+-)*trace\b'
    r'|\b(?:trace-bitmap|object-trace|selection-trace|bitmap-trace|SelectionTrace)\b', re.I)
SCAN_SUFFIXES = {'', '.py', '.sh', '.bash', '.zsh', '.js', '.mjs', '.ts', '.cmake', '.txt', '.mk', '.json', '.yml',
                 '.yaml', '.toml', '.cfg', '.ini', '.md', '.log', '.jsx', '.rb', '.pl', '.cpp', '.h'}


def local(tag):
    """('{ns}name') -> (ns, 'name')"""
    if tag.startswith('{'):
        ns, _, name = tag[1:].partition('}')
        return ns, name
    return '', tag


def check_svg_bytes(data, max_bytes=DEFAULT_MAX_BYTES):
    """Return the list of problems of one SVG file's bytes (empty list = clean)."""
    errors = []
    if len(data) > max_bytes:
        errors.append(f'{len(data)} bytes exceeds the {max_bytes} byte limit')
    try:
        text = data.decode('ascii')
    except UnicodeDecodeError:
        return errors + ['not plain ASCII']
    low = text.lower()
    for token, why in (('<!doctype', 'DOCTYPE'), ('<!entity', 'entity declaration'), ('<![cdata[', 'CDATA'),
                       ('<!--', 'comment'), ('&', 'entity/character reference')):
        if token in low:
            errors.append(f'forbidden {why}')
    for m in re.finditer(r'<\?(\S*)', text):
        if m.group(1) != 'xml':
            errors.append(f'forbidden processing instruction <?{m.group(1)}')
        elif m.start() != 0 and text[:m.start()].strip():
            errors.append('xml declaration not at the start')
    if re.search(r'href|xlink', low):
        errors.append('href/xlink is forbidden')
    em = EDITOR_RE.search(text)
    if em:
        errors.append(f'editor metadata or foreign markup: {em.group(0)!r}')
    if errors:
        return errors   # do not parse what is already rejected
    try:
        root = ET.fromstring(text)
    except ET.ParseError as exc:
        return [f'XML parse error: {exc}']
    ns, name = local(root.tag)
    if (ns, name) != (SVG_NS, 'svg'):
        return [f'root element must be <svg xmlns="{SVG_NS}">']
    vb = root.get('viewBox')
    if vb is None:
        errors.append('viewBox is required')
    else:
        parts = re.split(r'[\s,]+', vb.strip())
        try:
            nums = [float(p) for p in parts]
            if len(nums) != 4 or nums[2] <= 0 or nums[3] <= 0:
                errors.append(f'bad viewBox {vb!r}')
        except ValueError:
            errors.append(f'bad viewBox {vb!r}')
    ids = set()
    uses = []   # (element, attr, id)
    count = 0

    def walk(el, depth):
        nonlocal count
        count += 1
        ens, ename = local(el.tag)
        if ens != SVG_NS:
            errors.append(f'element {el.tag!r} is not in the SVG namespace')
            return
        if ename in QTSVG_IGNORED_ELEMENTS and ename not in ('use', 'style', 'image', 'text'):
            errors.append(f'element <{ename}> is not supported by QtSvg (the app renderer ignores it or draws it differently): write the geometry explicitly')
        elif ename not in ALLOWED_ELEMENTS:
            errors.append(f'element <{ename}> is not allowed')
        if depth > MAX_DEPTH:
            errors.append(f'nesting deeper than {MAX_DEPTH}')
            return
        if (el.text and el.text.strip()) or any(c.tail and c.tail.strip() for c in el):
            errors.append(f'<{ename}> contains text')
        for key, value in el.attrib.items():
            ans, aname = local(key)
            if ans:
                errors.append(f'<{ename}> attribute {key!r} is namespaced')
                continue
            if aname in QTSVG_IGNORED_ATTRS and aname not in ('style', 'class'):
                errors.append(f'<{ename}> attribute {aname!r} is ignored by QtSvg (the app renderer): write the geometry explicitly')
                continue
            if aname not in ALLOWED_ATTRS:
                errors.append(f'<{ename}> attribute {aname!r} is not allowed')
                continue
            if aname == 'id':
                if not re.match(r'^[A-Za-z_][\w.-]*$', value) or value in ids:
                    errors.append(f'bad or duplicate id {value!r}')
                ids.add(value)
            elif aname in PAINT_ATTRS | URL_ATTRS and not (HEX_RE.match(value) or value in ('none', 'currentColor', '{{ink}}')):
                m = URL_RE.match(value)
                if m and aname in URL_ATTRS:
                    uses.append((ename, aname, m.group(1)))
                else:
                    errors.append(f'<{ename}> {aname}={value!r}: only hex colours, none, currentColor, {{{{ink}}}} or url(#id)')
            elif aname == 'd' and not PATH_RE.match(value):
                errors.append(f'<{ename}> path data has forbidden characters')
            elif aname == 'points' and not POINTS_RE.match(value):
                errors.append(f'<{ename}> points has forbidden characters')
            elif aname in ('transform', 'gradientTransform') and not TRANSFORM_RE.match(value):
                errors.append(f'<{ename}> bad {aname}')
            elif aname in ('x', 'y', 'rx', 'ry', 'cx', 'cy', 'r', 'x1', 'y1', 'x2', 'y2', 'width', 'height', 'fx', 'fy',
                           'fr', 'offset', 'stroke-width', 'opacity', 'fill-opacity', 'stroke-opacity', 'stop-opacity',
                           'stroke-miterlimit', 'stroke-dashoffset') and not NUM_RE.match(value.strip()):
                errors.append(f'<{ename}> {aname}={value!r} is not a number')
        for child in el:
            walk(child, depth + 1)

    walk(root, 1)
    if count > MAX_ELEMENTS:
        errors.append(f'{count} elements exceeds the limit of {MAX_ELEMENTS}')
    for ename, aname, ref in uses:
        if ref not in ids:
            errors.append(f'<{ename}> {aname} references missing id #{ref}')
    return errors


def load_provenance(root):
    path = Path(root) / 'provenance.json'
    if not path.is_file():
        return None, [f'{path}: missing']
    try:
        doc = json.loads(path.read_text(encoding='utf-8'))
    except ValueError as exc:
        return None, [f'{path}: invalid JSON: {exc}']
    entries = doc.get('icons') if isinstance(doc, dict) else doc
    if not isinstance(entries, list):
        return None, [f'{path}: expected {{"schema":1,"icons":[...]}}']
    return entries, []


def check_provenance(entries, ref_hashes=None):
    errors, by_id = [], {}
    for i, e in enumerate(entries):
        if not isinstance(e, dict):
            errors.append(f'provenance[{i}]: not an object')
            continue
        ident = e.get('id')
        where = f'provenance {ident!r}'
        if not isinstance(ident, str) or not STEM_RE.match(ident):
            errors.append(f'provenance[{i}]: bad id {ident!r}')
            continue
        if ident in by_id:
            errors.append(f'{where}: duplicate entry')
        by_id[ident] = e
        for field in ('id', 'family', 'ref_sha256', 'method', 'author', 'date', 'notes'):
            if field not in e:
                errors.append(f'{where}: missing field {field}')
        if e.get('family') not in FAMILIES:
            errors.append(f'{where}: family must be one of {sorted(FAMILIES)}')
        if not SHA_RE.match(str(e.get('ref_sha256', ''))):
            errors.append(f'{where}: ref_sha256 must be 64 lowercase hex digits')
        elif ref_hashes is not None and e.get('method') != 'user-supplied' and e['ref_sha256'] not in ref_hashes:
            errors.append(f'{where}: ref_sha256 matches no capture in the reference directory')
        # `user-supplied` = art handed over by the project owner (icons/clean/source/, ref_sha256 = the file's own hash): not traced from any capture
        if e.get('method') not in ('hand-drawn', 'user-supplied'):
            errors.append(f'{where}: method must be "hand-drawn" or "user-supplied"')
        if not str(e.get('author', '')).strip():
            errors.append(f'{where}: empty author')
        if not DATE_RE.match(str(e.get('date', ''))):
            errors.append(f'{where}: date must be ISO 8601')
        if not isinstance(e.get('notes'), str):
            errors.append(f'{where}: notes must be a string')
    return errors, by_id


def reference_hashes(ref_dir):
    ref_dir = Path(ref_dir)
    if not ref_dir.is_dir():
        return None
    return {hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(ref_dir.rglob('*')) if p.is_file()}


def check_tree(root, max_bytes=DEFAULT_MAX_BYTES, ref_dir=None, require_refs=False):
    """Validate <root>/svg and <root>/provenance.json.  Returns a list of 'file: problem' strings."""
    root = Path(root)
    errors = []
    svg_dir = root / 'svg'
    entries, perr = load_provenance(root)
    errors += perr
    ref_hashes = None
    if ref_dir is not None:
        ref_hashes = reference_hashes(ref_dir)
        if ref_hashes is None and require_refs:
            errors.append(f'{ref_dir}: reference directory missing')
    by_id = {}
    if entries is not None:
        e2, by_id = check_provenance(entries, ref_hashes)
        errors += e2
    found = set()
    if svg_dir.is_dir():
        for p in sorted(svg_dir.iterdir()):
            rel = f'svg/{p.name}'
            if p.is_dir() or p.is_symlink():
                errors.append(f'{rel}: only regular SVG files are allowed')
                continue
            if p.suffix != '.svg':
                errors.append(f'{rel}: not an .svg file')
                continue
            stem = p.name[:-4]
            if not STEM_RE.match(stem):
                errors.append(f'{rel}: bad file name (expected name[@N][.dark].svg)')
                continue
            found.add(stem)
            for problem in check_svg_bytes(p.read_bytes(), max_bytes):
                errors.append(f'{rel}: {problem}')
            if entries is not None and stem not in by_id:
                errors.append(f'{rel}: no provenance entry for id {stem!r}')
    elif by_id:
        errors.append(f'{svg_dir}: missing')
    for ident in sorted(set(by_id) - found):
        errors.append(f'provenance {ident!r}: no matching svg/{ident}.svg')
    return errors


def scan_text(text):
    return [m.group(0) for m in FORBIDDEN_TOOL_RE.finditer(text)]


def scan_forbidden_tools(dirs, extra_files=(), exempt=(Path(__file__).resolve(),)):
    """Scan scripts/tools (and log files) for calls to automatic tracers."""
    exempt = {Path(e).resolve() for e in exempt}
    files = []
    for d in dirs:
        d = Path(d)
        if d.is_dir():
            files += [p for p in sorted(d.rglob('*')) if p.is_file() and '__pycache__' not in p.parts and p.suffix in SCAN_SUFFIXES]
    files += [Path(f) for f in extra_files]
    errors = []
    for p in files:
        if p.resolve() in exempt:
            continue
        try:
            if p.stat().st_size > 4 * 1024 * 1024:
                continue
            text = p.read_bytes().decode('utf-8', errors='replace')
        except OSError as exc:
            errors.append(f'{p}: unreadable: {exc}')
            continue
        for lineno, line in enumerate(text.splitlines(), 1):
            hits = scan_text(line)
            if hits:
                errors.append(f'{p}:{lineno}: forbidden tracing tool {hits[0]!r}')
    return errors


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=str(REPO / 'icons' / 'clean'), help='directory with svg/ and provenance.json')
    ap.add_argument('--scan', action='append', default=None, help='directory to scan for tracing tools (default tools/, scripts/)')
    ap.add_argument('--scan-log', action='append', default=[], help='extra command/tool history file to scan')
    ap.add_argument('--ref-dir', default=None, help='reference captures (.state/p7/ref); ref_sha256 must match one of them')
    ap.add_argument('--require-refs', action='store_true', help='fail when --ref-dir does not exist')
    ap.add_argument('--max-bytes', type=int, default=DEFAULT_MAX_BYTES)
    ap.add_argument('--no-scan', action='store_true')
    args = ap.parse_args(argv)
    errors = check_tree(args.root, args.max_bytes, args.ref_dir, args.require_refs)
    if not args.no_scan:
        dirs = args.scan if args.scan is not None else [REPO / 'tools', REPO / 'scripts']
        errors += scan_forbidden_tools(dirs, args.scan_log)
    for e in errors:
        print(f'cleanroom: {e}', file=sys.stderr)
    n = len(list((Path(args.root) / 'svg').glob('*.svg'))) if (Path(args.root) / 'svg').is_dir() else 0
    print(f'cleanroom: {n} svg checked, {len(errors)} problem(s)')
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
