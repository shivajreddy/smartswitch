/*
 * Host stand-ins for the Matter SDK and the nRF Matter add-on helpers that app_task.cpp uses.
 * Only what the application touches is here; the simulator (sim.cpp) implements it.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "zephyr_fake.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>

namespace chip
{
using EndpointId = uint16_t;
using ClusterId = uint32_t;
using AttributeId = uint32_t;

struct ChipError {
	int code;
	bool operator==(const ChipError &other) const { return code == other.code; }
	bool operator!=(const ChipError &other) const { return code != other.code; }
};

template <typename T> class Span {
public:
	template <size_t N> explicit Span(T (&array)[N]) : mData(array), mSize(N) {}
	T *data() const { return mData; }
	size_t size() const { return mSize; }

private:
	T *mData;
	size_t mSize;
};

template <typename E> constexpr std::underlying_type_t<E> to_underlying(E e)
{
	return static_cast<std::underlying_type_t<E>>(e);
}

namespace Protocols::InteractionModel
{
enum class Status : uint8_t { Success = 0x00, Failure = 0x01 };
}

namespace System
{
class Layer {
public:
	/* Runs the callable later on the Matter thread. */
	ChipError ScheduleLambda(std::function<void()> lambda);
};
} /* namespace System */

namespace DeviceLayer
{
System::Layer &SystemLayer();
}

namespace app
{
class AttributePersistenceProvider {};
class DefaultAttributePersistenceProvider : public AttributePersistenceProvider {
public:
	ChipError Init(void *) { return ChipError{ 0 }; }
};
inline void SetAttributePersistenceProvider(AttributePersistenceProvider *) {}

struct ConcreteAttributePath {
	EndpointId mEndpointId;
	ClusterId mClusterId;
	AttributeId mAttributeId;
};

namespace Clusters
{
namespace OnOff
{
inline constexpr ClusterId Id = 0x0006;
namespace Attributes::OnOff
{
inline constexpr AttributeId Id = 0x0000;
/* Like the SDK: a write that changes the value calls MatterPostAttributeChangeCallback before it
 * returns; a write of the current value does nothing. */
Protocols::InteractionModel::Status Set(EndpointId endpoint, bool value);
Protocols::InteractionModel::Status Get(EndpointId endpoint, bool *value);
} /* namespace Attributes::OnOff */
} /* namespace OnOff */

namespace PowerSource
{
enum class BatChargeLevelEnum : uint8_t { kOk = 0, kWarning = 1, kCritical = 2 };
enum class PowerSourceStatusEnum : uint8_t { kUnspecified = 0, kActive = 1, kStandby = 2, kUnavailable = 3 };
namespace Attributes
{
namespace BatVoltage
{
Protocols::InteractionModel::Status Set(EndpointId endpoint, uint32_t value);
}
namespace BatPercentRemaining
{
Protocols::InteractionModel::Status Set(EndpointId endpoint, uint8_t value);
}
namespace BatChargeLevel
{
Protocols::InteractionModel::Status Set(EndpointId endpoint, BatChargeLevelEnum value);
}
namespace Status
{
Protocols::InteractionModel::Status Set(EndpointId endpoint, PowerSourceStatusEnum value);
}
namespace Order
{
Protocols::InteractionModel::Status Set(EndpointId endpoint, uint8_t value);
}
} /* namespace Attributes */
} /* namespace PowerSource */

class PowerSourceServer {
public:
	static PowerSourceServer &Instance();
	ChipError SetEndpointList(EndpointId, Span<EndpointId>) { return ChipError{ 0 }; }
};
} /* namespace Clusters */
} /* namespace app */
} /* namespace chip */

/* Implemented by the application (zcl_callbacks.cpp), called by the data model. */
void MatterPostAttributeChangeCallback(const chip::app::ConcreteAttributePath &attributePath, uint8_t type, uint16_t size,
				       uint8_t *value);
void emberAfOnOffClusterInitCallback(chip::EndpointId endpoint);

using CHIP_ERROR = ::chip::ChipError;
#define CHIP_NO_ERROR (::chip::ChipError{ 0 })
#define CHIP_ERROR_INCORRECT_STATE (::chip::ChipError{ 3 })
#define ReturnErrorOnFailure(expr)                                                                                    \
	do {                                                                                                          \
		const ::chip::ChipError chipErr_ = (expr);                                                            \
		if (chipErr_ != CHIP_NO_ERROR) {                                                                      \
			return chipErr_;                                                                              \
		}                                                                                                     \
	} while (false)

namespace Nrf
{
enum class DeviceState : uint8_t { DeviceDisconnected, DeviceAdvertisingBLE, DeviceConnectedBLE, DeviceProvisioned };
enum class DeviceLeds : uint8_t { LED1, LED2 };

class LEDWidget {
public:
	void Blink(uint32_t, uint32_t) {}
	void Set(bool) {}
};

class Board {
public:
	bool Init(void *buttonCallback, void (*ledStateHandler)());
	LEDWidget &GetLED(DeviceLeds) { return mLed; }
	DeviceState GetDeviceState() const { return DeviceState::DeviceProvisioned; }
	static void DefaultMatterEventHandler(const void *, intptr_t) {}

private:
	LEDWidget mLed;
};
Board &GetBoard();

/* The application's main loop calls this forever; the simulator leaves the loop by throwing. */
void DispatchNextTask();

namespace Matter
{
class IdentifyCluster {
public:
	explicit IdentifyCluster(chip::EndpointId) {}
};

struct InitData {
	CHIP_ERROR (*mPostServerInitClbk)() = nullptr;
};
CHIP_ERROR PrepareServer(const InitData &initData);
CHIP_ERROR StartServer();
inline void *GetPersistentStorageDelegate()
{
	return nullptr;
}
inline CHIP_ERROR RegisterEventHandler(void (*)(const void *, intptr_t), intptr_t)
{
	return CHIP_NO_ERROR;
}
} /* namespace Matter */
} /* namespace Nrf */
