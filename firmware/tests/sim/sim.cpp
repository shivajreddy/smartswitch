/*
 * SmartSwitch application logic on a simulated device.
 *
 * The real app_task.cpp, actuator.cpp, state_sensor.cpp and zcl_callbacks.cpp are compiled against
 * small host stand-ins for Zephyr and Matter (fake/). This file supplies the other half: a virtual
 * clock, the work queue, the Matter thread, the On/Off attribute, and a model of the hardware
 * (servo, rocker, reed switch, battery). It plays commands from a hub, presses by hand, pushes
 * that fail, a sagging battery and the calibration shell, and checks at every quiet moment that
 * the Home tile and the rocker agree and that the rocker is where those events should leave it.
 *
 *   sim <seed> [events]                 random run, reproducible from the seed
 *   sim --script "5000:t,5200:t"        directed run: <ms>:<event>, PlayEvent() lists the events
 *   options: --rocker 0|1  --tile 0|1   where the rocker and the stored tile start
 *            --expect 0|1               where the rocker must be at the end
 *            --trace                    print everything that happens
 *
 * Handlers run one at a time here: this explores the order of events, not one thread preempting
 * another in the middle of a function. run.py builds and runs all configurations.
 *
 * SPDX-License-Identifier: MIT
 */
#include "matter_fake.h"

#include "actuator.h"
#include "app_task.h"
#include "battery.h"
#include "settings_store.h"
#include "state_sensor.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <queue>
#include <random>
#include <string>
#include <vector>

using namespace SmartSwitch;
using ImStatus = chip::Protocols::InteractionModel::Status;

namespace
{
constexpr bool kThreeWay = IS_ENABLED(CONFIG_SMARTSWITCH_THREE_WAY);
constexpr bool kSensor = IS_ENABLED(CONFIG_SMARTSWITCH_STATE_SENSOR);
constexpr gpio_pin_t kServoPowerPin = 3;
constexpr gpio_pin_t kSensorPin = 28;
constexpr size_t kTraceLines = 90;

/* Where the rocker should end up, when that is not simply ON (1) or OFF (0). */
constexpr int kUnknown = -1;    /* until a command names a side again */
constexpr int kUnknowable = -2; /* until the next quiet moment */

struct MainLoopReached {};

using Millis = long long;

struct Event {
	Millis at;
	unsigned long long order;
	std::function<void()> run;
};
struct Later {
	bool operator()(const Event &a, const Event &b) const { return a.at != b.at ? a.at > b.at : a.order > b.order; }
};

struct Sim {
	/* scheduler */
	Millis now = 0;
	unsigned long long order = 0;
	std::priority_queue<Event, std::vector<Event>, Later> queue;
	Millis matterThreadFreeAt = 0;
	int schedulerLocks = 0;
	std::mt19937 rng{ 1 };
	bool fixedTiming = false;

	/* hardware */
	bool rocker = false;     /* position of the wall switch */
	bool servoPower = false; /* load switch */
	unsigned pulseUs = 0;    /* servo signal, 0 = no pulses */
	int heldSide = 0;        /* +1: the slider holds the cap at ON, -1: at OFF, 0: parked or unpowered */
	unsigned long long servoMove = 0;
	Millis servoOffAt = 0;
	int failingPushes = 0; /* this many pushes will not move the rocker */
	int batteryMv = 3900;
	int measuredMv = 0;
	struct gpio_callback *sensorCallback = nullptr;
	bool sensorInterrupt = false;

	/* Matter */
	bool tile = false; /* the On/Off attribute, as the Home apps show it */
	CHIP_ERROR (*postServerInit)() = nullptr;

	/* what must hold */
	bool inverted = false; /* 3-way: the tile is ON with the rocker OFF; fixed from power-up on */
	int expectRocker = kUnknown;

	/* reporting */
	unsigned pushes = 0;
	unsigned checks = 0;
	bool trace = false;
	std::deque<std::string> lines;
	std::string replay;
};

Sim &S()
{
	static Sim sim;
	return sim;
}

void Note(const char *fmt, ...)
{
	char text[320];
	va_list args;
	va_start(args, fmt);
	vsnprintf(text, sizeof(text), fmt, args);
	va_end(args);
	char line[360];
	snprintf(line, sizeof(line), "%9lld ms  %s", S().now, text);
	if (S().trace) {
		puts(line);
	}
	S().lines.emplace_back(line);
	if (S().lines.size() > kTraceLines) {
		S().lines.pop_front();
	}
}

[[noreturn]] void Fail(const char *fmt, ...)
{
	char text[320];
	va_list args;
	va_start(args, fmt);
	vsnprintf(text, sizeof(text), fmt, args);
	va_end(args);
	printf("FAIL at %lld ms: %s\n", S().now, text);
	printf("  mode: %s, %s\n", kThreeWay ? "3-way" : "normal", kSensor ? "with sensor" : "no sensor");
	printf("  replay: %s\n", S().replay.c_str());
	if (!S().trace) {
		puts("  last events:");
		for (const std::string &line : S().lines) {
			printf("    %s\n", line.c_str());
		}
	}
	exit(1);
}

void At(Millis when, std::function<void()> run)
{
	S().queue.push(Event{ when, S().order++, std::move(run) });
}

void After(Millis delay, std::function<void()> run)
{
	At(S().now + delay, std::move(run));
}

long long Uniform(long long low, long long high)
{
	return std::uniform_int_distribution<long long>(low, high)(S().rng);
}

void RunUntil(Millis end)
{
	Sim &s = S();
	while (!s.queue.empty() && s.queue.top().at <= end) {
		Event event = s.queue.top();
		s.queue.pop();
		s.now = event.at;
		event.run();
		if (s.schedulerLocks != 0) {
			Fail("a handler returned with the scheduler locked %d time(s)", s.schedulerLocks);
		}
	}
	s.now = end;
}

/* --- hardware model ------------------------------------------------------------------------ */

void SetRocker(bool on, const char *why)
{
	Sim &s = S();
	if (s.rocker == on) {
		return;
	}
	s.rocker = on;
	Note("rocker -> %s (%s)", on ? "ON" : "OFF", why);
	if (s.sensorCallback && s.sensorInterrupt) {
		/* reed contacts bounce: one to three edges, the level already final */
		const long long edges = s.fixedTiming ? 1 : Uniform(1, 3);
		for (long long i = 0; i < edges; i++) {
			After(i, [] { S().sensorCallback->handler(nullptr, S().sensorCallback, S().sensorCallback->pin_mask); });
		}
	}
}

void ServoChanged()
{
	Sim &s = S();
	const unsigned neutral = Actuator::Instance().GetPulses().neutralUs;
	const int side = (!s.servoPower || s.pulseUs == 0) ? 0 : s.pulseUs + 300 < neutral ? 1 : s.pulseUs > neutral + 300 ? -1 : 0;
	if (side == s.heldSide) {
		return;
	}
	s.heldSide = side;
	const unsigned long long move = ++s.servoMove;
	if (side == 0) {
		return;
	}
	s.pushes++;
	const bool target = side > 0;
	if (s.rocker == target) {
		return;
	}
	if (s.failingPushes > 0) {
		s.failingPushes--;
		Note("this push does not move the rocker");
		return;
	}
	/* the rocker snaps over part-way through the push, unless the slider has left by then */
	After(s.fixedTiming ? 250 : Uniform(150, 350), [move, target] {
		if (S().servoMove == move) {
			SetRocker(target, "servo");
		}
	});
}

void PressByHand()
{
	Sim &s = S();
	if (s.heldSide != 0) {
		Note("press by hand: blocked, the slider is holding the cap");
		return;
	}
	/* A press stands, unless it lands on a push or on the check right after one: the firmware
	 * may then take it for a push that failed, and push again. */
	const bool settled = !s.servoPower && s.now - s.servoOffAt > 500;
	if (s.expectRocker != kUnknowable) {
		s.expectRocker = settled && s.expectRocker >= 0 ? !s.expectRocker : kUnknown;
	}
	SetRocker(!s.rocker, "hand");
}

/* --- checks -------------------------------------------------------------------------------- */

void CheckQuiet(const char *when)
{
	Sim &s = S();
	s.checks++;
	if (s.servoPower || s.pulseUs != 0 || Actuator::Instance().IsBusy()) {
		Fail("%s: the servo is still powered or busy (power %d, pulse %u us)", when, s.servoPower, s.pulseUs);
	}
	if ((s.tile != s.rocker) != s.inverted) {
		Fail("%s: Home tile says %s, the rocker is %s%s", when, s.tile ? "ON" : "OFF", s.rocker ? "ON" : "OFF",
		     kThreeWay ? (s.inverted ? " (in this run ON goes with OFF)" : " (in this run ON goes with ON)") : "");
	}
	if (s.expectRocker >= 0 && s.rocker != (s.expectRocker != 0)) {
		Fail("%s: the rocker is %s, the commands and presses before this should have left it %s", when,
		     s.rocker ? "ON" : "OFF", s.expectRocker ? "ON" : "OFF");
	}
	s.expectRocker = s.rocker;
}

/* --- the events a run is made of ------------------------------------------------------------- */

void HubCommand(char kind)
{
	Sim &s = S();
	const bool want = kind == '1' ? true : kind == '0' ? false : !s.tile;
	Note("hub: %s", kind == '1' ? "On" : kind == '0' ? "Off" : "Toggle");
	const bool refused = s.measuredMv > 0 && s.measuredMv < CONFIG_SMARTSWITCH_BATTERY_CUTOFF_MV;
	if (want != s.tile && !refused && s.expectRocker != kUnknowable) { /* the cluster only acts on a change */
		s.expectRocker = s.failingPushes > 0 ? kUnknown : (want != s.inverted);
	}
	chip::app::Clusters::OnOff::Attributes::OnOff::Set(1, want);
}

/* t toggle, 1 on, 0 off: commands from a hub | p press by hand | f the next push fails |
 * b battery low, B battery good | s1, s0 shell "smartswitch on/off" | j<us> shell "smartswitch jog <us>" */
void PlayEvent(const std::string &event)
{
	Sim &s = S();
	switch (event[0]) {
	case 't':
	case '1':
	case '0':
		HubCommand(event[0]);
		break;
	case 'p':
		PressByHand();
		break;
	case 'f':
		s.failingPushes++;
		s.expectRocker = s.expectRocker == kUnknowable ? kUnknowable : kUnknown;
		break;
	case 'b':
		s.batteryMv = 3300;
		Note("battery sags to 3300 mV");
		break;
	case 'B':
		s.batteryMv = 3900;
		Note("battery back at 3900 mV");
		break;
	case 's': {
		const bool on = event.size() > 1 && event[1] == '1';
		Note("shell: smartswitch %s", on ? "on" : "off");
		chip::DeviceLayer::SystemLayer().ScheduleLambda([on] {
			if (S().expectRocker != kUnknowable) {
				S().expectRocker = S().failingPushes > 0 ? kUnknown : on;
			}
			AppTask::Instance().ShellPush(on);
		});
		break;
	}
	case 'j': {
		const int us = atoi(event.c_str() + 1);
		Note("shell: smartswitch jog %d", us);
		s.expectRocker = kUnknowable; /* a jog pushes too, whenever the servo gets to it */
		Actuator::Instance().Jog(static_cast<uint16_t>(us), 800);
		break;
	}
	default:
		Fail("unknown event '%s'", event.c_str());
	}
}

void Boot()
{
	try {
		AppTask::Instance().StartApp();
	} catch (const MainLoopReached &) {
	}
	RunUntil(3000);
	S().inverted = S().tile != S().rocker;
	Note("booted: tile %s, rocker %s", S().tile ? "ON" : "OFF", S().rocker ? "ON" : "OFF");
	if (S().inverted && !kThreeWay) {
		Fail("after power-up the Home tile says %s, the rocker is %s", S().tile ? "ON" : "OFF", S().rocker ? "ON" : "OFF");
	}
	S().expectRocker = S().rocker;
}

std::string RandomEvent()
{
	struct Choice {
		const char *event;
		int weight;
		bool needsSensor; /* without a sensor the firmware cannot see presses, failed pushes or what a jog did */
	};
	static const Choice choices[] = { { "t", 30, false }, { "1", 12, false }, { "0", 12, false }, { "p", 26, true },
					  { "f", 6, true },   { "b", 2, false },  { "B", 3, false },  { "s1", 3, false },
					  { "s0", 3, false }, { "j", 4, true } };
	int total = 0;
	for (const Choice &c : choices) {
		total += c.needsSensor && !kSensor ? 0 : c.weight;
	}
	long long pick = Uniform(0, total - 1);
	for (const Choice &c : choices) {
		const int weight = c.needsSensor && !kSensor ? 0 : c.weight;
		if (pick < weight) {
			return c.event[0] == 'j' ? "j" + std::to_string(Uniform(700, 2300)) : std::string(c.event);
		}
		pick -= weight;
	}
	return "t";
}
} /* namespace */

/* --- Zephyr stand-ins ------------------------------------------------------------------------ */

void sim_log(char level, const char *fmt, ...)
{
	char text[280];
	va_list args;
	va_start(args, fmt);
	vsnprintf(text, sizeof(text), fmt, args);
	va_end(args);
	Note("  <%c> %s", level, text);
}

void k_sched_lock(void)
{
	S().schedulerLocks++;
}

void k_sched_unlock(void)
{
	S().schedulerLocks--;
}

void k_work_init_delayable(struct k_work_delayable *dwork, k_work_handler_t handler)
{
	dwork->handler = handler;
	dwork->pending = false;
	dwork->token = 0;
}

static void Arm(struct k_work_delayable *dwork, long long ms)
{
	static unsigned long long tokens = 0;
	const unsigned long long token = ++tokens;
	dwork->token = token;
	dwork->pending = true;
	After(ms, [dwork, token] {
		if (dwork->pending && dwork->token == token) {
			dwork->pending = false;
			dwork->handler(&dwork->work);
		}
	});
}

int k_work_schedule(struct k_work_delayable *dwork, k_timeout_t delay)
{
	if (dwork->pending) {
		return 0;
	}
	Arm(dwork, delay.ms);
	return 1;
}

int k_work_reschedule(struct k_work_delayable *dwork, k_timeout_t delay)
{
	Arm(dwork, delay.ms);
	return 1;
}

int k_work_cancel_delayable(struct k_work_delayable *dwork)
{
	dwork->pending = false;
	return 0;
}

struct gpio_dt_spec sim_gpio_spec(const char *property)
{
	static const struct device port = { "gpio0" };
	const gpio_pin_t pin = strcmp(property, "servo_power_gpios") == 0 ? kServoPowerPin :
			       strcmp(property, "state_sensor_gpios") == 0 ? kSensorPin : 0;
	return { &port, pin };
}

bool gpio_is_ready_dt(const struct gpio_dt_spec *)
{
	return true;
}

int gpio_pin_configure_dt(const struct gpio_dt_spec *, gpio_flags_t)
{
	return 0;
}

int gpio_pin_set_dt(const struct gpio_dt_spec *spec, int value)
{
	if (spec->pin == kServoPowerPin) {
		S().servoPower = value != 0;
		if (!S().servoPower) {
			S().servoOffAt = S().now;
		}
		ServoChanged();
	}
	return 0;
}

int gpio_pin_get_dt(const struct gpio_dt_spec *spec)
{
	/* the reed switch is closed (active) while the rocker is ON */
	return spec->pin == kSensorPin && S().rocker ? 1 : 0;
}

void gpio_init_callback(struct gpio_callback *cb, gpio_callback_handler_t handler, uint32_t pin_mask)
{
	cb->handler = handler;
	cb->pin_mask = pin_mask;
}

int gpio_add_callback_dt(const struct gpio_dt_spec *spec, struct gpio_callback *cb)
{
	if (spec->pin == kSensorPin) {
		S().sensorCallback = cb;
	}
	return 0;
}

int gpio_pin_interrupt_configure_dt(const struct gpio_dt_spec *spec, gpio_flags_t)
{
	if (spec->pin == kSensorPin) {
		S().sensorInterrupt = true;
	}
	return 0;
}

struct pwm_dt_spec sim_pwm_spec(const char *)
{
	static const struct device pwm = { "pwm1" };
	return { &pwm };
}

bool pwm_is_ready_dt(const struct pwm_dt_spec *)
{
	return true;
}

int pwm_set_pulse_dt(const struct pwm_dt_spec *, uint32_t pulse_ns)
{
	S().pulseUs = pulse_ns / 1000U;
	ServoChanged();
	return 0;
}

/* --- Matter stand-ins ------------------------------------------------------------------------ */

namespace chip
{
ChipError System::Layer::ScheduleLambda(std::function<void()> lambda)
{
	/* the Matter thread gets to it a little later, and never out of order */
	Sim &s = S();
	const Millis start = s.now + (s.fixedTiming ? 1 : Uniform(0, 3));
	s.matterThreadFreeAt = start > s.matterThreadFreeAt ? start : s.matterThreadFreeAt;
	At(s.matterThreadFreeAt, std::move(lambda));
	return ChipError{ 0 };
}

System::Layer &DeviceLayer::SystemLayer()
{
	static System::Layer layer;
	return layer;
}

namespace app::Clusters
{
ImStatus OnOff::Attributes::OnOff::Set(EndpointId endpoint, bool value)
{
	if (S().tile == value) {
		return ImStatus::Success;
	}
	S().tile = value;
	Note("tile -> %s", value ? "ON" : "OFF");
	uint8_t raw = value ? 1 : 0;
	MatterPostAttributeChangeCallback(ConcreteAttributePath{ endpoint, Clusters::OnOff::Id, Clusters::OnOff::Attributes::OnOff::Id },
					  0x10, 1, &raw);
	return ImStatus::Success;
}

ImStatus OnOff::Attributes::OnOff::Get(EndpointId, bool *value)
{
	*value = S().tile;
	return ImStatus::Success;
}

ImStatus PowerSource::Attributes::BatVoltage::Set(EndpointId, uint32_t)
{
	return ImStatus::Success;
}

ImStatus PowerSource::Attributes::BatPercentRemaining::Set(EndpointId, uint8_t)
{
	return ImStatus::Success;
}

ImStatus PowerSource::Attributes::BatChargeLevel::Set(EndpointId, BatChargeLevelEnum)
{
	return ImStatus::Success;
}

ImStatus PowerSource::Attributes::Status::Set(EndpointId, PowerSourceStatusEnum)
{
	return ImStatus::Success;
}

ImStatus PowerSource::Attributes::Order::Set(EndpointId, uint8_t)
{
	return ImStatus::Success;
}

PowerSourceServer &PowerSourceServer::Instance()
{
	static PowerSourceServer server;
	return server;
}
} /* namespace app::Clusters */
} /* namespace chip */

namespace Nrf
{
Board &GetBoard()
{
	static Board board;
	return board;
}

bool Board::Init(void *, void (*)())
{
	return true;
}

void DispatchNextTask()
{
	throw MainLoopReached{};
}

CHIP_ERROR Matter::PrepareServer(const InitData &initData)
{
	S().postServerInit = initData.mPostServerInitClbk;
	return CHIP_NO_ERROR;
}

CHIP_ERROR Matter::StartServer()
{
	chip::DeviceLayer::SystemLayer().ScheduleLambda([] {
		if (S().postServerInit) {
			S().postServerInit();
		}
		emberAfOnOffClusterInitCallback(1); /* the stored tile has been loaded */
	});
	return CHIP_NO_ERROR;
}
} /* namespace Nrf */

/* --- the two application modules that are replaced, not simulated ------------------------------ */

namespace SmartSwitch
{
Battery &Battery::Instance()
{
	static Battery battery;
	return battery;
}

int Battery::Init()
{
	return 0;
}

int Battery::MeasureMv()
{
	S().measuredMv = S().batteryMv;
	return S().measuredMv;
}

int Battery::LastMv() const
{
	return S().measuredMv;
}

uint8_t Battery::PercentFromMv(int mv)
{
	return static_cast<uint8_t>(mv <= 3300 ? 0 : mv >= 4200 ? 100 : (mv - 3300) / 9);
}

int SettingsStore::Load()
{
	return 0;
}

int SettingsStore::Save(const ServoPulses &)
{
	return 0;
}
} /* namespace SmartSwitch */

/* --- main ---------------------------------------------------------------------------------- */

int main(int argc, char **argv)
{
	Sim &s = S();
	long long seed = -1;
	long long events = 300;
	int rocker = -1;
	int tile = -1;
	int expect = -1;
	std::string script;
	std::vector<std::string> numbers;
	for (int i = 1; i < argc; i++) {
		const std::string arg = argv[i];
		if (arg == "--trace") {
			s.trace = true;
		} else if (arg == "--script" && i + 1 < argc) {
			script = argv[++i];
		} else if (arg == "--rocker" && i + 1 < argc) {
			rocker = atoi(argv[++i]);
		} else if (arg == "--tile" && i + 1 < argc) {
			tile = atoi(argv[++i]);
		} else if (arg == "--expect" && i + 1 < argc) {
			expect = atoi(argv[++i]);
		} else {
			numbers.push_back(arg);
		}
	}
	if (!numbers.empty()) {
		seed = atoll(numbers[0].c_str());
	}
	if (numbers.size() > 1) {
		events = atoll(numbers[1].c_str());
	}
	if (seed < 0 && script.empty()) {
		puts("usage: sim <seed> [events] | sim --script \"<ms>:<event>,...\"   [--rocker 0|1] [--tile 0|1] [--expect 0|1] [--trace]");
		return 2;
	}

	s.rng.seed(static_cast<unsigned>(seed < 0 ? 1 : seed));
	s.fixedTiming = !script.empty();
	const bool randomRocker = Uniform(0, 1) != 0;
	const bool randomTile = Uniform(0, 1) != 0;
	s.rocker = rocker >= 0 ? rocker != 0 : randomRocker;
	/* Without a sensor the firmware takes the stored tile for the rocker's position. */
	s.tile = tile >= 0 ? tile != 0 : kSensor ? randomTile : s.rocker;
	s.replay = script.empty() ? std::to_string(seed) + " " + std::to_string(events) : "--script \"" + script + "\"";
	s.replay += (rocker >= 0 ? " --rocker " + std::to_string(rocker) : "") + (tile >= 0 ? " --tile " + std::to_string(tile) : "");

	Boot();

	Millis t = s.now;
	if (script.empty()) {
		for (long long i = 0; i < events; i++) {
			/* bursts of events a fraction of a second apart, then a pause long enough for everything to settle */
			const bool burst = Uniform(0, 99) < 45;
			t += burst ? Uniform(15, 900) : Uniform(6000, 40000);
			const std::string event = RandomEvent();
			if (!burst) {
				At(t - 1, [] { CheckQuiet("before the next event"); });
			}
			At(t, [event] { PlayEvent(event); });
		}
	} else {
		size_t pos = 0;
		while (pos < script.size()) {
			const size_t comma = script.find(',', pos);
			const std::string item = script.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
			const size_t colon = item.find(':');
			if (colon == std::string::npos || colon + 1 >= item.size()) {
				Fail("bad script item '%s'", item.c_str());
			}
			const Millis when = atoll(item.substr(0, colon).c_str());
			const std::string event = item.substr(colon + 1);
			At(when, [event] { PlayEvent(event); });
			t = when > t ? when : t;
			pos = comma == std::string::npos ? script.size() : comma + 1;
		}
	}
	At(t + 10000, [] { CheckQuiet("at the end"); });
	RunUntil(t + 10001);
	if (expect >= 0 && s.rocker != (expect != 0)) {
		Fail("the rocker ends up %s, this case should leave it %s", s.rocker ? "ON" : "OFF", expect ? "ON" : "OFF");
	}

	printf("ok  %s, %s: %u pushes, %u checks\n", kThreeWay ? "3-way" : "normal", kSensor ? "sensor" : "no sensor", s.pushes,
	       s.checks);
	return 0;
}
