# Adding a switch type

v0.1 supports one switch: the US **Decora rocker** (Leviton Decora, Lutron Claro, Legrand
radiant and similar). Most of the design does not care which switch sits underneath. This page
covers what does change, and how to add a new type without breaking the parts that work.

## What is generic and what is switch-specific

| Layer | Generic (reuse as is) | Switch-specific (you change this) |
|---|---|---|
| Firmware | Matter/Thread stack, Apple + Google pairing, battery reporting, servo power gating, calibration shell, retry and verify logic | Usually nothing: pulse widths are calibrated per unit. Kconfig switches cover sensor polarity and 3-way circuits |
| Electronics | XIAO, load switch, servo, battery, reed sensor | Where the magnet and reed sit |
| Drive train | Servo → crank → cam slider with a lost-motion window | Cam stroke and ramp angle, if your switch needs more or less travel |
| Mounting | Mount plate on the existing plate screws, snap-on housing | Screw spacing and opening size of other plate standards |
| **Interface** | – | **The cap**: the part your finger and the cam both push, which in turn moves the real switch |

The rule that keeps the switch **usable by hand** applies to every type. The servo must never be
mechanically tied to the switch. It moves the interface through the slider's **lost-motion
window**, then returns to neutral, where the window leaves the interface free to move both
ways. Keep that and you keep the manual override.

## Steps

### 1. Characterise the switch

Write down:

| What | How |
|---|---|
| Actuator kind | rocker, toggle lever, push-button (momentary or push-on/push-off), slide |
| Travel | angle (rocker, toggle) or distance (push, slide) between the two positions, measured at the point you will push |
| Force | press with a kitchen or luggage scale at that point; note the peak just before it snaps over |
| Pivot | for rockers and toggles: where the pivot axis is (height above the plate, position along the paddle) |
| Plate | opening size, screw spacing, gang pitch, plate thickness |
| Circuit | single switch, or 3-way / 4-way (more than one switch controls the light) |

The drive was sized for a rocker that needs up to **6 N at 25 mm from its pivot** (150 N·mm).
On Li-Po voltage an SG90 covers that with about 2.5× margin
([design.md §4](design.md#4-actuator-sg90--mg90s-micro-servo)). If your switch needs a lot more
torque about its pivot, lengthen the lever arm to the follower pin, or use the metal-gear MG90S.

### 2. Model the interface

Everything lives in `hardware/cad/smartswitch.scad`, modelled in installed position: origin at
the centre of the plate opening, +Z out of the wall. For a new type:

1. **Copy** `cap_body()` / `cap()` to `<type>_body()` / `<type>()` and add a selector, e.g.
   `switch_type = "decora"; // [decora, toggle]`, so the Decora parts stay unchanged.
2. Keep the **follower pin** where the slider can reach it: on the right side at
   `follower_y`, moving mostly in Z by about the cam's stroke (`cam_push`). Then the slider,
   crank and servo need no changes.
3. Replace `ref_rocker()` with a reference model of your switch, so the fit check has
   something to test against.
4. Keep the **position sensor's** geometry: the magnet's axis along the direction the interface
   moves it, and the reed switch at right angles to that axis, level with the magnet in one of
   the two positions. The CAD derives the reed's height from `magnet_y` and the rocker's tilt; a
   part that moves differently needs its own `reed_z`. Check the result with
   `python3 tools/reed_sensor.py --travel <mm> --gap <mm>`.
5. Ideas per type:
   - **Toggle lever (US standard toggle):** a yoke that rotates about the toggle's own pivot,
     with a slot that loosely surrounds the lever and a follower pin on the right. It works like the
     rocker cap, but with a slot where the cap has pads. You flip the yoke's paddle by hand.
   - **Push-button / push-push:** a plunger cap sliding in Z, with the follower pin on its side.
     Push-push switches toggle on every press, so build with `CONFIG_SMARTSWITCH_THREE_WAY=y`
     (every command then means "change state") and calibrate the `on` and `off` pulses to the
     same value, the one that presses the plunger (see step 4).
   - **Slide controls** (like the fan-speed slider next to the rocker in the reference photo): the
     cam slider already moves linearly. A carriage with a slot around the slide knob, driven
     through the same lost-motion window, is the starting point. Multi-position sliders need
     firmware work and are out of scope for v0.1.
6. **Other plate standards:** change `opening_w` / `opening_h`, `plate_screw_spacing`,
   `gang_pitch` and the mount's screw holes. For UK/EU square plates (screws 60.3 mm apart
   horizontally), the mount plate is new, but housing and mechanism can stay.

### 3. Check the fit

```bash
tools/export_stl.sh -D switch_type=\"toggle\"    # with the selector added in step 2
```

The script exports the STLs, then `tools/check_fit.py` places every part in all six mechanism states:
interface ON/OFF × slider neutral/push ON/push OFF. It fails if:

- any pair of parts that must not touch overlaps by more than 0.5 mm³;
- the cam does **not** reach the follower when it should push;
- the interface does **not** reach the switch.

Add your new parts to the `pairs` list in `check_fit.py`. Print only once it passes.

A switch that travels further than the Decora rocker makes the slider's travel longer than the
crank's reach. The model then stops with a message; steeper ramps (`cam_gamma`) shorten the travel
again, at the price of more servo torque.

### 4. Firmware options

Most switch types need no firmware change. Calibrate the pulse widths with the dev build
([build guide §5](build-guide.md#5-calibrate-the-servo)). Relevant Kconfig options in
`firmware/Kconfig`:

| Option | Use |
|---|---|
| `CONFIG_SMARTSWITCH_SENSOR_ACTIVE_MEANS_ON=n` | your layout closes the reed while the switch is **off** |
| `CONFIG_SMARTSWITCH_STATE_SENSOR=n` | no reed switch (Home app state then assumes every push worked) |
| `CONFIG_SMARTSWITCH_THREE_WAY=y` | 3-way circuits and push-push switches: each command means "change state", not "go to position" |
| `CONFIG_SMARTSWITCH_SERVO_PUSH_MS` / `RETURN_MS` | longer travel or slower servos |
| `CONFIG_SMARTSWITCH_ACTUATION_RETRIES` | how many times to retry if the sensor says the switch did not flip |

If you do change the logic in `firmware/src`, run `python3 firmware/tests/sim/run.py` before you
flash: it plays commands, presses and failed pushes on a simulated device
([firmware README](../firmware/README.md#test-without-hardware)).

### 5. Share it

Add `docs/switches/<type>.md` with photos, your measurements, the `-D` values or the new
`switch_type`, and the calibrated pulse widths. Open a pull request. Each switch type that works
for someone else makes the project more useful.
