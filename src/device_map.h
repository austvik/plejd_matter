#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct plejd_device_map_entry {
	uint8_t address;
	const char *name;
	const char *room;
	uint8_t dimmable;
	uint8_t tunable_white;
	uint16_t color_temp_min_mireds;
	uint16_t color_temp_max_mireds;
	uint8_t thermostat;
	int16_t min_heat_setpoint_centi;
	int16_t max_heat_setpoint_centi;
};

size_t plejd_device_map_count(void);
const struct plejd_device_map_entry *plejd_device_map_at(size_t index);
const struct plejd_device_map_entry *plejd_device_map_find(uint8_t address);

#ifdef __cplusplus
}
#endif
