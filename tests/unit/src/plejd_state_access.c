/*
 * Builds plejd_state.c and lets the tests clear its per-device state between
 * cases.
 */
#include "plejd_state.c"

void test_state_reset(void)
{
	memset(lightlevel_state_known, 0, sizeof(lightlevel_state_known));
	memset(lightlevel_state_on, 0, sizeof(lightlevel_state_on));
	memset(lightlevel_dim_known, 0, sizeof(lightlevel_dim_known));
	memset(lightlevel_state_dim, 0, sizeof(lightlevel_state_dim));
	memset(thermostat_state_known, 0, sizeof(thermostat_state_known));
	memset(last_thermostat_state, 0, sizeof(last_thermostat_state));
	memset(thermostat_error_known, 0, sizeof(thermostat_error_known));
	memset(thermostat_error_state, 0, sizeof(thermostat_error_state));
	memset(tracked_buttons, 0, sizeof(tracked_buttons));
}
