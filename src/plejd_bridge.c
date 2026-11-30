#include "plejd_bridge.h"

#include <errno.h>

#define SETPOINT_DEFAULT_CENTI 2000

enum plejd_bridge_error plejd_bridge_map_monitor_error(int error)
{
	switch (error) {
	case 0:
		return PLEJD_BRIDGE_OK;
	case -ENOTCONN:
		return PLEJD_BRIDGE_ERR_INCORRECT_STATE;
	case -ENOTSUP:
		return PLEJD_BRIDGE_ERR_UNSUPPORTED;
	case -ENOENT:
		return PLEJD_BRIDGE_ERR_NOT_FOUND;
	case -ENOBUFS:
		return PLEJD_BRIDGE_ERR_NO_MEMORY;
	case -EINVAL:
		return PLEJD_BRIDGE_ERR_INVALID_ARGUMENT;
	default:
		return PLEJD_BRIDGE_ERR_INTERNAL;
	}
}

uint8_t plejd_bridge_matter_level_to_plejd(uint8_t matter_level)
{
	return (uint8_t)(((uint16_t)matter_level * 255U) / 254U);
}

int plejd_bridge_matter_mode_to_plejd(uint8_t matter_mode)
{
	switch (matter_mode) {
	case PLEJD_BRIDGE_MATTER_MODE_OFF:
		return PLEJD_BRIDGE_PLEJD_MODE_OFF;
	case PLEJD_BRIDGE_MATTER_MODE_HEAT:
		return PLEJD_BRIDGE_PLEJD_MODE_HEAT;
	default:
		return -ENOTSUP;
	}
}

uint8_t plejd_bridge_plejd_mode_to_matter(uint8_t plejd_mode)
{
	return plejd_mode == PLEJD_BRIDGE_PLEJD_MODE_OFF ?
		       PLEJD_BRIDGE_MATTER_MODE_OFF :
		       PLEJD_BRIDGE_MATTER_MODE_HEAT;
}

int16_t plejd_bridge_initial_setpoint(int16_t min_centi, int16_t max_centi)
{
	if (min_centi > SETPOINT_DEFAULT_CENTI) {
		return min_centi;
	}
	if (max_centi < SETPOINT_DEFAULT_CENTI) {
		return max_centi;
	}
	return SETPOINT_DEFAULT_CENTI;
}

bool plejd_bridge_setpoint_in_range(int16_t setpoint_centi, int16_t min_centi,
				    int16_t max_centi)
{
	return setpoint_centi >= min_centi && setpoint_centi <= max_centi;
}

int16_t plejd_bridge_adjust_setpoint(int16_t current_centi, int8_t amount,
				     int16_t min_centi, int16_t max_centi)
{
	int32_t setpoint = (int32_t)current_centi + (int32_t)amount * 10;

	if (setpoint < min_centi) {
		setpoint = min_centi;
	}
	if (setpoint > max_centi) {
		setpoint = max_centi;
	}
	return (int16_t)setpoint;
}

bool plejd_bridge_counts_fit(size_t device_count, size_t scene_count,
			     size_t max_endpoints)
{
	return device_count != 0U && device_count <= max_endpoints &&
	       scene_count <= max_endpoints - device_count;
}

enum plejd_bridge_error plejd_bridge_validate_device(
	const struct plejd_device_map_entry *entry, uint16_t last_endpoint_id,
	bool address_in_use)
{
	if (entry == NULL || entry->address == 0U || entry->name == NULL ||
	    entry->name[0] == '\0' || entry->endpoint_id <= last_endpoint_id ||
	    address_in_use) {
		return PLEJD_BRIDGE_ERR_INVALID_ARGUMENT;
	}
	if (entry->thermostat != 0U &&
	    (entry->dimmable != 0U || entry->tunable_white != 0U ||
	     entry->min_heat_setpoint_centi >= entry->max_heat_setpoint_centi)) {
		return PLEJD_BRIDGE_ERR_INVALID_ARGUMENT;
	}
	if (entry->tunable_white != 0U &&
	    (entry->dimmable == 0U || entry->color_temp_min_mireds == 0U ||
	     entry->color_temp_min_mireds >= entry->color_temp_max_mireds)) {
		return PLEJD_BRIDGE_ERR_INVALID_ARGUMENT;
	}
	return PLEJD_BRIDGE_OK;
}

enum plejd_bridge_error plejd_bridge_validate_scene(
	const struct plejd_scene_map_entry *scene, uint16_t last_endpoint_id,
	bool index_in_use)
{
	if (scene == NULL || scene->id == NULL || scene->id[0] == '\0' ||
	    scene->name == NULL || scene->name[0] == '\0' ||
	    scene->endpoint_id <= last_endpoint_id || index_in_use) {
		return PLEJD_BRIDGE_ERR_INVALID_ARGUMENT;
	}
	return PLEJD_BRIDGE_OK;
}
