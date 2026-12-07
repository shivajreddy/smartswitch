/*
 * SmartSwitch - persistent servo calibration (see settings_store.h).
 *
 * SPDX-License-Identifier: MIT
 */

#include "settings_store.h"

#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include <cstring>

LOG_MODULE_REGISTER(ss_settings, CONFIG_CHIP_APP_LOG_LEVEL);

namespace SmartSwitch::SettingsStore
{
namespace
{
constexpr char kSubtree[] = "smartswitch";

ServoPulses sLoaded{};

int SetHandler(const char *key, size_t len, settings_read_cb readCb, void *cbArg)
{
	uint16_t *field = nullptr;
	if (strcmp(key, "neutral") == 0) {
		field = &sLoaded.neutralUs;
	} else if (strcmp(key, "on") == 0) {
		field = &sLoaded.onUs;
	} else if (strcmp(key, "off") == 0) {
		field = &sLoaded.offUs;
	} else {
		return -ENOENT;
	}
	if (len != sizeof(uint16_t)) {
		return -EINVAL;
	}
	const ssize_t read = readCb(cbArg, field, sizeof(uint16_t));
	return read == sizeof(uint16_t) ? 0 : -EIO;
}

SETTINGS_STATIC_HANDLER_DEFINE(smartswitch, kSubtree, nullptr, SetHandler, nullptr, nullptr);

bool Plausible(uint16_t us)
{
	return us >= 400 && us <= 2600;
}
} /* namespace */

int Load()
{
	sLoaded = Actuator::Instance().GetPulses();
	int err = settings_subsys_init();
	if (err) {
		return err;
	}
	err = settings_load_subtree(kSubtree);
	if (err) {
		return err;
	}
	if (Plausible(sLoaded.neutralUs) && Plausible(sLoaded.onUs) && Plausible(sLoaded.offUs)) {
		Actuator::Instance().SetPulses(sLoaded);
		LOG_INF("Servo pulses: neutral %u, on %u, off %u us", sLoaded.neutralUs, sLoaded.onUs, sLoaded.offUs);
	}
	return 0;
}

int Save(const ServoPulses &pulses)
{
	int err = settings_save_one("smartswitch/neutral", &pulses.neutralUs, sizeof(uint16_t));
	err = err ? err : settings_save_one("smartswitch/on", &pulses.onUs, sizeof(uint16_t));
	err = err ? err : settings_save_one("smartswitch/off", &pulses.offUs, sizeof(uint16_t));
	return err;
}

} /* namespace SmartSwitch::SettingsStore */
