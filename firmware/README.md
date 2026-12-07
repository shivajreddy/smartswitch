# SmartSwitch firmware

Matter-over-Thread firmware for the Seeed XIAO nRF52840. To Apple Home and Google Home the device
is an **On/Off Light** with a **battery**; behind the scenes it drives a servo that pushes the real
wall switch.

- nRF Connect SDK **v3.4.0** + Matter add-on **ncs-matter v1.0.1** (Matter 1.6), Zephyr 4.4
- Thread **sleepy end device**, Matter ICD "short idle time": polls every 1 s, checks in every 10 min
- No MCUboot and no OTA, so it fits next to the XIAO's UF2 bootloader. Flashing means drag and drop (see the [build guide](../docs/build-guide.md#4-firmware))

## Layout

| File | What it does |
|---|---|
| `src/main.cpp` | entry point |
| `src/app_task.cpp/.h` | glues the Matter OnOff attribute to the actuator, sensor and battery; LED status; pairing |
| `src/actuator.cpp/.h` | servo state machine: power on → push → return to neutral → power off (load switch on D1, PWM on D0) |
| `src/state_sensor.cpp/.h` | reed switch on D2 with edge interrupts and debounce: is the rocker really on? |
| `src/battery.cpp/.h` | Li-Po voltage through the XIAO's divider (P0.31), percent curve, 100 mA charge select |
| `src/settings_store.cpp/.h` | calibrated pulse widths in flash (settings subsystem) |
| `src/shell_cmds.cpp` | `smartswitch …` calibration shell (dev build only) |
| `src/zcl_callbacks.cpp` | Matter attribute-change and cluster-init hooks |
| `src/default_zap/` | data model (`smartswitch.zap`) and the code generated from it |
| `boards/xiao_ble.overlay` | pin map: servo PWM, servo power, reed, button, ADC |
| `prj.conf` / `prj_release.conf` | dev (logs + USB shell) / release (no logs, no USB serial, lowest power) |
| `Kconfig` | SmartSwitch options and the Thread/ICD settings |
| `tests/sim/` | the application logic on a simulated device ([below](#test-without-hardware)) |

## Build

From a west workspace created with this repo's manifest (see the build guide):

```bash
west build -b xiao_ble -d build-dev smartswitch/firmware                              # dev
west build -b xiao_ble -d build-rel smartswitch/firmware -- -DFILE_SUFFIX=release     # release
```

The output is `build-*/firmware/zephyr/zephyr.uf2`. Sizes at v0.1.1:

| Build | Flash (of 788 KB) | RAM (of 256 KB) |
|---|---:|---:|
| release | 633 KB (78.5 %) | 154 KB (59 %) |
| dev | 668 KB (83 %) | 165 KB (63 %) |

The images in [`releases/`](../releases) are these two builds. They have not run on a device yet.

## Test without hardware

`tests/sim/` runs the real `app_task.cpp`, `actuator.cpp`, `state_sensor.cpp` and `zcl_callbacks.cpp`
on a simulated device: stand-ins for Zephyr and Matter, a virtual clock, and a model of the servo,
the rocker, the reed switch and the battery. It needs Python and a C++20 compiler (g++, clang++ or
Visual Studio), not the SDK:

```bash
python3 firmware/tests/sim/run.py
```

The script builds the four combinations of `SMARTSWITCH_THREE_WAY` and `SMARTSWITCH_STATE_SENSOR`.
Each one plays a set of directed cases and 200 random runs: hub commands in quick succession,
presses by hand, pushes that fail, a sagging battery, the calibration shell. At every quiet moment
it checks that the Home tile matches the rocker and that the rocker is where those events should
have left it. A failure prints the events that led to it and how to replay them.

Run it after every change to the logic in `src/`. It does not cover timing inside the SDK, the
radio, or one thread interrupting another in the middle of a function, so it does not replace a
test on the device.

## Options (`firmware/Kconfig`)

Set them in a `.conf` file or on the command line (`-DCONFIG_SMARTSWITCH_THREE_WAY=y`).

| Option | Default | Meaning |
|---|---|---|
| `SMARTSWITCH_SERVO_NEUTRAL_US` / `_ON_US` / `_OFF_US` | 1500 / 900 / 2100 | default pulse widths; the calibrated values in flash take precedence |
| `SMARTSWITCH_SERVO_POWER_SETTLE_MS` | 30 | servo power-up time before the first pulse |
| `SMARTSWITCH_SERVO_PUSH_MS` / `_RETURN_MS` | 450 / 400 | time allowed for the push and for the return to neutral |
| `SMARTSWITCH_STATE_SENSOR` | y | reed switch fitted |
| `SMARTSWITCH_SENSOR_ACTIVE_MEANS_ON` | y | reed closed = switch on |
| `SMARTSWITCH_SENSOR_DEBOUNCE_MS` | 60 | |
| `SMARTSWITCH_ACTUATION_RETRIES` | 1 | extra pushes if the sensor says the switch did not flip |
| `SMARTSWITCH_THREE_WAY` | n | 3-way circuits: every command means "flip the rocker" |
| `SMARTSWITCH_BATTERY_INTERVAL_MIN` | 30 | battery measurement interval |
| `SMARTSWITCH_BATTERY_CUTOFF_MV` | 3350 | below this the servo is not driven |
| `CHIP_ICD_SLOW_POLL_INTERVAL` | 1000 ms | worst-case command latency vs battery life ([power budget](../docs/power-budget.md)) |

## How it behaves

| Event | What happens |
|---|---|
| Apple Home / Google Home turns it on/off | push toward that side, return to neutral, cut servo power. With the sensor: check the rocker 160 ms later, retry once, and if it still did not flip, report the real state |
| Someone presses the cap by hand | the reed switch sees it, and the OnOff attribute follows, so both Home apps update |
| Someone presses the cap during the 0.4 s a push takes to return | looks like a push that did not hold: the firmware pushes once more |
| Command for the position it is already in | nothing moves (with the sensor); without the sensor it pushes anyway, which is harmless |
| Battery below 3.35 V | no servo movement; the attribute keeps showing the real rocker state; the Home apps show a critical battery |
| Boot | servo parks at neutral; the attribute syncs from the rocker; battery is measured |
| 3-way circuit (`SMARTSWITCH_THREE_WAY`) | boot keeps the stored attribute and notes which side of the rocker goes with it; from then on the two change together |

| Button (pinhole) | Action |
|---|---|
| Short press, not yet paired | reopen the pairing window (Bluetooth LE advertising, 60 min) |
| Hold 3 s | LED starts blinking: factory reset armed (release to cancel) |
| Hold 6 s | factory reset: forget all Home ecosystems, keep the servo calibration |

| LED | Meaning |
|---|---|
| short blink every second | waiting to be paired |
| fast blinking | phone connected, pairing in progress |
| off | normal operation (saves power) |

## Data model

- **Endpoint 0:** Root Node.
  - Descriptor, Basic Information, Access Control, General Commissioning, Network Commissioning (Thread), Administrator Commissioning, Operational Credentials, Group Key Management, General/Thread Network Diagnostics.
  - **ICD Management** (short idle time).
- **Endpoint 1:** On/Off Light (0x0100) + Power Source (0x0011, battery feature).
  - Identify, Groups, **On/Off**, Descriptor.
  - **Power Source**, reporting battery voltage, percent and charge level.

Regenerate the code after editing `smartswitch.zap` (from the workspace root):

```bash
west zap-gui -j smartswitch/firmware/src/default_zap/smartswitch.zap        # edit
west zap-generate -z smartswitch/firmware/src/default_zap/smartswitch.zap   # regenerate
```

`tools/make_zap.py` shows how the .zap was assembled from the Nordic light_bulb, light_switch
and smoke_co_alarm samples.

## Onboarding codes and certification

The firmware uses the **Matter test** vendor ID (0xFFF1), product ID 0x8010, passcode 20202021 and
discriminator 3840:

- QR payload: `MT:SAGA442C00KA0648G00`
- manual pairing code: **3497-011-2332**

`python3 tools/matter_codes.py --png qr.png` regenerates the codes and draws a QR image.
Apple Home shows these devices as "Uncertified Accessory"; Google Home needs a free Developer
Console integration ([build guide §7](../docs/build-guide.md#7-pair-with-apple-home-and-google-home)).

Shared test codes are fine for a home project. For anything you hand out, generate per-device
**factory data** (unique passcode, discriminator and device attestation certificates;
`CONFIG_CHIP_FACTORY_DATA`). Selling a Matter product requires CSA membership, a real vendor ID and
certification.

## Changes in v0.1.1

- **The charger's status pin is left alone.** The board file runs a PWM LED on P0.17, which on the
  XIAO is the charger's charge-status output. v0.1.0 enabled that PWM and drove the pin; the
  overlay now disables `pwm0`.
- **`CONFIG_SMARTSWITCH_STATE_SENSOR=n` builds.** v0.1.0 did not compile without the sensor.
- **One account of where the rocker belongs.** Commands, presses by hand and the check after each
  push now work from a single value; v0.1.0 kept two that could disagree. In v0.1.0:
  - with `SMARTSWITCH_THREE_WAY`, two commands in quick succession left the light and the Home tile
    out of step;
  - a press by hand within 0.16 s after a push was pushed back, and the tile then showed the wrong
    state;
  - a command that needed no push could be undone by the check of the push before it.
- **Calibration jogs** (`smartswitch jog`) no longer take the place of a queued push, and a jog
  that flips the rocker is reported like a press by hand.

The first two were found by building, the rest by the [simulated device](#test-without-hardware),
on which v0.1.0 fails and v0.1.1 passes.
