#!/usr/bin/env python3
"""SmartSwitch battery-life estimate.

Every number below is an input you can override on the command line. The radio figures are
Nordic's measured Thread sleepy-end-device numbers for the nRF52840 (nRF Connect SDK
"OpenThread power consumption" page: 3.18 uA sleep, 21.0 uC per data poll at 3.0 V, 0 dBm).
Everything else is an estimate - measure your build with a Power Profiler Kit (or a uCurrent)
and plug the results back in.

    python3 tools/power_budget.py
    python3 tools/power_budget.py --battery-mah 600 --poll-s 2 --actuations-per-day 6 --markdown
"""
import argparse


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--battery-mah', type=float, default=500, help='nominal Li-Po capacity')
    ap.add_argument('--usable', type=float, default=0.9, help='fraction usable above the 3.35 V cut-off')
    ap.add_argument('--self-discharge-pct-month', type=float, default=2.0)
    # sleep floor, uA
    ap.add_argument('--soc-sleep-ua', type=float, default=3.18, help='nRF52840 System ON idle with RTC (Nordic)')
    ap.add_argument('--vbat-divider-ua', type=float, default=2.8, help='XIAO 1M/510k divider kept enabled')
    ap.add_argument('--board-ua', type=float, default=2.0, help='XIAO regulator, charger leakage, QSPI flash in power-down')
    ap.add_argument('--load-switch-ua', type=float, default=0.5, help='servo power switch when off')
    ap.add_argument('--reed-ua', type=float, default=0.2, help='10 MOhm pull-up, reed closed half the time')
    # Thread polling
    ap.add_argument('--poll-s', type=float, default=1.0, help='CONFIG_CHIP_ICD_SLOW_POLL_INTERVAL / 1000')
    ap.add_argument('--poll-uc', type=float, default=22.0, help='charge per data poll (21 uC at 0 dBm; a bit more at +4 dBm)')
    # Matter traffic
    ap.add_argument('--controllers', type=int, default=2, help='hubs subscribed (e.g. Apple + Google)')
    ap.add_argument('--report-interval-s', type=float, default=600, help='CONFIG_CHIP_ICD_IDLE_MODE_DURATION')
    ap.add_argument('--report-mc', type=float, default=1.0, help='charge per subscription report incl. active window')
    # actuation
    ap.add_argument('--actuations-per-day', type=float, default=10)
    ap.add_argument('--servo-ma', type=float, default=250, help='average servo current while moving')
    ap.add_argument('--servo-s', type=float, default=0.88, help='servo powered time per actuation (push + return)')
    ap.add_argument('--command-mc', type=float, default=2.0, help='Matter command + report per actuation')
    ap.add_argument('--manual-presses-per-day', type=float, default=5)
    ap.add_argument('--markdown', action='store_true')
    a = ap.parse_args()

    floor_ua = a.soc_sleep_ua + a.vbat_divider_ua + a.board_ua + a.load_switch_ua + a.reed_ua
    poll_ua = a.poll_uc / a.poll_s
    report_ua = a.controllers * a.report_mc * 1000 / a.report_interval_s
    act_mc = a.servo_ma * a.servo_s + a.command_mc
    act_ua = a.actuations_per_day * act_mc * 1000 / 86400
    manual_ua = a.manual_presses_per_day * a.report_mc * a.controllers * 1000 / 86400
    total_ua = floor_ua + poll_ua + report_ua + act_ua + manual_ua

    mah_per_day = total_ua * 24 / 1000
    self_dis_mah_day = a.battery_mah * a.self_discharge_pct_month / 100 / 30
    days = a.battery_mah * a.usable / (mah_per_day + self_dis_mah_day)

    rows = [
        ('Sleep floor (SoC + divider + board + switch + reed)', floor_ua),
        (f'Thread polling ({a.poll_uc:g} uC every {a.poll_s:g} s)', poll_ua),
        (f'Subscription reports ({a.controllers} hubs, every {a.report_interval_s:g} s)', report_ua),
        (f'Actuations ({a.actuations_per_day:g}/day x {act_mc:.0f} mC)', act_ua),
        (f'Manual presses reported ({a.manual_presses_per_day:g}/day)', manual_ua),
    ]
    if a.markdown:
        print('| Load | Average current |')
        print('|---|---:|')
        for name, ua in rows:
            print(f'| {name} | {ua:.1f} uA |')
        print(f'| **Total** | **{total_ua:.1f} uA** ({mah_per_day:.2f} mAh/day) |')
        print()
        print(f'**{a.battery_mah:g} mAh battery -> about {days:.0f} days ({days / 30.4:.1f} months)** '
              f'including {a.self_discharge_pct_month:g} %/month self-discharge and {100 * (1 - a.usable):.0f} % reserve.')
    else:
        for name, ua in rows:
            print(f'{name:60s} {ua:7.1f} uA')
        print(f'{"Total":60s} {total_ua:7.1f} uA  = {mah_per_day:.2f} mAh/day')
        print(f'Battery {a.battery_mah:g} mAh -> {days:.0f} days ({days / 30.4:.1f} months)')


if __name__ == '__main__':
    main()
