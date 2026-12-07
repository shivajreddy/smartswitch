/*
 * SmartSwitch - Li-Po battery monitor (XIAO nRF52840 on-board divider on AIN7).
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

namespace SmartSwitch
{

class Battery {
public:
	static Battery &Instance();

	int Init();

	/* Blocking (~1 ms). Returns the battery voltage in millivolts or a negative errno. */
	int MeasureMv();

	/* Last successful measurement in millivolts, 0 if none yet. */
	int LastMv() const;

	/* State of charge (0-100 %) of a resting 1S Li-Po at the given voltage. */
	static uint8_t PercentFromMv(int mv);

private:
	Battery() = default;
};

} /* namespace SmartSwitch */
