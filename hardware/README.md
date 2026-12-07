# SmartSwitch hardware

Everything printable is generated from one parametric OpenSCAD file,
[`cad/smartswitch.scad`](cad/smartswitch.scad) (OpenSCAD 2021.01 or newer). `stl/` holds the
exports for the default Decora rocker.

| Part | STL | Volume | What it is |
|---|---|---:|---|
| Mount plate | `stl/mount.stl` | 4.8 cm³ | sits on the existing wall plate, held by the plate's two screws; the slider runs on it |
| Housing | `stl/housing.stl` | 13.3 cm³ | snaps onto the mount; holds servo, slider, reed switch, electronics and battery |
| Rocker cap | `stl/cap.stl` | 7.5 cm³ | the big rocker you press; its pads push the real rocker; carries the sensor magnets |
| Cam slider | `stl/slider.stl` | 0.8 cm³ | driven by the servo crank, pushes the cap and gives the manual override |
| Crank | `stl/crank.stl` | 0.15 cm³ | glued onto the trimmed stock servo horn |

Outside size: 44 × 116 × 18 mm, within one 46 mm gang, so neighbouring switches stay usable.
Print settings are in the [build guide](../docs/build-guide.md#2-print).

## Regenerate for your switch

```bash
tools/export_stl.sh -D rocker_high=5.1 -D rocker_low=0.8
```

The script exports all five STLs, then runs `tools/check_fit.py` (needs `pip install trimesh
manifold3d`). The check places every part in its installed position in all six mechanism states
(cap off/on × slider neutral/push on/push off), together with reference models of the servo, the
electronics, the largest battery that fits, the switch and the sensor magnets. It fails on any
collision, if the cam doesn't reach the cap, or if the cap's pads don't reach the rocker.

The **Customizer** panel in the OpenSCAD GUI shows the same parameters: switch, wall plate,
housing, servo, cam and clearances.

The model stops with a message if a rocker travels further than the crank can follow, and says
which parameter to change. `tools/reed_sensor.py` estimates the field on the reed switch for the
magnet and reed you have ("magnet travel" and "magnet axis to reed axis" are echoed on every render).

## Views

Set `part` to look at the design without printing anything:

| `part=` | Shows |
|---|---|
| `installed` | on the wall plate, next to a neighbouring gang |
| `assembly`, `exploded`, `section` | the full device |
| `internals`, `mechanism`, `cam_detail` | servo, crank, slider and cap, with `cap_state` / `slider_state` |
| `sensor_detail` | the reed switch in its cradle and the magnet in both rocker positions |
| `print_all` | every part laid out on a print bed |

Renders of these views are in [`../docs/images`](../docs/images); `tools/render_images.py`
(needs `pip install pillow`) regenerates them after a change to the model.

## Coordinate system

Every part is modelled in its installed position. The origin is the centre of the wall-plate opening on the plate's
front face; +X right, +Y up, +Z out of the wall. The `placed_*` parts export a part in that frame,
which is what the fit check uses.
