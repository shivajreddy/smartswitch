/*
 * SmartSwitch - application task: glues the Matter On/Off light endpoint to the servo actuator,
 * the rocker position sensor and the battery monitor.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <platform/CHIPDeviceLayer.h>

class AppTask {
public:
	static AppTask &Instance()
	{
		static AppTask sAppTask;
		return sAppTask;
	}

	CHIP_ERROR StartApp();

	/* Matter thread: the OnOff attribute on the switch endpoint changed (controller command,
	 * scene, timed off, ...). */
	void OnOffAttributeChanged(bool on);

	/* Matter thread: the On/Off cluster on an endpoint has been initialized. */
	void OnOffClusterInit(chip::EndpointId endpoint);

	/* Matter thread helpers, scheduled from the work queue. */
	void OnServerStarted();
	void OnManualPress(bool rockerOn);
	void OnActuationFailed(bool rockerOn);
	void UpdatePowerSource(int batteryMv);

	/* Matter thread: calibration shell "smartswitch on|off". Pushes like a controller command
	 * and keeps the OnOff attribute in step. */
	void ShellPush(bool on);

private:
	CHIP_ERROR Init();
	void SetOnOffAttribute(bool on);
	bool GetOnOffAttribute();

	static void LedStateHandler();
};
