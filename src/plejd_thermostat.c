#include <errno.h>

#include "plejd_thermostat.h"

int plejd_thermostat_decode_state(uint8_t encoded_state,
				 const uint8_t *payload, size_t payload_length,
				 struct plejd_thermostat_state *state)
{
	if (payload == NULL || state == NULL || payload_length < 2U) {
		return -EINVAL;
	}

	uint32_t packed = ((uint32_t)encoded_state << 16) |
			  ((uint32_t)payload[0] << 8) | payload[1];
	int16_t current_temperature =
		(int16_t)((int32_t)(packed & 0x003fU) - 10);
	int16_t heating_setpoint =
		(int16_t)((int32_t)((packed & 0x1fc0U) >> 6) - 10);

	state->local_temperature_centi = current_temperature * 100;
	state->heating_setpoint_centi = heating_setpoint * 100;
	state->mode = (uint8_t)((packed & 0x01c000U) >> 14);
	state->error = (packed & 0x002000U) != 0U;
	state->heating_known = payload_length >= 3U;
	state->heating = state->heating_known &&
			 (payload[2] & 0x80U) != 0U;

	return 0;
}
