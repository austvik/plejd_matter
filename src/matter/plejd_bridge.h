#pragma once

#include <stddef.h>
#include <stdint.h>

#include "device_map.h"

namespace Plejd::Bridge {

enum class Error {
	Ok,
	IncorrectState,
	Unsupported,
	NotFound,
	NoMemory,
	InvalidArgument,
	Internal,
};

Error MapMonitorError(int error);
uint8_t MatterLevelToPlejd(uint8_t matter_level);
int MatterModeToPlejd(uint8_t matter_mode);
uint8_t PlejdModeToMatter(uint8_t plejd_mode);
int16_t InitialSetpoint(int16_t min_centi, int16_t max_centi);
bool SetpointInRange(int16_t setpoint_centi, int16_t min_centi, int16_t max_centi);
int16_t AdjustSetpoint(int16_t current_centi, int8_t amount,
		       int16_t min_centi, int16_t max_centi);
bool CountsFit(size_t device_count, size_t scene_count, size_t max_endpoints);
Error ValidateDevice(const DeviceMap::Device *entry, uint16_t last_endpoint_id,
		     bool address_in_use);
Error ValidateScene(const DeviceMap::Scene *scene, uint16_t last_endpoint_id,
		    bool index_in_use);

} // namespace Plejd::Bridge
