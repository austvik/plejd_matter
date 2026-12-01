#pragma once

#include <stdint.h>

static inline uint16_t plejd_kelvin_to_mireds(uint16_t kelvin)
{
	if (kelvin == 0U) {
		return 0U;
	}

	return (uint16_t)((1000000U + (uint32_t)kelvin / 2U) / kelvin);
}

static inline uint16_t plejd_mireds_to_kelvin(uint16_t mireds)
{
	if (mireds == 0U) {
		return 0U;
	}

	return (uint16_t)((1000000U + (uint32_t)mireds / 2U) / mireds);
}
