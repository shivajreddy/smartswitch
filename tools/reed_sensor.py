#!/usr/bin/env python3
"""SmartSwitch rocker sensor: will the reed switch close when the rocker is ON and open when it is OFF?

A reed switch answers to the magnetic field ALONG its glass. The cap only moves the magnet by a
few millimetres, so distance alone hardly changes that field. What does change it is direction:
with the magnet's axis along its direction of travel, the reed sees nothing while the magnet is
level with it and a strong field once the magnet has moved on. This tool puts numbers on that.

Model: the magnet is a uniformly magnetised cylinder, the reed two iron blades that each take the
mean magnetic potential along their length. The result is in ampere-turns (AT), the unit reed
switches are rated in. Expect +/-50 %: slide the reed along its cradle to tune a real unit.

    python3 tools/reed_sensor.py                        # the CAD defaults
    python3 tools/reed_sensor.py --pull-in 10 15        # reeds sold as 10-15 AT
    python3 tools/reed_sensor.py --magnet-axis across   # magnet pointing at the reed: no position works

The defaults mirror hardware/cad/smartswitch.scad, which echoes "magnet travel" and "magnet axis
to reed axis" when it renders.
"""
import argparse
import math

MU0 = 4e-7 * math.pi
REMANENCE_T = {'N35': 1.19, 'N42': 1.30, 'N52': 1.45}


def magnet_dipoles(centre, axis, d_mm, h_mm, br_t, n_r=4, n_phi=12, n_h=6):
    """Split the magnet into point dipoles: [(position in mm, moment vector in A*mm^2)]."""
    ref = (1.0, 0.0, 0.0) if abs(axis[0]) < 0.9 else (0.0, 1.0, 0.0)
    u = (axis[1] * ref[2] - axis[2] * ref[1], axis[2] * ref[0] - axis[0] * ref[2], axis[0] * ref[1] - axis[1] * ref[0])
    norm = math.sqrt(sum(c * c for c in u))
    u = tuple(c / norm for c in u)
    v = (axis[1] * u[2] - axis[2] * u[1], axis[2] * u[0] - axis[0] * u[2], axis[0] * u[1] - axis[1] * u[0])
    moment_per_mm3 = br_t / MU0 * 1e-3  # magnetisation in A/m times 1e-9 m^3/mm^3, in A*mm^2
    dipoles = []
    for ir in range(n_r):
        r0, r1 = d_mm / 2 * ir / n_r, d_mm / 2 * (ir + 1) / n_r
        rm = (r0 + r1) / 2
        volume = math.pi * (r1 * r1 - r0 * r0) / n_phi * h_mm / n_h
        for ip in range(n_phi):
            phi = 2 * math.pi * (ip + 0.5) / n_phi
            for ih in range(n_h):
                t = -h_mm / 2 + h_mm * (ih + 0.5) / n_h
                pos = tuple(centre[k] + rm * math.cos(phi) * u[k] + rm * math.sin(phi) * v[k] + t * axis[k]
                            for k in range(3))
                dipoles.append((pos, tuple(moment_per_mm3 * volume * axis[k] for k in range(3))))
    return dipoles


def potential(p, dipoles):
    """Magnetic scalar potential in ampere at point p."""
    total = 0.0
    for pos, m in dipoles:
        rx, ry, rz = p[0] - pos[0], p[1] - pos[1], p[2] - pos[2]
        r2 = rx * rx + ry * ry + rz * rz
        total += (m[0] * rx + m[1] * ry + m[2] * rz) / (r2 * math.sqrt(r2))
    return total / (4 * math.pi)


def reed_ampere_turns(dipoles, y_centre, glass_mm, lead_mm, n=40):
    """Test-coil equivalent of the field on a reed lying along Y through the origin: a uniform field H
    over the whole reed gives H times its length, which is what a rating coil applies."""
    half = glass_mm / 2 + lead_mm
    lower = sum(potential((0.0, y_centre - half * (i + 0.5) / n, 0.0), dipoles) for i in range(n)) / n
    upper = sum(potential((0.0, y_centre + half * (i + 0.5) / n, 0.0), dipoles) for i in range(n)) / n
    return abs(2 * (lower - upper))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--travel', type=float, default=3.27, help='magnet travel between rocker OFF and ON, mm')
    ap.add_argument('--gap', type=float, default=5.5, help='magnet axis to reed axis, across the travel, mm')
    ap.add_argument('--magnet-axis', choices=['travel', 'across'], default='travel',
                    help='magnetised along the travel (the design) or pointing at the reed')
    ap.add_argument('--magnets', type=int, default=2, help='number of stacked discs')
    ap.add_argument('--magnet-d', type=float, default=3.0, help='disc diameter, mm')
    ap.add_argument('--magnet-h', type=float, default=2.0, help='disc thickness, mm')
    ap.add_argument('--grade', choices=sorted(REMANENCE_T), default='N42')
    ap.add_argument('--glass', type=float, default=14.0, help='reed glass length, mm')
    ap.add_argument('--lead', type=float, default=3.0,
                    help='length of each trimmed lead, mm (the leads are part of the blades)')
    ap.add_argument('--height-error', type=float, default=0.35,
                    help='how far off level the magnet may sit when the rocker is OFF, mm')
    ap.add_argument('--pull-in', type=float, nargs=2, default=[10, 25], metavar=('MIN', 'MAX'),
                    help='pull-in range of the reeds you bought, AT (default: the range in docs/bom.md)')
    ap.add_argument('--drop-out', type=float, default=0.45, help='lowest drop-out as a fraction of pull-in')
    ap.add_argument('--margin', type=float, default=1.25, help='field wanted over the pull-in value to close')
    ap.add_argument('--cradle', type=float, nargs=2, default=[1, 11], metavar=('MIN', 'MAX'),
                    help='how far below the magnet the cradle lets the reed centre sit, mm')
    a = ap.parse_args()

    axis = (0.0, 0.0, 1.0) if a.magnet_axis == 'travel' else (-1.0, 0.0, 0.0)
    drawn = a.glass / 2  # the CAD draws the reed with the magnet at the end of the glass

    def field(offset, dz):
        dipoles = magnet_dipoles((a.gap, 0.0, dz), axis, a.magnet_d, a.magnets * a.magnet_h, REMANENCE_T[a.grade])
        return reed_ampere_turns(dipoles, -offset, a.glass, a.lead)

    def suits(offset):
        """Worst-case field ON and OFF, and the pull-in values this position suits (None if none)."""
        errors = (-a.height_error, 0.0, a.height_error)
        on = [field(offset, -a.travel + e) for e in errors]
        off = [field(offset, e) for e in errors]
        if min(on) >= max(off):   # the reed closes when the rocker is ON
            on, off = min(on), max(off)
            strong, weak = on, off
        else:                     # ... or when it is OFF (CONFIG_SMARTSWITCH_SENSOR_ACTIVE_MEANS_ON=n)
            on, off = max(on), min(off)
            strong, weak = off, on
        lo, hi = weak / a.drop_out, strong / a.margin
        return on, off, ((lo, hi) if lo < hi else None)

    print(f'{a.magnets} x {a.magnet_d:g} x {a.magnet_h:g} mm {a.grade} magnet, axis {a.magnet_axis} | '
          f'travel {a.travel:g} mm, gap {a.gap:g} mm | reed {a.glass:g} mm glass, {a.lead:g} mm leads')
    print(f'Worst case with the magnet up to {a.height_error:g} mm off level. A reed suits a position if the '
          f'stronger field is at')
    print(f'least {a.margin:g} x its pull-in and the weaker one at most {a.drop_out:g} x its pull-in.')
    print()
    print(' reed centre      field on the reed     suits a')
    print(' below magnet     ON         OFF        pull-in of')
    rows = {}
    for step in range(0, int(a.glass) + 3):
        offset = float(step)
        rows[offset] = suits(offset)
        on, off, band = rows[offset]
        note = '   <- as drawn in the CAD' if abs(offset - drawn) < 0.5 else ''
        reach = '' if a.cradle[0] <= offset <= a.cradle[1] else '   (beyond the cradle)'
        print(f' {offset:6.0f} mm   {on:7.1f} AT {off:7.1f} AT    '
              f'{f"{band[0]:.0f} - {band[1]:.0f} AT" if band else "-":12s}{note}{reach}')
    print()

    lo_p, hi_p = a.pull_in
    usable = {o: r for o, r in rows.items() if a.cradle[0] <= o <= a.cradle[1] and r[2]}
    whole = [o for o, r in usable.items() if r[2][0] <= lo_p and r[2][1] >= hi_p]
    on, off, band = rows.get(drawn) or suits(drawn)
    if not usable:
        print('No position works: the field on the reed barely changes between ON and OFF.')
        return 1
    if band and band[0] <= lo_p and band[1] >= hi_p:
        print(f'{lo_p:g}-{hi_p:g} AT reeds: every unit works as drawn ({on:.0f} AT ON, {off:.1f} AT OFF).')
    elif whole:
        best = min(whole, key=lambda o: abs(o - drawn))
        print(f'{lo_p:g}-{hi_p:g} AT reeds: every unit works with the reed centre {best:g} mm below the magnet.')
    else:
        tunable = (min(r[2][0] for r in usable.values()), max(r[2][1] for r in usable.values()))
        strongest = max(usable, key=lambda o: max(usable[o][:2]))
        print(f'{lo_p:g}-{hi_p:g} AT reeds: no single position suits every unit. As drawn it suits '
              f'{f"{band[0]:.0f}-{band[1]:.0f} AT" if band else "none"}; somewhere on the cradle')
        print(f'suits any reed from {tunable[0]:.0f} to {tunable[1]:.0f} AT. A reed that reads the same in both '
              f'rocker positions wants a weaker')
        print(f'position if it stays closed, and the strongest one ({strongest:g} mm) if it stays open.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
