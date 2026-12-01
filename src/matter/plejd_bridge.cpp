#include "plejd_bridge.h"

#include <errno.h>

namespace Plejd::Bridge {

namespace {
constexpr int16_t kDefaultSetpointCenti = 2000;
constexpr uint8_t kMatterModeOff = 0;
constexpr uint8_t kMatterModeHeat = 4;
constexpr uint8_t kPlejdModeOff = 0;
constexpr uint8_t kPlejdModeHeat = 7;
} // namespace

Error MapMonitorError(int error)
{
	switch (error) {
	case 0:
		return Error::Ok;
	case -ENOTCONN:
		return Error::IncorrectState;
	case -ENOTSUP:
		return Error::Unsupported;
	case -ENOENT:
		return Error::NotFound;
	case -ENOBUFS:
		return Error::NoMemory;
	case -EINVAL:
		return Error::InvalidArgument;
	default:
		return Error::Internal;
	}
}

uint8_t MatterLevelToPlejd(uint8_t matter_level)
{
	return static_cast<uint8_t>((static_cast<uint16_t>(matter_level) * 255U) / 254U);
}

int MatterModeToPlejd(uint8_t matter_mode)
{
	switch (matter_mode) {
	case kMatterModeOff:
		return kPlejdModeOff;
	case kMatterModeHeat:
		return kPlejdModeHeat;
	default:
		return -ENOTSUP;
	}
}

uint8_t PlejdModeToMatter(uint8_t plejd_mode)
{
	return plejd_mode == kPlejdModeOff ? kMatterModeOff : kMatterModeHeat;
}

int16_t InitialSetpoint(int16_t min_centi, int16_t max_centi)
{
	if (min_centi > kDefaultSetpointCenti) {
		return min_centi;
	}
	if (max_centi < kDefaultSetpointCenti) {
		return max_centi;
	}
	return kDefaultSetpointCenti;
}

bool SetpointInRange(int16_t setpoint_centi, int16_t min_centi, int16_t max_centi)
{
	return setpoint_centi >= min_centi && setpoint_centi <= max_centi;
}

int16_t AdjustSetpoint(int16_t current_centi, int8_t amount,
		       int16_t min_centi, int16_t max_centi)
{
	int32_t setpoint = static_cast<int32_t>(current_centi) + static_cast<int32_t>(amount) * 10;

	if (setpoint < min_centi) {
		setpoint = min_centi;
	}
	if (setpoint > max_centi) {
		setpoint = max_centi;
	}
	return static_cast<int16_t>(setpoint);
}

bool CountsFit(size_t device_count, size_t scene_count, size_t max_endpoints)
{
	return device_count != 0U && device_count <= max_endpoints &&
	       scene_count <= max_endpoints - device_count;
}

Error ValidateDevice(const DeviceMap::Device *entry, uint16_t last_endpoint_id,
		     bool address_in_use)
{
	if (entry == nullptr || entry->address == 0U || entry->name == nullptr ||
	    entry->name[0] == '\0' || entry->endpoint_id <= last_endpoint_id ||
	    address_in_use) {
		return Error::InvalidArgument;
	}
	if (entry->thermostat != 0U &&
	    (entry->dimmable != 0U || entry->tunable_white != 0U ||
	     entry->min_heat_setpoint_centi >= entry->max_heat_setpoint_centi)) {
		return Error::InvalidArgument;
	}
	if (entry->tunable_white != 0U &&
	    (entry->dimmable == 0U || entry->color_temp_min_mireds == 0U ||
	     entry->color_temp_min_mireds >= entry->color_temp_max_mireds)) {
		return Error::InvalidArgument;
	}
	return Error::Ok;
}

Error ValidateScene(const DeviceMap::Scene *scene, uint16_t last_endpoint_id,
		    bool index_in_use)
{
	if (scene == nullptr || scene->id == nullptr || scene->id[0] == '\0' ||
	    scene->name == nullptr || scene->name[0] == '\0' ||
	    scene->endpoint_id <= last_endpoint_id || index_in_use) {
		return Error::InvalidArgument;
	}
	return Error::Ok;
}

} // namespace Plejd::Bridge
