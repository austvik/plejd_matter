#include <errno.h>

#include "plejd_thermostat.h"

int PlejdBridge::ThermostatState::Decode(uint8_t encoded_state, const uint8_t *payload,
				   size_t payload_length)
{
	if (payload == nullptr || payload_length < 2U) {
		return -EINVAL;
	}

	const uint32_t packed = (static_cast<uint32_t>(encoded_state) << 16) |
				(static_cast<uint32_t>(payload[0]) << 8) | payload[1];
	const int16_t current_temperature =
		static_cast<int16_t>(static_cast<int32_t>(packed & 0x003fU) - 10);
	const int16_t heating_setpoint =
		static_cast<int16_t>(static_cast<int32_t>((packed & 0x1fc0U) >> 6) - 10);

	local_temperature_centi = current_temperature * 100;
	heating_setpoint_centi = heating_setpoint * 100;
	mode = static_cast<uint8_t>((packed & 0x01c000U) >> 14);
	error = (packed & 0x002000U) != 0U;
	heating_known = payload_length >= 3U;
	heating = heating_known && (payload[2] & 0x80U) != 0U;

	return 0;
}
