#include "device_map.h"

#include "device_map_data.h"

size_t plejd_device_map_count(void)
{
	return sizeof(plejd_device_map) / sizeof(plejd_device_map[0]);
}

const struct plejd_device_map_entry *plejd_device_map_at(size_t index)
{
	if (index >= plejd_device_map_count()) {
		return NULL;
	}

	return &plejd_device_map[index];
}

const struct plejd_device_map_entry *plejd_device_map_find(uint8_t address)
{
	for (size_t i = 0; i < plejd_device_map_count(); i++) {
		if (plejd_device_map[i].address == address) {
			return &plejd_device_map[i];
		}
	}

	return NULL;
}
