# SmartSwitch

A small, battery-powered robot that sits **on top of an ordinary wall switch** and flips it for
Apple Home (Siri) and Google Home. No wiring, no hub of its own, no adhesive. You can still press
it by hand, exactly like the original switch.

![SmartSwitch mounted on the left gang of a 2-gang Decora plate](docs/images/installed.png)

| | |
|---|---|
| **Works with** | Apple Home / Siri, Google Home, plus any other Matter controller (Alexa, SmartThings, Home Assistant). Native **Matter over Thread**. Uses the Thread border router you already have (HomePod mini/HomePod 2, Apple TV 4K, Nest Hub 2nd gen/Max, Nest Wifi Pro) |
| **Switch type (v1)** | US **Decora / rocker** switches (NEMA WD-6 openings). Parametric CAD, so other types can be added |
| **Size** | 44 × 116 × 18 mm. Stays inside **one 46 mm gang**, so neighbouring switches and controls remain usable |
| **Mounting** | A printed mount plate held by the wall plate's own two screws (swap in 6-32 × 5/8" flat heads). Fully reversible and renter-friendly |
| **Manual use** | Press the cap like a normal rocker. The motor parks clear of it after every move, so you never fight the servo |
| **Power** | 500–600 mAh Li-Po, **USB-C charging in place**. Estimated **8–10 months per charge** at 10 switchings a day ([power budget](docs/power-budget.md)) |
| **Cost** | About **$20** in parts, ~30 g of filament ([BOM](docs/bom.md)) |

> **Status: v0.1 design, not yet built.** The firmware compiles for the XIAO nRF52840 (release
> build: 633 KB, 78.5 % of the application flash; 154 KB RAM), and its switching logic passes a
> [test on a simulated device](firmware/README.md#test-without-hardware). Ready-to-flash images are
> in [`releases/`](releases). The CAD passes an automated collision check in every cap and slider
> position. No unit has been printed, flashed or measured yet. Expect to tune the servo pulse widths,
> the position of the reed switch and maybe a few CAD clearances on the first build
> ([build guide](docs/build-guide.md)).

## How it works

![Internals: servo, crank, cam slider, cap, battery, XIAO](docs/images/internals.png)

1. The **mount plate** goes over your wall plate, using the plate's own screw holes.
2. The **housing** snaps onto it. A **rocker cap** pivots in the housing's front window. Two pads on
   the back of the cap rest on the real rocker, so pressing the cap presses the switch.
3. An **SG90/MG90S servo** turns a small **crank**. The crank drives a **cam slider** up or down
   along the side of the cap.
4. The slider's Z-shaped window catches a **follower pin** on the cap and rocks it ON or OFF. Then
   the slider returns to neutral, where its pocket leaves the cap completely free. That is how
   manual presses keep working (a "lost-motion" drive).
5. A **reed switch** watches a magnet in the cap. Manual presses therefore show up in the Home app,
   and every motorised push is verified.
6. A **Seeed XIAO nRF52840** runs Matter over Thread as a sleepy end device (Matter ICD, short idle
   time). It wakes for about 1 ms each second to check for commands, and powers the servo only
   while it moves.

![The six phases of the cam drive](docs/images/mechanism_states.png)

## Repository layout

```
docs/                 design notes, BOM, build guide, power budget, adding switch types
firmware/             nRF Connect SDK (Matter add-on) application for the XIAO nRF52840
  src/                app_task (Matter glue), actuator (servo), state_sensor (reed), battery
  src/default_zap/    Matter data model: On/Off Light + Power Source + ICD Management
  boards/xiao_ble.overlay   pin assignments
  tests/sim/          the application logic on a simulated device (no SDK needed)
hardware/
  cad/smartswitch.scad      parametric OpenSCAD model (all parts + fit-check views)
  stl/                      printable parts (mount, housing, cap, slider, crank)
releases/             pre-built firmware: v0.1.1 dev (calibration shell) and release UF2 images
tools/                export_stl.sh, check_fit.py, reed_sensor.py, render_images.py, power_budget.py,
                      matter_codes.py, make_zap.py
west.yml              pins nRF Connect SDK v3.4.0 + Matter add-on v1.0.1
```

## Quick start

1. **Measure your rocker** (2 numbers) and print the five parts:
   [build guide §1–2](docs/build-guide.md#1-measure-your-switch).
2. **Wire** the XIAO, servo, power switch, reed switch and battery: [§3](docs/build-guide.md#3-electronics).
3. **Flash** the firmware. Double-tap reset and drag a `.uf2` from [`releases/`](releases) onto the
   XIAO's USB drive, or build your own; no debugger needed: [§4](docs/build-guide.md#4-firmware).
4. **Calibrate** the servo over USB serial: [§5](docs/build-guide.md#5-calibrate-the-servo).
5. **Assemble and mount**: [§6](docs/build-guide.md#6-assemble-and-mount).
6. **Pair** with Apple Home, then share to Google Home: [§7](docs/build-guide.md#7-pair-with-apple-home-and-google-home).

## Roadmap

- [ ] v0.1 build: print, assemble, calibrate, measure real current with a power profiler
- [ ] Field-test manual override and long-term reliability (1,000+ cycles)
- [ ] Per-device onboarding codes (Matter factory data) instead of the shared test code
- [ ] Toggle-switch profile (see [adding a switch type](docs/adding-a-switch-type.md))
- [ ] v2 custom PCB (nRF52840 module + load switch + charger): smaller, cheaper, no hand wiring

## License

MIT for everything authored here (firmware, tools, CAD). Generated Matter data-model files and the
`chip_project_config.h` template keep their original license headers (Apache-2.0 /
LicenseRef-Nordic-5-Clause, which allows use on Nordic SoCs).
