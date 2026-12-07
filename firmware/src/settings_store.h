/*
 * SmartSwitch - persistent servo calibration (Zephyr settings, key prefix "smartswitch/").
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "actuator.h"

namespace SmartSwitch::SettingsStore
{

/* Loads stored pulse widths into the actuator (Kconfig defaults stay for keys never saved). */
int Load();

/* Saves the actuator's current pulse widths. */
int Save(const ServoPulses &pulses);

} /* namespace SmartSwitch::SettingsStore */
