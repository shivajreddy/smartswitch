#!/usr/bin/env python3
"""Re-render the pictures in docs/images from hardware/cad/smartswitch.scad.

    python3 tools/render_images.py                    # all of them
    python3 tools/render_images.py internals sensor   # only these

Requires: openscad, pillow (pip install pillow).
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
SCAD = ROOT / 'hardware/cad/smartswitch.scad'
OUT = ROOT / 'docs/images'
INK = (40, 40, 40)
ORTHO_FOV = 0.3978  # an orthographic view shows this fraction of the camera distance, top to bottom


def font(size):
    for name in ('DejaVuSans.ttf', 'arial.ttf', 'Arial.ttf', 'Helvetica.ttc'):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default(size)


def render(part, camera, size=(1600, 1200), ortho=False, cap='off', slider='neutral'):
    """One OpenSCAD picture. camera = (centre x, y, z, rotation x, y, z, distance)."""
    with tempfile.TemporaryDirectory() as tmp:
        png = Path(tmp) / 'view.png'
        cmd = ['openscad', '-o', str(png), f'--imgsize={size[0]},{size[1]}', '--colorscheme=Tomorrow',
               '--camera=' + ','.join(str(c) for c in camera), '-D', f'part="{part}"',
               '-D', f'cap_state="{cap}"', '-D', f'slider_state="{slider}"']
        if ortho:
            cmd.append('--projection=ortho')
        result = subprocess.run(cmd + [str(SCAD)], capture_output=True, text=True)
        if result.returncode != 0 or not png.exists():
            sys.exit(f'openscad could not render {part}:\n{result.stderr[-600:]}')
        with Image.open(png) as image:
            return image.convert('RGB')


def mechanism_states():
    """Six phases of the cam drive, seen from the right."""
    phases = [('1. Parked, switch OFF: cap free, press by hand', 'off', 'neutral'),
              ('2. Push ON: lower ramp lifts the red follower', 'off', 'push_on'),
              ('3. Rocker snaps ON, slider then parks', 'on', 'push_on'),
              ('4. Parked, switch ON: cap free again', 'on', 'neutral'),
              ('5. Push OFF: upper ramp presses the follower', 'on', 'push_off'),
              ('6. Rocker snaps OFF, slider then parks', 'off', 'push_off')]
    cell, caption, gap = (560, 270), 30, 12
    sheet = Image.new('RGB', (3 * cell[0] + 4 * gap, 2 * (caption + cell[1] + gap) + gap + 36), 'white')
    draw = ImageDraw.Draw(sheet)
    for i, (text, cap, slider) in enumerate(phases):
        x = gap + (i % 3) * (cell[0] + gap)
        y = gap + (i // 3) * (caption + cell[1] + gap)
        draw.text((x + 4, y + 2), text, fill=INK, font=font(20))
        sheet.paste(render('cam_detail', (18, -35.5, 8.5, 90, 0, 90, 60), cell, ortho=True, cap=cap, slider=slider),
                    (x, y + caption))
    draw.text((gap + 4, sheet.height - 34), 'Side view from the right. Yellow = cam slider, salmon = servo crank, '
              'grey = cap skirt, red = follower pin on the cap.', fill=(90, 90, 90), font=font(19))
    return sheet


def sensor():
    """The rocker sensor from the cap side, with labels."""
    size, centre, distance = (1400, 760), (15.0, 8.6), 66
    image = render('sensor_detail', (0, centre[0], centre[1], 90, 0, 90, distance), size, ortho=True)
    scale = size[1] / (ORTHO_FOV * distance)
    draw = ImageDraw.Draw(image)

    def px(y, z):
        return (size[0] / 2 + (y - centre[0]) * scale, size[1] / 2 - (z - centre[1]) * scale)

    def label(text, at, target, above):
        """Text at `at` (y, z), with a leader from its near edge to `target`."""
        x, y = px(*at)
        draw.text((x, y), text, fill=INK, font=font(25), anchor='lb' if above else 'lt')
        draw.line([(x + 30, y + (6 if above else -4)), px(*target)], fill=INK, width=2)

    label('reed switch: slide it along the ribs to tune', (-1.5, 19.3), (15.0, 10.7), True)
    label('magnets, rocker OFF: level with the reed', (19.0, 19.3), (25.2, 11.6), True)
    label('ribs of the cradle', (-1.5, -1.4), (9.5, 7.6), False)
    label('magnets, rocker ON', (20.5, -1.4), (25.6, 4.6), False)
    return image


VIEWS = {
    'installed': lambda: render('installed', (23, 0, 0, 20, 0, 12, 380)),
    'internals': lambda: render('internals', (0, -2, 8, 40, 0, 50, 300)),
    'assembly': lambda: render('assembly', (22, 0, 0, 55, 0, 50, 430)),
    'exploded': lambda: render('exploded', (22, 0, 22, 62, 0, 50, 480)),
    'section': lambda: render('section', (23, 0, 0, 72, 0, 90, 430)),
    'print_plate': lambda: render('print_all', (7, 0, 0, 0, 0, 0, 400), ortho=True),
    'mechanism_states': mechanism_states,
    'sensor': sensor,
}


def main():
    names = sys.argv[1:] or list(VIEWS)
    unknown = [n for n in names if n not in VIEWS]
    if unknown:
        sys.exit(f'unknown picture: {", ".join(unknown)} (choose from {", ".join(VIEWS)})')
    for name in names:
        VIEWS[name]().save(OUT / f'{name}.png', optimize=True)
        print('wrote', (OUT / f'{name}.png').relative_to(ROOT))


if __name__ == '__main__':
    main()
