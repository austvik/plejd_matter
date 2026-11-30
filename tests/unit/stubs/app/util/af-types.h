#pragma once

#include <stdint.h>

#include <lib/core/DataModelTypes.h>

struct EmberAfEndpointType {
	int unused;
};

struct EmberAfDeviceType {
	chip::DeviceTypeId deviceId;
	uint8_t deviceVersion;
};
