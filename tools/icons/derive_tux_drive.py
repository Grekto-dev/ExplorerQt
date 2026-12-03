#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Derives icons/clean/svg/drive-system.svg (the system drive of the Windows icon theme) from the project owner's file
icons/clean/source/tux-drive-owner.svg (kept byte for byte; sha256 pinned below).

The ONLY changes, all of them because the shipped art must be valid for tools/icons/cleanroom_check.py (no <filter>) and must not depend on the
SVG filter support of the renderer (QtSvg before 6.7 ignores feGaussianBlur and draws a hard black ellipse and a flat green disc; the project
asks for Qt >= 6.6):

  1. `<filter id="shadow">` and `<filter id="glow">` (feGaussianBlur stdDeviation 15 / 13) are removed from <defs>.
  2. the LED halo `<circle r="48" fill="#45ff00" opacity=".5" filter="url(#glow)"/>` becomes the same circle centre and opacity filled with a
     radial gradient (`glow`) that is the radial profile of that disc blurred by sigma 13 (computed here by numerical integration; 21 stops,
     radius 87 = 48 + 3 sigma).
  3. the Tux shadow `<ellipse rx="229" ry="48" fill="#151515" opacity=".38" filter="url(#shadow)"/>` becomes 14 concentric ellipses of the same
     centre and colour, radii rx + d and ry + d for d = 36, 30 ... -42, each with the fill-opacity that makes the stack reach, between two
     neighbours, the opacity .38 * Phi(-d / 15) (the profile of the edge of the ellipse blurred by sigma 15). The filter region of the
     original clips the blur at 38.4 units; the outermost ellipse stops at 36.
  4. `stop-color="white"` is written `#ffffff` (the checker accepts hex paints only).

Nothing else changes: same paths, gradients, colours, order. Usage:

  derive_tux_drive.py            print the derived SVG on stdout
  derive_tux_drive.py --write    write icons/clean/svg/drive-system.svg
  derive_tux_drive.py --check    exit 1 when the shipped file differs from the derivation or the source hash changed
"""
import argparse
import hashlib
import math
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SOURCE = REPO / 'icons' / 'clean' / 'source' / 'tux-drive-owner.svg'
TARGET = REPO / 'icons' / 'clean' / 'svg' / 'drive-system.svg'
SOURCE_SHA256 = 'ead53fb5d9cb622989470cb7c9fb4c10c07805b8d2d7bef2aaf367efe3994711'

GLOW_R, GLOW_SIGMA, GLOW_OUTER, GLOW_STOPS = 48.0, 13.0, 87.0, 20
SHADOW_SIGMA, SHADOW_OPACITY = 15.0, 0.38
SHADOW_OFFSETS = [36 - 6 * k for k in range(14)]      # 36 ... -42

OLD_FILTERS = ('<filter id="shadow" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="15"/></filter>\n'
               '<filter id="glow" x="-100%" y="-100%" width="300%" height="300%"><feGaussianBlur stdDeviation="13"/></filter>\n')
OLD_GLOW = '<circle cx="178" cy="1010" r="48" fill="#45ff00" opacity=".5" filter="url(#glow)"/>'
OLD_SHADOW = '<ellipse cx="294" cy="606" rx="229" ry="48" fill="#151515" opacity=".38" filter="url(#shadow)"/>'


def phi(x):
    return 0.5 * (1.0 + math.erf(x / math.sqrt(2.0)))


def disc_blur(r, radius=GLOW_R, sigma=GLOW_SIGMA):
    """Value at distance r from the centre of a unit disc of `radius` blurred by a 2-D Gaussian: the Gaussian centred at the sample point,
    summed over the disc on a polar grid (rho in 0.25 steps, 180 angles)."""
    total, rho_steps, angles = 0.0, int(radius / 0.25), 180
    for i in range(rho_steps):
        rho = (i + 0.5) * radius / rho_steps
        for k in range(angles):
            phi = (k + 0.5) * 2 * math.pi / angles
            dx, dy = rho * math.cos(phi) - r, rho * math.sin(phi)
            total += math.exp(-(dx * dx + dy * dy) / (2 * sigma * sigma)) * rho
    return total * (radius / rho_steps) * (2 * math.pi / angles) / (2 * math.pi * sigma * sigma)


def glow_gradient():
    stops = []
    for k in range(GLOW_STOPS + 1):
        r = GLOW_OUTER * k / GLOW_STOPS
        value = disc_blur(r) if k < GLOW_STOPS else 0.0
        stops.append('<stop offset="%s" stop-color="#45ff00" stop-opacity="%s"/>' % (fmt(k / GLOW_STOPS), fmt(round(value, 3))))
    return ('<radialGradient id="glow" cx="178" cy="1010" r="%s" gradientUnits="userSpaceOnUse">' % fmt(GLOW_OUTER)) + ''.join(stops) + '</radialGradient>\n'


def fmt(v):
    s = ('%.4f' % v).rstrip('0').rstrip('.')
    return s if s not in ('', '-0') else '0'


def shadow_ellipses():
    out, previous = [], 0.0
    for d in SHADOW_OFFSETS:
        cumulative = SHADOW_OPACITY * phi(-(d - 3.0) / SHADOW_SIGMA)
        alpha = 1.0 - (1.0 - cumulative) / (1.0 - previous)
        previous = cumulative
        out.append('<ellipse cx="294" cy="606" rx="%s" ry="%s" fill="#151515" fill-opacity="%s"/>' % (fmt(229 + d), fmt(48 + d), fmt(round(alpha, 4))))
    return ''.join(out)


def derive(source_text):
    text = source_text
    for old, new in ((OLD_FILTERS, ''), ('</defs>\n', glow_gradient() + '</defs>\n'),
                     (OLD_GLOW, '<circle cx="178" cy="1010" r="%s" fill="url(#glow)" opacity=".5"/>' % fmt(GLOW_OUTER)),
                     (OLD_SHADOW, shadow_ellipses()),
                     ('<stop stop-color="white"/>', '<stop stop-color="#ffffff"/>')):
        if text.count(old) != 1:
            raise SystemExit('the source no longer contains exactly one of: ' + old[:60])
        text = text.replace(old, new)
    return text


def main(argv=None):
    ap = argparse.ArgumentParser(description=(__doc__ or '').split('\n')[0])
    ap.add_argument('--write', action='store_true')
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args(argv)
    raw = SOURCE.read_bytes()
    if hashlib.sha256(raw).hexdigest() != SOURCE_SHA256:
        sys.stderr.write('%s: sha256 differs from the supplied file\n' % SOURCE)
        return 1
    derived = derive(raw.decode('ascii'))
    if args.write:
        TARGET.write_text(derived, encoding='ascii', newline='\n')
        return 0
    if args.check:
        if not TARGET.is_file() or TARGET.read_text(encoding='ascii') != derived:
            sys.stderr.write('%s differs from the derivation of %s (run with --write)\n' % (TARGET, SOURCE))
            return 1
        return 0
    sys.stdout.write(derived)
    return 0


if __name__ == '__main__':
    sys.exit(main())
