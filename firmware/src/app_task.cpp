/*
 * SmartSwitch - application task (see app_task.h).
 *
 * Threads:
 *   Matter thread      attribute callbacks, everything that touches the data model
 *   system work queue  servo state machine, sensor debounce, battery measurement
 *   main thread        Nrf task executor (board helper, LEDs, button)
 * Work-queue code never touches Matter directly: it hands results over with
 * SystemLayer().ScheduleLambda().
 *
 * SPDX-License-Identifier: MIT
 */

#include "app_task.h"

#include "actuator.h"
#include "battery.h"
#include "settings_store.h"
#include "state_sensor.h"

#include "app/matter_init.h"
#include "app/task_executor.h"
#include "board/board.h"
#include "clusters/identify.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/power-source-server/power-source-server.h>
#include <app/persistence/AttributePersistenceProviderInstance.h>
#include <app/persistence/DefaultAttributePersistenceProvider.h>
#include <app/server/Server.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace ::chip;
using namespace ::chip::app;
using namespace ::chip::DeviceLayer;
using namespace ::SmartSwitch;

namespace
{
constexpr EndpointId kSwitchEndpointId = 1;
EndpointId sPowerSourceEndpoints[] = { kSwitchEndpointId };

Nrf::Matter::IdentifyCluster sIdentifyCluster(kSwitchEndpointId);
DefaultAttributePersistenceProvider sAttributePersistence;

struct k_work_delayable sBatteryWork;
struct k_work_delayable sVerifyWork;

/* Matter-thread state */
bool sReady = false;
bool sInternalUpdate = false;

/* Shared with the work queue */
atomic_t sRockerOn = ATOMIC_INIT(0);       /* best knowledge of the physical rocker position */
atomic_t sExpectedRocker = ATOMIC_INIT(0); /* where the running actuation should leave it */
atomic_t sRetriesLeft = ATOMIC_INIT(0);

constexpr bool kThreeWay = IS_ENABLED(CONFIG_SMARTSWITCH_THREE_WAY);

bool RockerOn()
{
	if (StateSensor::Instance().IsPresent()) {
		return StateSensor::Instance().IsOn();
	}
	return atomic_get(&sRockerOn) != 0;
}

/* --- system work queue ------------------------------------------------------------------ */

void BatteryWorkHandler(struct k_work *)
{
	if (Actuator::Instance().IsBusy()) {
		/* The servo sags the cell; measure once it has been idle for a few seconds. */
		k_work_reschedule(&sBatteryWork, K_SECONDS(5));
		return;
	}
	const int mv = Battery::Instance().MeasureMv();
	if (mv > 0) {
		SystemLayer().ScheduleLambda([mv] { AppTask::Instance().UpdatePowerSource(mv); });
	}
	k_work_reschedule(&sBatteryWork, K_MINUTES(CONFIG_SMARTSWITCH_BATTERY_INTERVAL_MIN));
}

void VerifyWorkHandler(struct k_work *)
{
	if (Actuator::Instance().IsBusy()) {
		return; /* a queued push is running; its own completion schedules the next check */
	}
	const bool sensed = StateSensor::Instance().ReadNow();
	const bool expected = atomic_get(&sExpectedRocker) != 0;
	atomic_set(&sRockerOn, sensed);

	if (sensed == expected) {
		return;
	}
	if (atomic_dec(&sRetriesLeft) > 0) {
		LOG_WRN("Rocker did not flip, retrying");
		Actuator::Instance().Request(expected ? Push::On : Push::Off);
		return;
	}
	LOG_ERR("Rocker did not flip - reporting the real state");
	SystemLayer().ScheduleLambda([sensed] { AppTask::Instance().OnActuationFailed(sensed); });
}

void ActuationDone(Push push)
{
	/* Measure the battery once it has recovered from the servo load. */
	k_work_reschedule(&sBatteryWork, K_SECONDS(3));

	if (!StateSensor::Instance().IsPresent()) {
		atomic_set(&sRockerOn, push == Push::On);
		return;
	}
	k_work_reschedule(&sVerifyWork, K_MSEC(CONFIG_SMARTSWITCH_SENSOR_DEBOUNCE_MS + 100));
}

void SensorChanged(bool rockerOn)
{
	atomic_set(&sRockerOn, rockerOn);
	if (Actuator::Instance().IsBusy()) {
		return; /* our own push: VerifyWorkHandler checks the result */
	}
	SystemLayer().ScheduleLambda([rockerOn] { AppTask::Instance().OnManualPress(rockerOn); });
}
} /* namespace */

/* --- Matter thread ------------------------------------------------------------------------- */

void AppTask::SetOnOffAttribute(bool on)
{
	sInternalUpdate = true;
	const Protocols::InteractionModel::Status status = Clusters::OnOff::Attributes::OnOff::Set(kSwitchEndpointId, on);
	sInternalUpdate = false;
	if (status != Protocols::InteractionModel::Status::Success) {
		LOG_ERR("Updating OnOff failed: %x", to_underlying(status));
	}
}

bool AppTask::GetOnOffAttribute()
{
	bool on = false;
	Clusters::OnOff::Attributes::OnOff::Get(kSwitchEndpointId, &on);
	return on;
}

void AppTask::OnOffAttributeChanged(bool on)
{
	if (sInternalUpdate || !sReady) {
		return;
	}

	const bool rockerOn = RockerOn();
	bool target;
	if (kThreeWay) {
		/* 3-way circuit: any change of the light means "move the rocker to its other side". */
		target = !rockerOn;
	} else {
		if (StateSensor::Instance().IsPresent() && rockerOn == on && !Actuator::Instance().IsBusy()) {
			return; /* already there */
		}
		/* Without a sensor always push: pushing a rocker toward the side it is already on is
		 * harmless, and the user may have flipped it by hand since the last command. */
		target = on;
	}

	const int mv = Battery::Instance().LastMv();
	if (mv > 0 && mv < CONFIG_SMARTSWITCH_BATTERY_CUTOFF_MV) {
		LOG_WRN("Battery at %d mV - not driving the servo", mv);
		const bool actual = kThreeWay ? !on : rockerOn;
		SystemLayer().ScheduleLambda([actual] { AppTask::Instance().OnActuationFailed(actual); });
		return;
	}

	atomic_set(&sExpectedRocker, target);
	atomic_set(&sRetriesLeft, IS_ENABLED(CONFIG_SMARTSWITCH_STATE_SENSOR) ? CONFIG_SMARTSWITCH_ACTUATION_RETRIES : 0);
	Actuator::Instance().Request(target ? Push::On : Push::Off);
}

void AppTask::OnOffClusterInit(EndpointId endpoint)
{
	if (endpoint != kSwitchEndpointId) {
		return;
	}
	/* Without a sensor the persisted attribute is our best guess of the rocker position.
	 * With a sensor, OnServerStarted() syncs the attribute from the real rocker. */
	if (!StateSensor::Instance().IsPresent()) {
		atomic_set(&sRockerOn, GetOnOffAttribute());
	}
}

void AppTask::OnManualPress(bool rockerOn)
{
	/* Someone pressed the cap: mirror it so Apple Home / Google Home stay in sync. */
	SetOnOffAttribute(kThreeWay ? !GetOnOffAttribute() : rockerOn);
}

void AppTask::OnActuationFailed(bool rockerOn)
{
	SetOnOffAttribute(kThreeWay ? !GetOnOffAttribute() : rockerOn);
}

void AppTask::ShellPush(bool on)
{
	if (!sReady) {
		LOG_WRN("Matter server not started yet");
		return;
	}
	/* Report the new state like a controller command would, so Apple Home / Google Home follow.
	 * If the push fails, the verify step reports the real rocker position instead. */
	if (kThreeWay) {
		if (RockerOn() != on) {
			SetOnOffAttribute(!GetOnOffAttribute());
		}
	} else {
		SetOnOffAttribute(on);
	}
	atomic_set(&sExpectedRocker, on);
	atomic_set(&sRetriesLeft, 0); /* calibration: show the raw result, no automatic retry */
	Actuator::Instance().Request(on ? Push::On : Push::Off);
}

void AppTask::UpdatePowerSource(int batteryMv)
{
	using namespace Clusters::PowerSource;

	const uint8_t percent = Battery::PercentFromMv(batteryMv);
	Attributes::BatVoltage::Set(kSwitchEndpointId, static_cast<uint32_t>(batteryMv));
	/* BatPercentRemaining is in half-percent units: 200 = 100 % */
	Attributes::BatPercentRemaining::Set(kSwitchEndpointId, static_cast<uint8_t>(percent * 2));
	const BatChargeLevelEnum level = percent <= 10 ? BatChargeLevelEnum::kCritical :
					 percent <= 20 ? BatChargeLevelEnum::kWarning :
							 BatChargeLevelEnum::kOk;
	Attributes::BatChargeLevel::Set(kSwitchEndpointId, level);
}

void AppTask::OnServerStarted()
{
	using namespace Clusters::PowerSource;

	Attributes::Status::Set(kSwitchEndpointId, PowerSourceStatusEnum::kActive);
	Attributes::Order::Set(kSwitchEndpointId, static_cast<uint8_t>(0));
	if (Clusters::PowerSourceServer::Instance().SetEndpointList(kSwitchEndpointId, Span<EndpointId>(sPowerSourceEndpoints)) !=
	    CHIP_NO_ERROR) {
		LOG_ERR("Setting the Power Source endpoint list failed");
	}

	if (StateSensor::Instance().IsPresent() && !kThreeWay) {
		SetOnOffAttribute(StateSensor::Instance().IsOn());
	}
	sReady = true;
	k_work_reschedule(&sBatteryWork, K_NO_WAIT);
}

void AppTask::LedStateHandler()
{
	/* Battery device: the LED only blinks while pairing; it stays dark once commissioned. */
	Nrf::LEDWidget &led = Nrf::GetBoard().GetLED(Nrf::DeviceLeds::LED1);
	switch (Nrf::GetBoard().GetDeviceState()) {
	case Nrf::DeviceState::DeviceAdvertisingBLE:
		led.Blink(50, 950);
		break;
	case Nrf::DeviceState::DeviceConnectedBLE:
		led.Blink(100, 100);
		break;
	default:
		led.Set(false);
		break;
	}
}

CHIP_ERROR AppTask::Init()
{
	k_work_init_delayable(&sBatteryWork, BatteryWorkHandler);
	k_work_init_delayable(&sVerifyWork, VerifyWorkHandler);

	/* Peripherals first: the On/Off cluster init callback reads the rocker sensor. */
	if (Battery::Instance().Init()) {
		LOG_ERR("Battery monitor init failed");
	}
	if (SettingsStore::Load()) {
		LOG_ERR("Loading servo calibration failed");
	}
	if (Actuator::Instance().Init(ActuationDone)) { /* parks the servo at the calibrated neutral */
		LOG_ERR("Actuator init failed");
	}
	const int sensorErr = StateSensor::Instance().Init(SensorChanged);
	if (sensorErr && sensorErr != -ENOTSUP) {
		LOG_ERR("State sensor init failed: %d", sensorErr);
	}
	atomic_set(&sRockerOn, StateSensor::Instance().IsOn());

	ReturnErrorOnFailure(Nrf::Matter::PrepareServer(Nrf::Matter::InitData{ .mPostServerInitClbk = [] {
		app::SetAttributePersistenceProvider(&sAttributePersistence);
		return sAttributePersistence.Init(Nrf::Matter::GetPersistentStorageDelegate());
	} }));

	if (!Nrf::GetBoard().Init(nullptr, LedStateHandler)) {
		LOG_ERR("User interface initialization failed");
		return CHIP_ERROR_INCORRECT_STATE;
	}

	ReturnErrorOnFailure(Nrf::Matter::RegisterEventHandler(Nrf::Board::DefaultMatterEventHandler, 0));
	ReturnErrorOnFailure(Nrf::Matter::StartServer());

	SystemLayer().ScheduleLambda([] { AppTask::Instance().OnServerStarted(); });
	return CHIP_NO_ERROR;
}

CHIP_ERROR AppTask::StartApp()
{
	ReturnErrorOnFailure(Init());

	while (true) {
		Nrf::DispatchNextTask();
	}

	return CHIP_NO_ERROR;
}
