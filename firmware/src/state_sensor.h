/*
 * SmartSwitch - rocker position sensor (reed switch in the housing, magnet in the rocker cap).
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

namespace SmartSwitch
{

class StateSensor {
public:
	/* Called from the system work queue with the debounced rocker position. */
	using ChangeCallback = void (*)(bool isOn);

	static StateSensor &Instance();

	/* Returns 0 on success, -ENOTSUP when the sensor is disabled in Kconfig. */
	int Init(ChangeCallback changeCallback);

	bool IsPresent() const;

	/* Last debounced position. Only meaningful when IsPresent(). */
	bool IsOn() const;

	/* Reads the pin right now (no debounce). */
	bool ReadNow() const;

private:
	StateSensor() = default;
};

} /* namespace SmartSwitch */
