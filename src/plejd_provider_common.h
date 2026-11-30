#pragma once

#include <stdint.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app-common/zap-generated/cluster-enums.h>
#include <lib/support/BitMask.h>
#include <protocols/interaction_model/StatusCode.h>

#include "bridge_manager.h"
#include "matter_bridge.h"
#include "monitor.h"
#include "plejd_bridge.h"

/* Include provider headers after declaring the translation unit's log module. */
namespace PlejdMatter {

using chip::AttributeId;
using chip::ClusterId;
using namespace chip::app::Clusters;

inline CHIP_ERROR MapMonitorError(int error)
{
	switch (plejd_bridge_map_monitor_error(error)) {
	case PLEJD_BRIDGE_OK:
		return CHIP_NO_ERROR;
	case PLEJD_BRIDGE_ERR_INCORRECT_STATE:
		return CHIP_ERROR_INCORRECT_STATE;
	case PLEJD_BRIDGE_ERR_UNSUPPORTED:
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	case PLEJD_BRIDGE_ERR_NOT_FOUND:
		return CHIP_ERROR_NOT_FOUND;
	case PLEJD_BRIDGE_ERR_NO_MEMORY:
		return CHIP_ERROR_NO_MEMORY;
	case PLEJD_BRIDGE_ERR_INVALID_ARGUMENT:
		return CHIP_ERROR_INVALID_ARGUMENT;
	default:
		return CHIP_ERROR_INTERNAL;
	}
}

} // namespace PlejdMatter
