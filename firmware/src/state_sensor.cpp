/*
 * SmartSwitch - rocker position sensor (see state_sensor.h).
 *
 * The reed switch closes and pulls P0.28 to GND while the rocker is ON: the magnets in the cap then
 * put their field along its glass (docs/design.md, "Rocker sensor"). A 10 MOhm external
 * pull-up keeps the closed-contact current at ~0.3 uA, and the pin uses the GPIO SENSE mechanism
 * (sense-edge-mask in the overlay), so waiting for a press costs no measurable sleep current.
 *
 * SPDX-License-Identifier: MIT
 */

#include "state_sensor.h"

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(state_sensor, CONFIG_CHIP_APP_LOG_LEVEL);

namespace SmartSwitch
{
#ifdef CONFIG_SMARTSWITCH_STATE_SENSOR
namespace
{
#define USER_NODE DT_PATH(zephyr_user)

const struct gpio_dt_spec sPin = GPIO_DT_SPEC_GET(USER_NODE, state_sensor_gpios);
struct gpio_callback sGpioCb;
struct k_work_delayable sDebounceWork;
StateSensor::ChangeCallback sCallback = nullptr;
atomic_t sIsOn = ATOMIC_INIT(0);

bool PinToOn(int logical)
{
	/* logical 1 = reed closed */
	return IS_ENABLED(CONFIG_SMARTSWITCH_SENSOR_ACTIVE_MEANS_ON) ? logical == 1 : logical == 0;
}

void DebounceHandler(struct k_work *)
{
	const int logical = gpio_pin_get_dt(&sPin);
	if (logical < 0) {
		return;
	}
	const bool on = PinToOn(logical);
	const bool was = atomic_get(&sIsOn) != 0;
	if (on != was) {
		atomic_set(&sIsOn, on ? 1 : 0);
		LOG_INF("Rocker moved: %s", on ? "ON" : "OFF");
		if (sCallback) {
			sCallback(on);
		}
	}
}

void EdgeHandler(const struct device *, struct gpio_callback *, uint32_t)
{
	/* Restart the debounce window on every edge (reed contacts bounce). */
	k_work_reschedule(&sDebounceWork, K_MSEC(CONFIG_SMARTSWITCH_SENSOR_DEBOUNCE_MS));
}
} /* namespace */
#endif /* CONFIG_SMARTSWITCH_STATE_SENSOR */

StateSensor &StateSensor::Instance()
{
	static StateSensor sInstance;
	return sInstance;
}

int StateSensor::Init(ChangeCallback changeCallback)
{
#ifdef CONFIG_SMARTSWITCH_STATE_SENSOR
	sCallback = changeCallback;
	k_work_init_delayable(&sDebounceWork, DebounceHandler);

	if (!gpio_is_ready_dt(&sPin)) {
		LOG_ERR("State sensor GPIO not ready");
		return -ENODEV;
	}
	int err = gpio_pin_configure_dt(&sPin, GPIO_INPUT);
	if (err) {
		return err;
	}
	atomic_set(&sIsOn, PinToOn(gpio_pin_get_dt(&sPin)) ? 1 : 0);

	gpio_init_callback(&sGpioCb, EdgeHandler, BIT(sPin.pin));
	err = gpio_add_callback_dt(&sPin, &sGpioCb);
	if (err) {
		return err;
	}
	return gpio_pin_interrupt_configure_dt(&sPin, GPIO_INT_EDGE_BOTH);
#else
	ARG_UNUSED(changeCallback);
	return -ENOTSUP;
#endif
}

bool StateSensor::IsPresent() const
{
	return IS_ENABLED(CONFIG_SMARTSWITCH_STATE_SENSOR);
}

bool StateSensor::IsOn() const
{
#ifdef CONFIG_SMARTSWITCH_STATE_SENSOR
	return atomic_get(&sIsOn) != 0;
#else
	return false;
#endif
}

bool StateSensor::ReadNow() const
{
#ifdef CONFIG_SMARTSWITCH_STATE_SENSOR
	const int logical = gpio_pin_get_dt(&sPin);
	return logical >= 0 ? PinToOn(logical) : IsOn();
#else
	return false;
#endif
}

} /* namespace SmartSwitch */
