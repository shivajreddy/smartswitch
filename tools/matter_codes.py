#!/usr/bin/env python3
"""Matter onboarding codes for a SmartSwitch (QR payload + 11-digit manual pairing code).

The development firmware uses the Matter test credentials, so every unit has the same codes unless
you change CONFIG_CHIP_DEVICE_DISCRIMINATOR / CONFIG_CHIP_DEVICE_SPAKE2_PASSCODE (+ the matching
CONFIG_CHIP_DEVICE_SPAKE2_SALT/VERIFIER, see docs/build-guide.md).

    python3 tools/matter_codes.py                       # defaults from prj.conf
    python3 tools/matter_codes.py --discriminator 3841 --passcode 34567890 --png qr.png

Encoding follows the Matter Core Specification, section 5.1 (Onboarding Payload).
"""
import argparse

BASE38 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-.'

# Verhoeff check digit tables
_D = [[0, 1, 2, 3, 4, 5, 6, 7, 8, 9], [1, 2, 3, 4, 0, 6, 7, 8, 9, 5], [2, 3, 4, 0, 1, 7, 8, 9, 5, 6],
      [3, 4, 0, 1, 2, 8, 9, 5, 6, 7], [4, 0, 1, 2, 3, 9, 5, 6, 7, 8], [5, 9, 8, 7, 6, 0, 4, 3, 2, 1],
      [6, 5, 9, 8, 7, 1, 0, 4, 3, 2], [7, 6, 5, 9, 8, 2, 1, 0, 4, 3], [8, 7, 6, 5, 9, 3, 2, 1, 0, 4],
      [9, 8, 7, 6, 5, 4, 3, 2, 1, 0]]
_P = [[0, 1, 2, 3, 4, 5, 6, 7, 8, 9], [1, 5, 7, 6, 2, 8, 3, 0, 9, 4], [5, 8, 0, 3, 7, 9, 6, 1, 4, 2],
      [8, 9, 1, 6, 0, 4, 3, 5, 2, 7], [9, 4, 5, 3, 1, 2, 6, 8, 7, 0], [4, 2, 8, 6, 5, 7, 3, 9, 0, 1],
      [2, 7, 9, 3, 8, 0, 6, 4, 1, 5], [7, 0, 4, 6, 9, 1, 3, 2, 5, 8]]
_INV = [0, 4, 3, 2, 1, 5, 6, 7, 8, 9]

INVALID_PASSCODES = {0, 11111111, 22222222, 33333333, 44444444, 55555555, 66666666, 77777777,
                     88888888, 99999999, 12345678, 87654321}


def verhoeff(digits: str) -> str:
    c = 0
    for i, ch in enumerate(reversed(digits)):
        c = _D[c][_P[(i + 1) % 8][int(ch)]]
    return str(_INV[c])


def qr_payload(vid, pid, discriminator, passcode, flow=0, discovery=0x02, version=0) -> str:
    """discovery bits: 0x01 SoftAP, 0x02 BLE, 0x04 on-network."""
    fields = [(version, 3), (vid, 16), (pid, 16), (flow, 2), (discovery, 8), (discriminator, 12),
              (passcode, 27), (0, 4)]
    value, shift = 0, 0
    for v, n in fields:
        value |= (v & ((1 << n) - 1)) << shift
        shift += n
    data = value.to_bytes(shift // 8, 'little')
    out = ''
    for i in range(0, len(data), 3):
        chunk = data[i:i + 3]
        v = int.from_bytes(chunk, 'little')
        for _ in range({3: 5, 2: 4, 1: 2}[len(chunk)]):
            out += BASE38[v % 38]
            v //= 38
    return 'MT:' + out


def manual_code(discriminator, passcode) -> str:
    short = discriminator >> 8
    chunk1 = (0 << 2) | (short >> 2)                     # no VID/PID in the 11-digit form
    chunk2 = ((short & 0x3) << 14) | (passcode & 0x3FFF)
    chunk3 = passcode >> 14
    digits = f'{chunk1:01d}{chunk2:05d}{chunk3:04d}'
    return digits + verhoeff(digits)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--vid', type=lambda s: int(s, 0), default=0xFFF1)
    ap.add_argument('--pid', type=lambda s: int(s, 0), default=0x8010)
    ap.add_argument('--discriminator', type=lambda s: int(s, 0), default=3840)
    ap.add_argument('--passcode', type=int, default=20202021)
    ap.add_argument('--png', help='also write the QR code to this PNG (needs: pip install qrcode pillow)')
    a = ap.parse_args()

    if a.passcode in INVALID_PASSCODES or not 1 <= a.passcode <= 99999998:
        ap.error('passcode not allowed by the Matter specification')
    if not 0 <= a.discriminator <= 0xFFF:
        ap.error('discriminator is 12 bits (0..4095)')

    qr = qr_payload(a.vid, a.pid, a.discriminator, a.passcode)
    mc = manual_code(a.discriminator, a.passcode)
    print(f'VID 0x{a.vid:04X}  PID 0x{a.pid:04X}  discriminator {a.discriminator}  passcode {a.passcode}')
    print(f'QR payload:          {qr}')
    print(f'Manual pairing code: {mc[:4]}-{mc[4:7]}-{mc[7:]}')
    print(f'QR image link:       https://project-chip.github.io/connectedhomeip/qrcode.html?data={qr}')
    if a.png:
        import qrcode
        qrcode.make(qr).save(a.png)
        print('wrote', a.png)


if __name__ == '__main__':
    main()
