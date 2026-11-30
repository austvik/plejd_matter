#include <assert.h>
#include <errno.h>
#include <stdint.h>

#include "plejd_thermostat.h"

int main(void)
{
	const uint8_t payload[] = { 0xc7, 0xde, 0x80 };
	struct plejd_thermostat_state state;

	assert(plejd_thermostat_decode_state(0x01, payload, sizeof(payload),
					     &state) == 0);
	assert(state.mode == 7U);
	assert(state.local_temperature_centi == 2000);
	assert(state.heating_setpoint_centi == 2100);
	assert(!state.error);
	assert(state.heating_known);
	assert(state.heating);

	assert(plejd_thermostat_decode_state(0x01, payload, 1U, &state) ==
	       -EINVAL);

	return 0;
}
