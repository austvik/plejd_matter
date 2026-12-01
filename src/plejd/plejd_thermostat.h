#pragma once

#include <stddef.h>
#include <stdint.h>

namespace PlejdBridge {

struct ThermostatState {
	int16_t local_temperature_centi;
	int16_t heating_setpoint_centi;
	uint8_t mode;
	bool error;
	bool heating_known;
	bool heating;

	int Decode(uint8_t encoded_state, const uint8_t *payload, size_t payload_length);
};

} // namespace PlejdBridge
