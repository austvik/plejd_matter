#pragma once

#include <errno.h>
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

/* Include provider headers after declaring the translation unit's log module. */
namespace PlejdMatter {

using chip::AttributeId;
using chip::ClusterId;
using namespace chip::app::Clusters;

inline CHIP_ERROR MapMonitorError(int error)
{
	switch (error) {
	case 0:
		return CHIP_NO_ERROR;
	case -ENOTCONN:
		return CHIP_ERROR_INCORRECT_STATE;
	case -ENOTSUP:
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	case -ENOENT:
		return CHIP_ERROR_NOT_FOUND;
	case -ENOBUFS:
		return CHIP_ERROR_NO_MEMORY;
	case -EINVAL:
		return CHIP_ERROR_INVALID_ARGUMENT;
	default:
		return CHIP_ERROR_INTERNAL;
	}
}

} // namespace PlejdMatter
