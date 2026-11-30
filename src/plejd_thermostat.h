#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct plejd_thermostat_state {
	int16_t local_temperature_centi;
	int16_t heating_setpoint_centi;
	uint8_t mode;
	bool error;
	bool heating_known;
	bool heating;
};

int plejd_thermostat_decode_state(uint8_t encoded_state,
				 const uint8_t *payload, size_t payload_length,
				 struct plejd_thermostat_state *state);
