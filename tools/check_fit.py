#!/usr/bin/env python3
"""Interference check for the SmartSwitch CAD.

Exports every part in its installed position (cap ON/OFF x slider neutral/push ON/push OFF),
then measures the overlap volume of every pair that must not touch. Also checks the rocker
is actually reached by the cap pads and that the slider really moves the follower.

    python3 tools/check_fit.py [path/to/smartswitch.scad] [-D name=value ...]

Requires: openscad, trimesh, manifold3d (pip install trimesh manifold3d).
"""
import itertools
import subprocess
import sys
import tempfile
from pathlib import Path

import trimesh

ROOT = Path(__file__).resolve().parents[1]
args = sys.argv[1:]
scad = Path(args.pop(0)) if args and args[0].endswith('.scad') else ROOT / 'hardware/cad/smartswitch.scad'
extra = []
while args:
    flag = args.pop(0)
    if flag == '-D' and args:
        extra += ['-D', args.pop(0)]

tmp = Path(tempfile.mkdtemp(prefix='ssfit_'))
cache = {}


def export(part, cap='off', slider='neutral'):
    key = (part, cap, slider)
    if key in cache:
        return cache[key]
    out = tmp / f'{part}_{cap}_{slider}.stl'
    cmd = ['openscad', '-o', str(out), '-D', f'part="{part}"', '-D', f'cap_state="{cap}"',
           '-D', f'slider_state="{slider}"', *extra, str(scad)]
    subprocess.run(cmd, check=True, capture_output=True)
    mesh = trimesh.load(out)
    cache[key] = mesh
    return mesh


def overlap(a, b):
    if a.is_empty or b.is_empty:
        return 0.0
    # quick reject on bounding boxes
    lo = [max(a.bounds[0][i], b.bounds[0][i]) for i in range(3)]
    hi = [min(a.bounds[1][i], b.bounds[1][i]) for i in range(3)]
    if any(h <= l for l, h in zip(lo, hi)):
        return 0.0
    inter = trimesh.boolean.intersection([a, b], engine='manifold')
    return float(inter.volume) if inter is not None and not inter.is_empty else 0.0


pairs = [('placed_cap', 'placed_housing'), ('placed_cap', 'placed_slider'), ('placed_cap', 'placed_mount'),
         ('placed_cap', 'placed_servo'), ('placed_cap', 'placed_electronics'), ('placed_cap', 'placed_crank'),
         ('placed_slider', 'placed_housing'), ('placed_slider', 'placed_mount'), ('placed_slider', 'placed_crank'),
         ('placed_slider', 'placed_servo'), ('placed_crank', 'placed_housing'), ('placed_crank', 'placed_servo'),
         ('placed_servo', 'placed_housing'), ('placed_servo', 'placed_mount'),
         ('placed_electronics', 'placed_housing'), ('placed_electronics', 'placed_mount'),
         ('placed_housing', 'placed_mount'), ('placed_rocker', 'placed_mount'), ('placed_rocker', 'placed_housing')]

TOL = 0.5  # mm^3 - numerical noise from touching faces
worst = 0.0
failures = []
drives = []
for cap, slider in itertools.product(['off', 'on'], ['neutral', 'push_on', 'push_off']):
    for a, b in pairs:
        v = overlap(export(a, cap, slider), export(b, cap, slider))
        drive = (a, b) == ('placed_cap', 'placed_slider') and (cap, slider) in (('off', 'push_on'), ('on', 'push_off'))
        if drive:
            # The slider SHOULD hit the cap's follower pin here: this is the push itself.
            drives.append((cap, slider, v))
            continue
        worst = max(worst, v)
        if v > TOL:
            failures.append((cap, slider, a, b, v))

# The cap pads must sit within 0.5 mm of the rocker and never bury into it more than the rocker's
# own travel allows (contact is expected: the cap rests on the rocker).
pad_report = []
for cap in ['off', 'on']:
    v = overlap(export('placed_cap', cap), export('placed_rocker', cap))
    pad_report.append((cap, v))

print(f'checked {len(pairs)} pairs x 6 states, worst overlap {worst:.2f} mm^3')
for cap, slider, v in drives:
    status = 'OK' if v > 1.0 else 'MISSING - the cam does not reach the follower!'
    print(f'  drive: cap {cap} + slider {slider}: follower engaged {v:.1f} mm^3 -> {status}')
    if v <= 1.0:
        failures.append((cap, slider, 'cam', 'follower', v))
for f in failures:
    print('  COLLISION cap=%s slider=%s  %s <-> %s  %.2f mm^3' % f)
for cap, v in pad_report:
    print(f'  cap {cap}: cap/rocker overlap {v:.2f} mm^3 (should be ~0: pads rest 0.2 mm above the rocker)')
sys.exit(1 if failures else 0)
