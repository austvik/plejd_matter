#pragma once

#include <stddef.h>
#include <stdint.h>

struct plejd_device_map_entry {
	uint8_t address;
	const char *name;
	const char *room;
};

size_t plejd_device_map_count(void);
const struct plejd_device_map_entry *plejd_device_map_at(size_t index);
const struct plejd_device_map_entry *plejd_device_map_find(uint8_t address);
