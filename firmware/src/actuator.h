/*
 * SmartSwitch - servo actuator.
 *
 * One actuation = power the servo, push the slider to the ON or OFF stop (which rocks the cap and
 * flips the wall switch), return the slider to neutral, cut servo power. In neutral the slider's
 * cam pocket leaves the rocker cap free, so the switch can always be pressed by hand.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

namespace SmartSwitch
{

enum class Push : uint8_t { On, Off };

struct ServoPulses {
	uint16_t neutralUs;
	uint16_t onUs;
	uint16_t offUs;
};

class Actuator {
public:
	/* Called from the system work queue when an actuation has finished and power is cut. */
	using DoneCallback = void (*)(Push push);

	static Actuator &Instance();

	int Init(DoneCallback doneCallback);

	/* Queue an actuation. If one is running, the newest request runs right after it. */
	void Request(Push push);

	/* Move to an arbitrary pulse width for calibration, then park and power off. Queued like an
	 * actuation, but dropped if an actuation is already waiting. */
	void Jog(uint16_t pulseUs, uint32_t holdMs);

	bool IsBusy() const;
	/* True while an actuation, as opposed to a calibration jog, is running or queued. */
	bool IsPushing() const;
	ServoPulses GetPulses() const;
	void SetPulses(const ServoPulses &pulses);

private:
	Actuator() = default;
};

} /* namespace SmartSwitch */
