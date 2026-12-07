# Build guide

From parts on the bench to "Hey Siri, turn off the light". Budget an evening for the first unit,
plus print time. Read [design.md](design.md) first if you want the why.

> **Safety:** you never open the electrical box and never touch the wiring. You only swap the two
> screws that hold the wall plate. If a plate screw has bare wire nearby, or the switch is loose
> in the box, stop and get it fixed first.

---

## 1. Measure your switch

The CAD defaults fit the common Decora rocker in the project photo. Check two numbers with
calipers, or a ruler and a business card:

| Parameter | What to measure | Default |
|---|---|---|
| `rocker_high` | height of the **raised** end of the rocker above the wall-plate surface | 4.5 mm |
| `rocker_low` | height of the **pressed-in** end above the wall-plate surface (0 if flush) | 0.5 mm |

Also confirm the switch matches the Decora standard (Leviton Decora, Lutron Claro, Legrand radiant…):

- the plate opening is about 33 × 67 mm;
- the two plate screws of that gang are **96.8 mm (3.81") apart**.

Measure `rocker_w` / `rocker_h` only if your paddle is unusual (defaults 29 × 61 mm).

If your numbers differ by more than ~0.3 mm, regenerate the STLs:

```bash
tools/export_stl.sh -D rocker_high=5.1 -D rocker_low=0.8
```

Or open `hardware/cad/smartswitch.scad` in OpenSCAD and use the **Customizer** panel. The export script
also reruns `tools/check_fit.py`, which must finish without a `COLLISION`, `NO DRIVE` or `NO CONTACT` line.

**3-way switch?** If the light is also controlled from another switch, the rocker position does not
say whether the light is on. Build the firmware with `CONFIG_SMARTSWITCH_THREE_WAY=y` (section 4).

## 2. Print

| Part | Layer | Walls / infill | Notes |
|---|---|---|---|
| mount | 0.2 | 4 walls, 40 % | back face on the bed (as exported) |
| housing | 0.2 | 3 walls, 20 % | front face on the bed, no supports |
| cap | 0.2 | 3 walls, 30 % | front face on the bed, no supports |
| slider | **0.12–0.16** | 100 % | flat; this is the precision part |
| crank | 0.12–0.16 | 100 % | pin up; the pocket bridges |

PETG is best (tougher snap lips and pins); PLA is fine indoors away from sunlight.

Check the parts before assembly:

- The cap's **follower pin** (right side, lower half) slides freely through the slider's window and its entry slot.
- The **crank pin** slides freely in the slider's fork.
- The cap's two **pivot pins** drop into the slots of the housing's side bosses.
- The **servo** (ears cut off, section 3) drops into its pocket in the housing: a rib on its left, a rib
  and a corner tab on its right, two stops below it.
- Two **magnets** slide into the round pocket on the back of the cap.

If anything binds, sand lightly or raise `clr` / `pin_clr` in the SCAD and reprint. If your servo's case is
larger than an SG90's, set `servo_L` / `servo_W` / `servo_H` to its size.

## 3. Electronics

### Wiring

```
                         XIAO nRF52840 (top view, USB-C up)
                         D0 ─────────────────────────── servo signal (orange/yellow)
                         D1 ─────────────────────────── load switch ON
                         D2 ──┬──────────────────────── reed switch ─── GND
                              └─ 10 MΩ ── 3V3
                         D3 ─────────────────────────── button ─── GND
   Li-Po (with PCM)
     red  ── BAT+ pad ──┬─────────────── load switch VIN
     black ── BAT- pad  ├─ 100 µF ─ GND
                        │                 load switch VOUT ─── servo red (+)
                        │                 load switch QOD  ─── VOUT (optional)
                        │                 load switch CT   ─── leave open
                        GND ──────────── load switch GND ─── servo brown/black (−)
```

Connections at a glance:

| From | To | Note |
|---|---|---|
| Battery red / black | XIAO **BAT+ / BAT−** pads (underside) | **Check polarity twice.** Reversed polarity destroys the charger |
| BAT+ | TPS22917 **VIN** and the + leg of the 100 µF capacitor | servo power comes straight from the cell |
| TPS22917 **VOUT** | servo **red** | |
| TPS22917 **ON** | XIAO **D1** | never leave ON unconnected. The chip's internal pull-down keeps the servo off while the XIAO resets or sits in its bootloader; a 100 kΩ from ON to GND is optional extra insurance |
| TPS22917 **GND** | XIAO **GND** | |
| servo **brown/black** | GND | |
| servo **orange/yellow** | XIAO **D0** | |
| reed switch | **D2** and GND; 10 MΩ from D2 to **3V3** | |
| button | **D3** and GND | internal pull-up |

Notes:

- **Load switch:** use the **pin names** from the TI datasheet's pin table for your part's marking (SOT-23-6 breakouts are labelled 1–6).
- **Discrete alternative:** AO3401A P-MOSFET (source → BAT+, drain → servo +), gate pulled up to BAT+ with 100 kΩ and pulled low by a 2N7002 whose gate is D1 (+ 100 kΩ to GND).
- **Wire routing:** use 30 AWG silicone wire. Every wire runs up the housing's **left** side; the right
  side belongs to the slider. Keep the wires against the open back of the housing (the mount plate side):
  they pass behind the cap's pivot boss and behind the reed cradle, then enter the top bay through the
  gap at the left end of the wall below it.
- **Insulation:** wrap the load-switch breakout and the battery tabs in Kapton.

### Prepare the servo

1. Cut the two mounting ears off flush (flush cutters, then a file).
2. Cut the single-arm horn so its arm reaches ~7.5 mm from the centre. Push it into the printed **crank's**
   pocket and glue it with a drop of CA. Don't put it on the servo yet; that happens at neutral in section 5.
3. Find the end of the case the cable leaves. It is the end the output shaft sits at, and it goes to the
   **bottom** of the housing.

## 4. Firmware

### Option A - pre-built images (fastest)

`releases/` holds two UF2 files built with the defaults (position sensor on, 1 s polling, Matter
test onboarding code):

- `smartswitch-v0.1.1-dev.uf2`: logs + calibration shell on the USB serial port. **Use this first.**
- `smartswitch-v0.1.1-release.uf2`: no logs, no USB serial, lowest power. Flash it once calibrated.

Both expect the reed switch to be fitted and working (section 5, step 5).

### Option B - build from source

1. Install the **nRF Connect SDK v3.4.0 toolchain** (3.2 GB; it brings west, CMake, the compiler
   and GN), either from nRF Connect for VS Code ("Manage toolchains") or with
   [nRF Util](https://www.nordicsemi.com/Products/Development-tools/nRF-Util). With nRF Util, open
   a toolchain shell and run the rest of these steps in it:

   ```bash
   nrfutil install sdk-manager
   nrfutil sdk-manager toolchain install --ncs-version v3.4.0
   nrfutil sdk-manager toolchain launch --ncs-version v3.4.0 --shell      # Linux, macOS
   nrfutil sdk-manager toolchain launch --ncs-version v3.4.0 --terminal   # Windows
   ```

2. Create the workspace. The manifest pins NCS v3.4.0 + Matter add-on v1.0.1, about 2.5 GB as
   shallow clones. On Windows create it close to the drive root, for example in `C:\ncs`: the
   longest path in the build is twice the workspace path plus about 195 characters, and Windows
   stops at 260.

   ```bash
   west init -m https://github.com/shivajreddy/smartswitch --mr main smartswitch-ws
   cd smartswitch-ws && west update --narrow -o=--depth=1
   ```

3. Build. The first build of each takes about 15 minutes:

   ```bash
   west build -b xiao_ble -d build-dev  smartswitch/firmware
   west build -b xiao_ble -d build-rel  smartswitch/firmware -- -DFILE_SUFFIX=release
   # options, e.g. a 3-way circuit or no reed switch:
   west build -b xiao_ble -d build-rel  smartswitch/firmware -- -DFILE_SUFFIX=release \
       -DCONFIG_SMARTSWITCH_THREE_WAY=y -DCONFIG_SMARTSWITCH_STATE_SENSOR=n
   ```

   Expected size: the release image is about 633 KB, 78.5 % of the application area.

### Flash (no debugger needed)

1. Plug the XIAO into USB-C and **double-tap its tiny reset button**. A USB drive appears (`XIAO-SENSE` or similar).
2. Copy the `.uf2` file onto it (`build-*/firmware/zephyr/zephyr.uf2`, or one from `releases/`). The board reboots by itself.

Re-flashing keeps the servo calibration and the Matter pairing: both live in the separate 32 KB settings area.

## 5. Calibrate the servo

Use the **dev** firmware and a serial terminal on the XIAO's USB port (any baud rate), e.g.
`screen /dev/ttyACM0` (Linux), `/dev/tty.usbmodem*` (macOS), PuTTY on Windows.

1. Connect the battery: the servo runs from the cell, not from USB. At boot the firmware moves
   the servo to neutral (1500 µs) and switches it off; the shaft stays there
   (`smartswitch jog 1500` repeats this). Now push the horn + crank onto the spline so the
   **crank arm points straight out from the servo's broad flat face**: away from the wall once
   installed, at right angles to the servo's long side. Fix it with the horn's centre screw, which
   passes through the crank's large centre hole.
2. Do the rest with the device assembled on the wall (section 6). You can reach the USB-C port at the top.
3. Commands:

   ```
   smartswitch status            # pulses, rocker sensor, battery voltage
   smartswitch jog 1500          # move to a pulse width, hold 0.8 s, park
   smartswitch set neutral 1480  # tweak neutral until the follower sits mid-pocket (cap moves freely)
   smartswitch jog 950           # try pushing; lower = more travel one way
   smartswitch set on 950        # the value that reliably flips the switch ON without straining
   smartswitch set off 2050      # same for OFF (if "on" turns it off, just swap the two values)
   smartswitch on / off          # full actuation test
   smartswitch save              # store in flash (survives re-flashing)
   ```

4. Aim for the **smallest** push that flips the switch every time, plus ~50 µs margin. If the servo
   buzzes at the end of a push, back off: it is fighting the rocker's end stop.
5. **Check the rocker sensor.** `smartswitch status` must print `rocker: ON` while the switch is on
   and `rocker: OFF` while it is off. Flip the cap by hand a few times and look again.
   - **ON in both positions:** the field is too strong for your reed. Take the housing off, slide the
     reed 2 mm along its cradle toward the pivot, and try again. If it reaches the end of the ribs,
     go the other way instead, past the middle: toward the top bay the field keeps falling.
   - **OFF in both positions:** slide the reed back until the magnet (it sits above the cap's top pad)
     faces the upper end of the glass. Check that both magnets are in the cap. Bridging D2 to GND
     must read ON; if it does not, the wiring is at fault. If all of that is right, the reed needs
     more field than the magnets give: fit one with a lower pull-in (10–15 AT).
   - Once it reads right in both positions, fix the reed with a dab of glue.

   Do not skip this. With a wrong reading the firmware concludes that its pushes fail and sets the
   Home tile back, and a light that reads OFF can no longer be switched off from the app. If you
   cannot get a reliable reading, build the firmware with `-DCONFIG_SMARTSWITCH_STATE_SENSOR=n`
   (section 4): the device then trusts every push and does not report manual presses.
   `python3 tools/reed_sensor.py` shows what field to expect at each position of the reed.
6. Check the battery voltage in `status` against a multimeter at BAT+/BAT−. If it is off by more
   than ~2 %, adjust the divider constants in `firmware/src/battery.cpp`.
7. Flash the **release** image for everyday use.

## 6. Assemble and mount

Everything goes in from the back. Lay the housing **face down** on the table; "down" below means
toward the front face. **Left and right are those of the finished device seen from the front**, so
they are mirrored while you work: with the USB opening pointing away from you, the right wall (the
slider's side) is on your left.

![The rocker sensor: the reed switch in its cradle and the cap's magnets in both rocker positions](images/sensor.png)

*The rocker sensor on the left wall, seen from the cap: mount plate below, top bay to the right.*

1. **Cap:** push the two 3 × 2 mm magnets, stacked, into the round pocket on the back of the cap (next
   to the left skirt, at the top pad) until they sit flush. Fix them with a drop of CA. Either way up works.
2. **Mechanism bay** (the lower part of the housing), in this order:
   - **Reed switch:** solder its two wires on first. Hold each lead with pliers next to the glass
     while you bend or trim it, or the seal cracks. Lay the glass in the cradle on the left wall (the
     two ribs between the pivot boss and the top bay), centred along the ribs. Do not glue it yet:
     section 5 settles its position.
   - **Servo:** seat it in its pocket, shaft (with the crank) toward the right wall and the shaft end
     toward the bottom wall. The cable leaves at that end: lead it to the left, round the corner of
     the servo and up between the pocket's left rib and the wall.
   - **Cap:** lower it in until both pivot pins sit at the end of the slots in the side bosses.
     Nothing clicks; on the wall the rocker keeps the cap in place.
   - **Slider:** lower it between the cap's right skirt and the ledge on the right wall. Its fork goes
     over the crank pin and its window over the cap's follower pin; both slots open downward. Then
     push it sideways against the wall, so that its stepped edge sits under the ledge.
3. **Top bay:**
   - **XIAO:** components down, toward the front face. Slide its USB-C into the top-wall opening; the LED then sits under the thin window. Its other end rests against the wall below the top bay, which takes the push of a USB plug.
   - **Button:** glue the tactile switch to the right of the XIAO, its plunger centred on the pinhole.
   - **Load switch and capacitor:** the load-switch breakout and the capacitor go in the space left of the XIAO.
   - **Battery:** last, on foam tape on the back of the XIAO, against the same wall. It must go in without force. The mount plate holds it in once the housing is on the wall.
   - Check that no wire crosses the cap's skirts or the slider.
4. **Test on the bench:** snap the mount plate onto the back: the slider's foot runs on it. Hold the
   housing face down, so the cap hangs at its working height. Run `smartswitch on` and `off`: the cap
   must rock both ways, and between moves it must rock freely by hand without moving the slider.
   Lever the plate off again at a pry notch.
5. **Mount plate on the wall:**
   - Remove the two plate screws of the switch's gang.
   - Hold the mount plate over the wall plate ("UP" at the top) and drive the two **6-32 × 5/8" flat-head** screws until snug. Plastic plates crack if over-tightened.
6. **Snap on:** push the housing straight onto the mount until the four lips click. To remove, lever
   a flat screwdriver into a pry notch at a bottom corner.

## 7. Pair with Apple Home and Google Home

A fresh device advertises over Bluetooth for 60 minutes after power-up. A short press of the
pinhole button reopens the window.

| Code | Value (development firmware) |
|---|---|
| QR payload | `MT:SAGA442C00KA0648G00` (`python3 tools/matter_codes.py --png qr.png` prints it) |
| Manual code | **3497-011-2332** |

All units built with the defaults share this test code. Pair them one at a time, and keep the
others unpowered or already commissioned.

### Apple Home (Siri)

1. Home app → **+** → **Add Accessory** → scan the QR code, or **More options** → enter the code.
2. Apple warns **"Uncertified Accessory"** → **Add Anyway**.
3. Name it like the light it controls ("Kitchen Light") and pick a room. Siri now works:
   *"Hey Siri, turn off the kitchen light."*

### Google Home (shared from Apple, Matter multi-admin)

Google Home only pairs devices that use a test Vendor ID if they match an integration in **your own**
Google Home Developer Console project. This is a one-time, free setup:

1. [console.home.google.com](https://console.home.google.com) → create a project → **Add Matter integration**.
2. Product name **SmartSwitch**, device type **Light**, Vendor ID **Test VID 0xFFF1**, Product ID **0x8010** → save.
3. In Apple Home, open the SmartSwitch → settings → **Turn On Pairing Mode** → copy the code it shows.
4. Google Home app → **+ Add** → **Device** → **Matter-enabled device** → enter that code. Use the same Google account as the console project.

You can also pair to Google first and share to Apple ("Linked Matter apps & services" in the device settings).

## 8. Troubleshooting

| Symptom | Fix |
|---|---|
| Can't find the device when pairing | Pairing window closed: press the pinhole button; within 1–2 m of the phone; one unit at a time |
| Google Home: "Can't reach device" / refuses | Developer Console integration missing, or VID/PID mismatch (0xFFF1 / 0x8010) |
| Servo moves, switch doesn't flip | Increase the on/off pulse widths (section 5), or the rocker needs more force: try an MG90S |
| Servo buzzes at the end of a push | Push too deep: reduce the pulse width ~50 µs |
| Servo moves, slider or cap does not | The servo has left its pocket or the slider has dropped behind the ledge: reseat them (section 6) |
| Cap feels stiff by hand | Neutral is off-centre: `smartswitch set neutral …` until the follower floats in the pocket |
| Home app state wrong after a manual press, or the tile jumps back after a command | The rocker sensor reads wrong. `status` shows the live reading: retune the reed (section 5, step 5) |
| USB-C plug does not seat | The XIAO has slid down: push it back against the top wall, and check that it rests on the wall below the top bay |
| Battery % drops fast | Measure the average current with a Power Profiler Kit or similar. With the release build and no switching it should be about 35 µA ([power budget](power-budget.md)). Much more usually means the dev build is still flashed, the LED stays on, or the servo is not switched off |
| Factory reset | Hold the pinhole button for 6 s: after 3 s the LED starts blinking; keep holding. Releasing during the blinking cancels |
