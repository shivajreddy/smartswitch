/*
 * SmartSwitch - servo actuator (see actuator.h).
 *
 * SPDX-License-Identifier: MIT
 */

#include "actuator.h"

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(actuator, CONFIG_CHIP_APP_LOG_LEVEL);

namespace SmartSwitch
{
namespace
{
#define USER_NODE DT_PATH(zephyr_user)

const struct pwm_dt_spec sServo = PWM_DT_SPEC_GET_BY_NAME(USER_NODE, servo);
const struct gpio_dt_spec sPower = GPIO_DT_SPEC_GET(USER_NODE, servo_power_gpios);

/* Phase = what the work handler does next. */
enum class Phase : uint8_t { Idle, Push, Return, PowerOff };

struct Job {
	bool isJog;
	Push push;
	uint16_t jogUs;
	uint32_t jogHoldMs;
};

struct k_spinlock sLock;
Phase sPhase = Phase::Idle;
Job sCurrent{};
Job sPending{};
bool sHasPending = false;
ServoPulses sPulses{ CONFIG_SMARTSWITCH_SERVO_NEUTRAL_US, CONFIG_SMARTSWITCH_SERVO_ON_US,
		     CONFIG_SMARTSWITCH_SERVO_OFF_US };
Actuator::DoneCallback sDone = nullptr;
struct k_work_delayable sWork;

int SetPulseUs(uint32_t us)
{
	/* 0 us stops the PWM and leaves the signal low, so an unpowered servo is not back-fed. */
	int err = pwm_set_pulse_dt(&sServo, PWM_USEC(us));
	if (err) {
		LOG_ERR("pwm_set_pulse_dt(%u us) failed: %d", us, err);
	}
	return err;
}

void PowerOn(uint16_t neutralUs)
{
	gpio_pin_set_dt(&sPower, 1);
	SetPulseUs(neutralUs);
}

void PowerOff()
{
	SetPulseUs(0);
	gpio_pin_set_dt(&sPower, 0);
}

void StartCurrentJob()
{
	k_spinlock_key_t key = k_spin_lock(&sLock);
	const uint16_t neutral = sPulses.neutralUs;
	sPhase = Phase::Push;
	k_spin_unlock(&sLock, key);

	/* Power the servo and hold neutral first: from power-up it moves to a known position before
	 * the push, so a servo left anywhere (e.g. after a reset) never jerks into the cap.
	 */
	PowerOn(neutral);
	k_work_schedule(&sWork, K_MSEC(CONFIG_SMARTSWITCH_SERVO_POWER_SETTLE_MS));
}

void WorkHandler(struct k_work *)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);
	const Phase phase = sPhase;
	const Job job = sCurrent;
	const ServoPulses pulses = sPulses;
	k_spin_unlock(&sLock, key);

	switch (phase) {
	case Phase::Push: {
		const uint16_t target = job.isJog ? job.jogUs : (job.push == Push::On ? pulses.onUs : pulses.offUs);
		SetPulseUs(target);
		key = k_spin_lock(&sLock);
		sPhase = Phase::Return;
		k_spin_unlock(&sLock, key);
		k_work_schedule(&sWork, K_MSEC(job.isJog ? job.jogHoldMs : CONFIG_SMARTSWITCH_SERVO_PUSH_MS));
		return;
	}
	case Phase::Return:
		SetPulseUs(pulses.neutralUs);
		key = k_spin_lock(&sLock);
		sPhase = Phase::PowerOff;
		k_spin_unlock(&sLock, key);
		k_work_schedule(&sWork, K_MSEC(CONFIG_SMARTSWITCH_SERVO_RETURN_MS));
		return;
	case Phase::PowerOff:
		break;
	case Phase::Idle:
	default:
		return;
	}

	PowerOff();

	bool startNext = false;
	key = k_spin_lock(&sLock);
	sPhase = Phase::Idle;
	if (sHasPending) {
		sCurrent = sPending;
		sHasPending = false;
		sPhase = Phase::Push; /* stay busy across the hand-over to the queued job */
		startNext = true;
	}
	k_spin_unlock(&sLock, key);

	if (!job.isJog && sDone) {
		sDone(job.push);
	}
	if (startNext) {
		StartCurrentJob();
	}
}

void Submit(const Job &job)
{
	bool start = false;
	k_spinlock_key_t key = k_spin_lock(&sLock);
	if (sPhase == Phase::Idle) {
		sCurrent = job;
		start = true;
	} else if (!(job.isJog && sHasPending && !sPending.isJog)) {
		/* Keep only the newest request: "on, off, on" while busy ends up "on". A calibration jog
		 * never takes the place of a queued push. */
		sPending = job;
		sHasPending = true;
	}
	k_spin_unlock(&sLock, key);

	if (start) {
		StartCurrentJob();
	}
}
} /* namespace */

Actuator &Actuator::Instance()
{
	static Actuator sInstance;
	return sInstance;
}

int Actuator::Init(DoneCallback doneCallback)
{
	sDone = doneCallback;
	k_work_init_delayable(&sWork, WorkHandler);

	if (!pwm_is_ready_dt(&sServo)) {
		LOG_ERR("Servo PWM device not ready");
		return -ENODEV;
	}
	if (!gpio_is_ready_dt(&sPower)) {
		LOG_ERR("Servo power GPIO not ready");
		return -ENODEV;
	}
	int err = gpio_pin_configure_dt(&sPower, GPIO_OUTPUT_INACTIVE);
	if (err) {
		return err;
	}
	SetPulseUs(0);

	/* Park: if we rebooted mid-push the slider could still be holding the cap. */
	Jog(sPulses.neutralUs, 50);
	return 0;
}

void Actuator::Request(Push push)
{
	LOG_INF("Actuate %s", push == Push::On ? "ON" : "OFF");
	Submit(Job{ .isJog = false, .push = push, .jogUs = 0, .jogHoldMs = 0 });
}

void Actuator::Jog(uint16_t pulseUs, uint32_t holdMs)
{
	Submit(Job{ .isJog = true, .push = Push::Off, .jogUs = pulseUs, .jogHoldMs = holdMs });
}

bool Actuator::IsBusy() const
{
	k_spinlock_key_t key = k_spin_lock(&sLock);
	const bool busy = sPhase != Phase::Idle || sHasPending;
	k_spin_unlock(&sLock, key);
	return busy;
}

bool Actuator::IsPushing() const
{
	k_spinlock_key_t key = k_spin_lock(&sLock);
	const bool pushing = (sPhase != Phase::Idle && !sCurrent.isJog) || (sHasPending && !sPending.isJog);
	k_spin_unlock(&sLock, key);
	return pushing;
}

ServoPulses Actuator::GetPulses() const
{
	k_spinlock_key_t key = k_spin_lock(&sLock);
	const ServoPulses pulses = sPulses;
	k_spin_unlock(&sLock, key);
	return pulses;
}

void Actuator::SetPulses(const ServoPulses &pulses)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);
	sPulses = pulses;
	k_spin_unlock(&sLock, key);
}

} /* namespace SmartSwitch */
