# Power budget

**Estimate: 8–10 months per charge** (500–600 mAh cell, 10 switchings a day, Apple Home and Google
Home both connected). This is a calculation, not a measurement. The radio figures are Nordic's
measured numbers for the nRF52840; the board figures are estimates until someone measures a built
unit (see [Measuring your unit](#measuring-your-unit)).

All numbers come from [`tools/power_budget.py`](../tools/power_budget.py). Every input is a
command-line option, so you can plug in your own measurements.

## Where the current goes (defaults)

```
python3 tools/power_budget.py --markdown
```

| Load | Average current |
|---|---:|
| Sleep floor (SoC + divider + board + switch + reed) | 8.7 uA |
| Thread polling (22 uC every 1 s) | 22.0 uA |
| Subscription reports (2 hubs, every 600 s) | 3.3 uA |
| Actuations (10/day x 222 mC) | 25.7 uA |
| Manual presses reported (5/day) | 0.1 uA |
| **Total** | **59.8 uA** (1.44 mAh/day) |

**500 mAh battery → about 254 days (8.4 months)**, including 2 %/month self-discharge and a 10 %
reserve below the 3.35 V cut-off.

What the lines mean:

- **Sleep floor:** the nRF52840 idling with its RTC running (3.18 µA, Nordic), plus:
  - the XIAO's battery-voltage divider, which stays connected (~2.8 µA);
  - regulator, charger and flash leakage (~2 µA, estimated);
  - the load switch when off and the reed pull-up (<1 µA).
- **Thread polling:** a sleepy end device wakes once a second to ask its parent router (your HomePod,
  Apple TV or Nest) whether a command is waiting. That 1 s interval
  (`CONFIG_CHIP_ICD_SLOW_POLL_INTERVAL`) is also the worst-case delay before the switch reacts.
- **Subscription reports:** each connected ecosystem keeps a subscription alive, and the device
  checks in every 10 minutes (`CONFIG_CHIP_ICD_IDLE_MODE_DURATION`).
- **Actuations:** the servo draws roughly 250 mA for under a second per switching. Few switchings,
  but each one is expensive. On a busy switch this becomes the biggest item.

## Scenarios

| Change from the defaults | Battery life |
|---|---:|
| None (500 mAh, 1 s poll, 10 switchings/day) | 254 days (8.4 months) |
| 600 mAh cell | 294 days (9.7 months) |
| Poll every 0.5 s (snappier) | 196 days (6.4 months) |
| Poll every 2 s (up to 2 s delay) | 299 days (9.8 months) |
| 4 switchings a day | 322 days (10.6 months) |
| 30 switchings a day | 150 days (4.9 months) |
| Only one ecosystem (Apple **or** Google) | 260 days (8.6 months) |
| 600 mAh, 2 s poll, 4 switchings a day | 449 days (14.8 months) |

Reproduce any row, for example:

```
python3 tools/power_budget.py --battery-mah 600 --poll-s 2 --actuations-per-day 4
```

To change the polling interval in the firmware, set `CONFIG_CHIP_ICD_SLOW_POLL_INTERVAL` (ms) in
`firmware/prj_release.conf` or on the build command line.

## What keeps it low

- **Thread, not Wi-Fi.** A Wi-Fi switch would last days on this battery. Matter over Thread as a
  sleepy end device is the only Apple- and Google-compatible option that lasts months.
- **The servo is fully unpowered between moves.** The TPS22917 load switch cuts its supply. An idle
  SG90/MG90S otherwise draws 5–10 mA, which would flatten the cell in a few days.
- **The release build switches off logging, the USB serial console and the UART.** The dev build's
  USB stack alone costs far more than everything above.
- **The status LED only blinks while pairing.**
- **The reed pull-up is 10 MΩ**, and the rocker is sensed with edge interrupts (GPIO SENSE), not by polling.
- **The battery is measured every 30 minutes** (`CONFIG_SMARTSWITCH_BATTERY_INTERVAL_MIN`), and
  never right after a move, while the cell is still sagging.

## Charging

The XIAO's BQ25101 charges the cell from USB-C at 100 mA. The board defaults to 50 mA; the
firmware pulls P0.13 low to select 100 mA, a gentle 0.2 C for a 500 mAh cell. Charging from
empty takes about 5–6 hours. You can charge it on the wall:
the USB-C port is reachable at the top of the housing. Apple Home and Google Home show the
battery level, and the device reports "Warning" below 20 % and "Critical" below 10 %.

Below 3.35 V (`CONFIG_SMARTSWITCH_BATTERY_CUTOFF_MV`) the firmware stops driving the servo, so the
cell is protected and the Home apps keep showing the real switch state. The cell's own protection
board is the last line of defence.

## Measuring your unit

The estimate is only as good as its inputs. To check a built unit:

1. Flash the **release** image.
2. Power the XIAO's BAT+/BAT− from a Power Profiler Kit II (source mode, 3.8 V) or through a
   µCurrent in series with the cell.
3. Pair it, leave it idle for 10 minutes, and record the average.
   Expect about 35 µA: the sleep floor plus polling plus reports.
4. Toggle it 10 times from the Home app and record the charge per switching.
5. Re-run the tool with what you measured, e.g.
   `python3 tools/power_budget.py --board-ua 4.0 --servo-ma 310 --servo-s 0.9`

Please share measurements (open an issue): they make this page better for everyone.
