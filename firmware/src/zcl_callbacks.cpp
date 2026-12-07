/*
 * SmartSwitch - Matter data model callbacks.
 *
 * SPDX-License-Identifier: MIT
 */

#include "app_task.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app/ConcreteAttributePath.h>

using namespace ::chip;
using namespace ::chip::app::Clusters;

void MatterPostAttributeChangeCallback(const chip::app::ConcreteAttributePath &attributePath, uint8_t type,
				       uint16_t size, uint8_t *value)
{
	if (attributePath.mClusterId == OnOff::Id && attributePath.mAttributeId == OnOff::Attributes::OnOff::Id) {
		AppTask::Instance().OnOffAttributeChanged(*value != 0);
	}
}

/* Called once per endpoint when the On/Off cluster starts (after the persisted value is loaded). */
void emberAfOnOffClusterInitCallback(EndpointId endpoint)
{
	AppTask::Instance().OnOffClusterInit(endpoint);
}
