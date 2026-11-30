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
	uint16_t endpoint_id;
};

struct plejd_scene_map_entry {
	uint8_t index;
	const char *id;
	const char *name;
	uint16_t endpoint_id;
};

struct plejd_scene_button_map_entry {
	uint8_t address;
	uint8_t button;
	uint8_t scene_index;
};

size_t plejd_device_map_count(void);
const struct plejd_device_map_entry *plejd_device_map_at(size_t index);
const struct plejd_device_map_entry *plejd_device_map_find(uint8_t address);
size_t plejd_scene_map_count(void);
const struct plejd_scene_map_entry *plejd_scene_map_at(size_t index);
const struct plejd_scene_map_entry *plejd_scene_map_find(uint8_t scene_index);
const struct plejd_scene_button_map_entry *
plejd_scene_button_map_find(uint8_t address, uint8_t button);

#ifdef __cplusplus
}
#endif
