/*
 * SmartSwitch - calibration shell (development build only, USB serial console).
 *
 *   smartswitch status              pulses, rocker sensor, battery
 *   smartswitch on | off            run a full actuation
 *   smartswitch jog <us> [ms]       move the servo to a pulse width, hold, then park
 *   smartswitch set <neutral|on|off> <us>   change a pulse width (not saved yet)
 *   smartswitch save                store the pulse widths in flash
 *
 * SPDX-License-Identifier: MIT
 */

#include "actuator.h"
#include "app_task.h"
#include "battery.h"
#include "settings_store.h"
#include "state_sensor.h"

#include <zephyr/shell/shell.h>

#include <cstdlib>
#include <cstring>

using namespace SmartSwitch;

namespace
{
int CmdStatus(const struct shell *sh, size_t, char **)
{
	const ServoPulses p = Actuator::Instance().GetPulses();
	shell_print(sh, "servo us: neutral=%u on=%u off=%u busy=%d", p.neutralUs, p.onUs, p.offUs,
		    Actuator::Instance().IsBusy());
	if (StateSensor::Instance().IsPresent()) {
		shell_print(sh, "rocker: %s", StateSensor::Instance().ReadNow() ? "ON" : "OFF");
	}
	const int mv = Battery::Instance().MeasureMv();
	shell_print(sh, "battery: %d mV (%u %%)", mv, mv > 0 ? Battery::PercentFromMv(mv) : 0);
	return 0;
}

/* Run on the Matter thread so the OnOff attribute and the verify logic stay consistent. */
int CmdOn(const struct shell *, size_t, char **)
{
	chip::DeviceLayer::SystemLayer().ScheduleLambda([] { AppTask::Instance().ShellPush(true); });
	return 0;
}

int CmdOff(const struct shell *, size_t, char **)
{
	chip::DeviceLayer::SystemLayer().ScheduleLambda([] { AppTask::Instance().ShellPush(false); });
	return 0;
}

int CmdJog(const struct shell *sh, size_t argc, char **argv)
{
	const long us = strtol(argv[1], nullptr, 10);
	const long ms = argc > 2 ? strtol(argv[2], nullptr, 10) : 800;
	if (us < 400 || us > 2600 || ms < 50 || ms > 5000) {
		shell_error(sh, "usage: jog <400..2600 us> [50..5000 ms]");
		return -EINVAL;
	}
	Actuator::Instance().Jog(static_cast<uint16_t>(us), static_cast<uint32_t>(ms));
	return 0;
}

int CmdSet(const struct shell *sh, size_t, char **argv)
{
	const long us = strtol(argv[2], nullptr, 10);
	if (us < 400 || us > 2600) {
		shell_error(sh, "pulse must be 400..2600 us");
		return -EINVAL;
	}
	ServoPulses p = Actuator::Instance().GetPulses();
	if (strcmp(argv[1], "neutral") == 0) {
		p.neutralUs = static_cast<uint16_t>(us);
	} else if (strcmp(argv[1], "on") == 0) {
		p.onUs = static_cast<uint16_t>(us);
	} else if (strcmp(argv[1], "off") == 0) {
		p.offUs = static_cast<uint16_t>(us);
	} else {
		shell_error(sh, "which: neutral | on | off");
		return -EINVAL;
	}
	Actuator::Instance().SetPulses(p);
	shell_print(sh, "ok (run 'smartswitch save' to keep it)");
	return 0;
}

int CmdSave(const struct shell *sh, size_t, char **)
{
	const int err = SettingsStore::Save(Actuator::Instance().GetPulses());
	shell_print(sh, err ? "save failed: %d" : "saved", err);
	return err;
}
} /* namespace */

SHELL_STATIC_SUBCMD_SET_CREATE(sub_smartswitch,
			       SHELL_CMD(status, NULL, "Show calibration, rocker and battery", CmdStatus),
			       SHELL_CMD(on, NULL, "Push the switch ON", CmdOn),
			       SHELL_CMD(off, NULL, "Push the switch OFF", CmdOff),
			       SHELL_CMD_ARG(jog, NULL, "jog <us> [hold ms]", CmdJog, 2, 1),
			       SHELL_CMD_ARG(set, NULL, "set <neutral|on|off> <us>", CmdSet, 3, 0),
			       SHELL_CMD(save, NULL, "Save pulse widths to flash", CmdSave),
			       SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(smartswitch, &sub_smartswitch, "SmartSwitch calibration", NULL);
