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
bool sInternalUpdate = false;
/* The attribute is on while the rocker is on its OFF side. Only a 3-way circuit can be like that:
 * there the other switch decides which side of this rocker lights the lamp. */
bool sInverted = false;

/* Shared with the work queue */
atomic_t sReady = ATOMIC_INIT(0); /* the Matter server runs: work for its thread may be scheduled */
/* Where the rocker belongs: the side the newest push is after, or the side a hand has put it on
 * since. With a sensor every push is checked against it; without one it is all we know. */
atomic_t sExpectedRocker = ATOMIC_INIT(0);
atomic_t sRetriesLeft = ATOMIC_INIT(0);

constexpr bool kThreeWay = IS_ENABLED(CONFIG_SMARTSWITCH_THREE_WAY);

/* A work-queue handler runs to its end before the Matter thread continues, but not the other way
 * round. The Matter thread holds this while it decides on something the work queue also changes. */
struct SchedulerLock {
	SchedulerLock() { k_sched_lock(); }
	~SchedulerLock() { k_sched_unlock(); }
};

/* Kconfig defines these two options only while the sensor is enabled. */
#ifdef CONFIG_SMARTSWITCH_STATE_SENSOR
constexpr int kVerifyDelayMs = CONFIG_SMARTSWITCH_SENSOR_DEBOUNCE_MS + 100;
constexpr int kRetries = CONFIG_SMARTSWITCH_ACTUATION_RETRIES;
#else
constexpr int kVerifyDelayMs = 0;
constexpr int kRetries = 0;
#endif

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
	if (Actuator::Instance().IsPushing()) {
		return; /* a queued push is running; its own completion schedules the next check */
	}
	const bool sensed = StateSensor::Instance().ReadNow();
	if (sensed != StateSensor::Instance().IsOn()) {
		/* The rocker has only just moved and is still being debounced: look again later. */
		k_work_reschedule(&sVerifyWork, K_MSEC(kVerifyDelayMs));
		return;
	}
	const bool expected = atomic_get(&sExpectedRocker) != 0;
	if (sensed == expected) {
		return;
	}
	if (atomic_dec(&sRetriesLeft) > 0) {
		LOG_WRN("Rocker did not flip, retrying");
		Actuator::Instance().Request(expected ? Push::On : Push::Off);
		return;
	}
	LOG_ERR("Rocker did not flip - reporting the real state");
	atomic_set(&sExpectedRocker, sensed);
	SystemLayer().ScheduleLambda([] { AppTask::Instance().CorrectOnOffAttribute(); });
}

void ActuationDone(Push)
{
	/* Measure the battery once it has recovered from the servo load. */
	k_work_reschedule(&sBatteryWork, K_SECONDS(3));

	if (StateSensor::Instance().IsPresent()) {
		k_work_reschedule(&sVerifyWork, K_MSEC(kVerifyDelayMs));
	}
}

void SensorChanged(bool rockerOn)
{
	if (Actuator::Instance().IsPushing()) {
		return; /* our own push: VerifyWorkHandler checks the result */
	}
	/* Moved by hand: that is where the rocker belongs now. A check of the last push that is still
	 * due must not take this for a failed push and push again. */
	const bool moved = (atomic_set(&sExpectedRocker, rockerOn) != 0) != rockerOn;
	if (moved && atomic_get(&sReady)) {
		SystemLayer().ScheduleLambda([] { AppTask::Instance().CorrectOnOffAttribute(); });
	}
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
	if (sInternalUpdate || !atomic_get(&sReady)) {
		return;
	}

	/* The side of the rocker that goes with this state of the light. In a 3-way circuit every
	 * change of the light therefore moves the rocker to its other side. */
	const bool target = on != sInverted;
	const SchedulerLock lock; /* the sensor and the check of the last push run on the work queue */

	/* Nothing to do if the rocker rests there already: debounced and at this instant. Without a
	 * sensor we cannot tell and always push: that is harmless, and someone may have flipped the
	 * rocker by hand since the last command. */
	if (StateSensor::Instance().IsPresent() && StateSensor::Instance().IsOn() == target &&
	    StateSensor::Instance().ReadNow() == target && !Actuator::Instance().IsPushing()) {
		/* A check of the last push that is still due must not undo this. */
		atomic_set(&sExpectedRocker, target);
		return;
	}

	const int mv = Battery::Instance().LastMv();
	if (mv > 0 && mv < CONFIG_SMARTSWITCH_BATTERY_CUTOFF_MV) {
		LOG_WRN("Battery at %d mV - not driving the servo", mv);
		SystemLayer().ScheduleLambda([] { AppTask::Instance().CorrectOnOffAttribute(); });
		return;
	}

	atomic_set(&sExpectedRocker, target);
	atomic_set(&sRetriesLeft, kRetries);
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
		atomic_set(&sExpectedRocker, GetOnOffAttribute());
	}
}

void AppTask::CorrectOnOffAttribute()
{
	/* The light changed without a command (the cap was pressed by hand), or a command did not
	 * change it (the push failed or was refused): the attribute follows the rocker. */
	SetOnOffAttribute((atomic_get(&sExpectedRocker) != 0) != sInverted);
}

void AppTask::ShellPush(bool on)
{
	if (!atomic_get(&sReady)) {
		LOG_WRN("Matter server not started yet");
		return;
	}
	/* Report the new state like a controller command would, so Apple Home / Google Home follow.
	 * If the push fails, the verify step reports the real rocker position instead. */
	SetOnOffAttribute(on != sInverted);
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

	/* From here on a press by hand is passed on, also one that arrives during the lines below. */
	atomic_set(&sReady, 1);
	if (kThreeWay) {
		/* The rocker does not say whether the light is on: keep the stored attribute, and note
		 * which side of the rocker goes with it. */
		sInverted = GetOnOffAttribute() != (atomic_get(&sExpectedRocker) != 0);
	} else if (StateSensor::Instance().IsPresent()) {
		SetOnOffAttribute(StateSensor::Instance().IsOn());
	}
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
	atomic_set(&sExpectedRocker, StateSensor::Instance().IsOn());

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
