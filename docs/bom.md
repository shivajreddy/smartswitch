# Bill of materials (one SmartSwitch)

Prices are typical single-unit US retail in December 2026; multi-packs bring the per-unit cost
down a lot. Total is about **$20**.

## Electronics

| Qty | Part | Notes | ~USD |
|---:|---|---|---:|
| 1 | **Seeed Studio XIAO nRF52840** (SKU 102010448, *not* the Sense) | nRF52840 + BQ25101 Li-Po charger + USB-C + UF2 bootloader | 9.90 |
| 1 | **Micro servo MG90S** (or SG90) | 23 × 12.2 × 22.7 mm body; metal-gear MG90S preferred. The mounting ears get cut off | 2.50 |
| 1 | **1S Li-Po pouch with protection board, 802040** (8 × 20 × 40 mm, 500–600 mAh) | Must have a PCM (protection circuit). The bay takes at most 8.5 × 20.5 × 41.5 mm including the PCM: measure before you buy, and skip 9 mm cells, which leave no room to swell. JST plug not needed | 5.00 |
| 1 | **TPS22917DBVR** load switch (SOT-23-6) + SOT-23-6 breakout board | Cuts servo power between moves (10 nA when off). Alternative: AO3401A P-MOSFET + 2N7002 N-MOSFET + 2 × 100 kΩ | 0.80 |
| 1 | 100 µF 6.3 V capacitor (electrolytic ≤ 6.3 mm dia, or 1206 ceramic) | Buffers the servo's start-up current, on the battery side of the load switch | 0.10 |
| 1 | Reed switch, normally open, glass 2 × 14 mm, pull-in 10–25 AT (e.g. MKA-14103; where the seller sorts them by pull-in, take 10–15 or 15–20 AT) | Rocker position sensor. A sensitive reed is the safe choice: its position can be tuned for a weaker field, not for a stronger one. The pre-built firmware expects the sensor; to leave it out, build with `CONFIG_SMARTSWITCH_STATE_SENSOR=n` | 0.30 |
| 2 | Neodymium disc magnets 3 × 2 mm, magnetised through the thickness (N35–N52) | Stacked in the pocket on the back of the cap | 0.10 |
| 1 | 10 MΩ resistor (1/8 W or 0603) | Reed pull-up: 0.3 µA when closed | 0.01 |
| 1 | Low-profile 6 × 6 mm tactile switch (≤ 4.3 mm tall) or 4.5 × 4.5 mm | Pair / factory-reset button behind the front pinhole | 0.05 |
| — | 30 AWG silicone wire (red, black, 3 colours) | ~40 cm | 0.20 |

## Hardware

| Qty | Part | Notes | ~USD |
|---:|---|---|---:|
| 2 | **#6-32 × 5/8" flat-head (82°) machine screws** | Replace the two wall-plate screws of this gang; white/painted look best | 0.30 |
| — | Foam double-sided tape, a little CA glue, Kapton tape | Battery/XIAO retention, horn-to-crank glue, insulation | — |

## Printed parts (PETG recommended, PLA fine indoors)

| Part | STL | Print orientation | Notes |
|---|---|---|---|
| Mount plate | `hardware/stl/mount.stl` | back face down (as exported) | 2.4 mm, 100 % infill or 4 perimeters |
| Housing | `hardware/stl/housing.stl` | front face down (as exported) | 3 perimeters, 20 % infill, no supports |
| Rocker cap | `hardware/stl/cap.stl` | front face down (as exported) | 3 perimeters; pins print horizontally |
| Cam slider | `hardware/stl/slider.stl` | flat (as exported) | **0.12–0.16 mm layers**, 100 % infill: the cam window is the precision part |
| Crank | `hardware/stl/crank.stl` | pin up (as exported) | 100 % infill; the horn pocket bridges |

About 30 g of filament in total (housing ~17 g, cap ~9 g, mount ~6 g, slider + crank ~1 g).

## Tools

- 3D printer (FDM, 0.4 mm nozzle)
- Fine soldering iron (the SOT-23 load switch and the XIAO's battery pads are small)
- Flush cutters (trim the servo ears and the horn arm), small Phillips and flat screwdrivers
- Multimeter; optional: a Power Profiler Kit II or similar to measure the real sleep current
- A computer with the nRF Connect SDK toolchain (see the build guide) and a USB-C cable
