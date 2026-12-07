/*
 * SmartSwitch - Li-Po battery monitor (see battery.h).
 *
 * XIAO nRF52840: VBAT -> 1 MOhm -> P0.31 (AIN7) -> 510 kOhm -> P0.14. Driving P0.14 low enables the
 * divider. Seeed advises keeping P0.14 low (driving it high can push P0.31 above VDD while the
 * battery charges), so it stays low permanently; the divider then costs ~2.8 uA.
 * P0.13 selects the BQ25101 charge current: low = 100 mA, high/floating = 50 mA.
 *
 * SPDX-License-Identifier: MIT
 */

#include "battery.h"

#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(battery, CONFIG_CHIP_APP_LOG_LEVEL);

namespace SmartSwitch
{
namespace
{
#define USER_NODE DT_PATH(zephyr_user)

const struct adc_dt_spec sAdc = ADC_DT_SPEC_GET(USER_NODE);
const struct gpio_dt_spec sVbatEnable = GPIO_DT_SPEC_GET(USER_NODE, vbat_enable_gpios);
const struct gpio_dt_spec sChargeCurrent = GPIO_DT_SPEC_GET(USER_NODE, charge_current_gpios);

constexpr int kDividerTopOhms = 1000000;
constexpr int kDividerBottomOhms = 510000;

atomic_t sLastMv = ATOMIC_INIT(0);

/* Resting 1S Li-Po open-circuit voltage vs. state of charge (typical curve). */
struct SocPoint {
	uint16_t mv;
	uint8_t percent;
};
constexpr SocPoint kSocCurve[] = {
	{ 4200, 100 }, { 4150, 95 }, { 4110, 90 }, { 4080, 85 }, { 4020, 80 }, { 3980, 75 }, { 3950, 70 },
	{ 3910, 65 },  { 3870, 60 }, { 3850, 55 }, { 3840, 50 }, { 3820, 45 }, { 3800, 40 }, { 3790, 35 },
	{ 3770, 30 },  { 3750, 25 }, { 3730, 20 }, { 3710, 15 }, { 3690, 10 }, { 3610, 5 },  { 3270, 0 },
};
} /* namespace */

Battery &Battery::Instance()
{
	static Battery sInstance;
	return sInstance;
}

int Battery::Init()
{
	if (!adc_is_ready_dt(&sAdc) || !gpio_is_ready_dt(&sVbatEnable) || !gpio_is_ready_dt(&sChargeCurrent)) {
		LOG_ERR("Battery monitor peripherals not ready");
		return -ENODEV;
	}
	int err = gpio_pin_configure_dt(&sVbatEnable, GPIO_OUTPUT_ACTIVE);
	if (err) {
		return err;
	}
	err = gpio_pin_configure_dt(&sChargeCurrent, GPIO_OUTPUT_ACTIVE);
	if (err) {
		return err;
	}
	return adc_channel_setup_dt(&sAdc);
}

int Battery::MeasureMv()
{
	int16_t sample = 0;
	struct adc_sequence sequence = {
		.buffer = &sample,
		.buffer_size = sizeof(sample),
	};

	int err = adc_sequence_init_dt(&sAdc, &sequence);
	if (err) {
		return err;
	}
	err = adc_read_dt(&sAdc, &sequence);
	if (err) {
		LOG_ERR("adc_read failed: %d", err);
		return err;
	}

	int32_t pinMv = sample;
	err = adc_raw_to_millivolts_dt(&sAdc, &pinMv);
	if (err) {
		return err;
	}

	const int mv = static_cast<int>((static_cast<int64_t>(pinMv) * (kDividerTopOhms + kDividerBottomOhms)) /
					kDividerBottomOhms);
	atomic_set(&sLastMv, mv);
	LOG_INF("Battery %d mV (%u %%)", mv, PercentFromMv(mv));
	return mv;
}

int Battery::LastMv() const
{
	return static_cast<int>(atomic_get(&sLastMv));
}

uint8_t Battery::PercentFromMv(int mv)
{
	if (mv >= kSocCurve[0].mv) {
		return 100;
	}
	for (size_t i = 1; i < ARRAY_SIZE(kSocCurve); i++) {
		const SocPoint &hi = kSocCurve[i - 1];
		const SocPoint &lo = kSocCurve[i];
		if (mv >= lo.mv) {
			/* Linear interpolation between the two curve points. */
			return static_cast<uint8_t>(lo.percent + (mv - lo.mv) * (hi.percent - lo.percent) / (hi.mv - lo.mv));
		}
	}
	return 0;
}

} /* namespace SmartSwitch */
