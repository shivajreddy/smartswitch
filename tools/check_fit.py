#!/usr/bin/env python3
"""Interference check for the SmartSwitch CAD.

Exports every part in its installed position (cap ON/OFF x slider neutral/push ON/push OFF),
then measures the overlap volume of every pair that must not touch. It also checks that the
slider really moves the follower, that the cap's pads reach the rocker, and that the sensor
magnet sits in its pocket.

    python3 tools/check_fit.py [path/to/smartswitch.scad] [-D name=value ...]

Requires: openscad, trimesh, manifold3d (pip install trimesh manifold3d).
"""
import atexit
import itertools
import shutil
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
atexit.register(shutil.rmtree, tmp, ignore_errors=True)
cache = {}

# Which of the two states a part moves with; the others are exported once.
MOVES_WITH = {'placed_cap': ('cap',), 'placed_rocker': ('cap',), 'placed_magnet': ('cap',),
              'placed_slider': ('slider',), 'placed_crank': ('slider',)}


def export(part, cap='off', slider='neutral'):
    moves = MOVES_WITH.get(part, ())
    key = (part, cap if 'cap' in moves else '-', slider if 'slider' in moves else '-')
    if key in cache:
        return cache[key]
    out = tmp / f'{part}_{cap}_{slider}.stl'
    cmd = ['openscad', '-o', str(out), '-D', f'part="{part}"', '-D', f'cap_state="{cap}"',
           '-D', f'slider_state="{slider}"', *extra, str(scad)]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        errors = [line for line in result.stderr.splitlines() if 'ERROR' in line or 'WARNING' in line]
        sys.exit(f'openscad could not export {part}:\n' + '\n'.join(errors or result.stderr.splitlines()[-5:]))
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
         ('placed_cap', 'placed_rocker'), ('placed_cap', 'placed_magnet'),
         ('placed_slider', 'placed_housing'), ('placed_slider', 'placed_mount'), ('placed_slider', 'placed_crank'),
         ('placed_slider', 'placed_servo'), ('placed_slider', 'placed_electronics'),
         ('placed_crank', 'placed_housing'), ('placed_crank', 'placed_servo'), ('placed_crank', 'placed_mount'),
         ('placed_servo', 'placed_housing'), ('placed_servo', 'placed_mount'), ('placed_servo', 'placed_electronics'),
         ('placed_electronics', 'placed_housing'), ('placed_electronics', 'placed_mount'),
         ('placed_magnet', 'placed_housing'), ('placed_magnet', 'placed_mount'), ('placed_magnet', 'placed_electronics'),
         ('placed_magnet', 'placed_rocker'),
         ('placed_housing', 'placed_mount'), ('placed_rocker', 'placed_mount'), ('placed_rocker', 'placed_housing')]

TOL = 0.5        # mm^3 - numerical noise from touching faces
PAD_REACH = 0.4  # mm - the pads must touch the rocker once the cap has moved this far toward the wall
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
            failures.append(f'COLLISION cap={cap} slider={slider}  {a} <-> {b}  {v:.2f} mm^3')

print(f'checked {len(pairs)} pairs x 6 states, worst overlap {worst:.2f} mm^3')
for cap, slider, v in drives:
    status = 'OK' if v > 1.0 else 'MISSING - the cam does not reach the follower!'
    print(f'  drive: cap {cap} + slider {slider}: follower engaged {v:.1f} mm^3 -> {status}')
    if v <= 1.0:
        failures.append(f'NO DRIVE cap={cap} slider={slider}: the cam does not reach the follower')

# The cap rests on the rocker with a little free play: clear of it as modelled (checked above), in
# contact once it has moved PAD_REACH toward the wall.
for cap in ['off', 'on']:
    pressed = export('placed_cap', cap).copy()
    pressed.apply_translation([0, 0, -PAD_REACH])
    v = overlap(pressed, export('placed_rocker', cap))
    status = 'OK' if v > 1.0 else 'MISSING - the pads do not reach the rocker!'
    print(f'  pads: cap {cap} moved {PAD_REACH} mm toward the wall: rocker engaged {v:.1f} mm^3 -> {status}')
    if v <= 1.0:
        failures.append(f'NO CONTACT cap={cap}: the pads do not reach the rocker')

for f in failures:
    print('  ' + f)
sys.exit(1 if failures else 0)
