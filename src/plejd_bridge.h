#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "device_map.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Matter-independent decisions used by plejd_matter.cpp. */

enum plejd_bridge_error {
	PLEJD_BRIDGE_OK,
	PLEJD_BRIDGE_ERR_INCORRECT_STATE,
	PLEJD_BRIDGE_ERR_UNSUPPORTED,
	PLEJD_BRIDGE_ERR_NOT_FOUND,
	PLEJD_BRIDGE_ERR_NO_MEMORY,
	PLEJD_BRIDGE_ERR_INVALID_ARGUMENT,
	PLEJD_BRIDGE_ERR_INTERNAL,
};

/* Matter SystemModeEnum values the bridge understands. */
#define PLEJD_BRIDGE_MATTER_MODE_OFF 0U
#define PLEJD_BRIDGE_MATTER_MODE_HEAT 4U

/* Plejd thermostat modes. */
#define PLEJD_BRIDGE_PLEJD_MODE_OFF 0U
#define PLEJD_BRIDGE_PLEJD_MODE_HEAT 7U

/* Maps a negative errno from the monitor to a bridge error. */
enum plejd_bridge_error plejd_bridge_map_monitor_error(int error);

/* Matter level 0..254 to Plejd level 0..255. */
uint8_t plejd_bridge_matter_level_to_plejd(uint8_t matter_level);

/* Returns the Plejd mode, or -ENOTSUP if Matter mode has no Plejd equivalent. */
int plejd_bridge_matter_mode_to_plejd(uint8_t matter_mode);

/* Matter SystemModeEnum for a Plejd mode (anything but off is heat). */
uint8_t plejd_bridge_plejd_mode_to_matter(uint8_t plejd_mode);

/* Setpoint a thermostat starts with: 20 C clamped to the range. */
int16_t plejd_bridge_initial_setpoint(int16_t min_centi, int16_t max_centi);

bool plejd_bridge_setpoint_in_range(int16_t setpoint_centi, int16_t min_centi,
				    int16_t max_centi);

/* SetpointRaiseLower: amount is in 0.1 C steps; the result is clamped. */
int16_t plejd_bridge_adjust_setpoint(int16_t current_centi, int8_t amount,
				     int16_t min_centi, int16_t max_centi);

/* Returns true if the device and scene counts fit within max_endpoints. */
bool plejd_bridge_counts_fit(size_t device_count, size_t scene_count,
			     size_t max_endpoints);

/*
 * Validates a mapped output. last_endpoint_id is the previous endpoint (map
 * entries must be in increasing order) and address_in_use tells whether a
 * provider is already registered for the address.
 */
enum plejd_bridge_error plejd_bridge_validate_device(
	const struct plejd_device_map_entry *entry, uint16_t last_endpoint_id,
	bool address_in_use);

enum plejd_bridge_error plejd_bridge_validate_scene(
	const struct plejd_scene_map_entry *scene, uint16_t last_endpoint_id,
	bool index_in_use);

#ifdef __cplusplus
}
#endif
