#include <errno.h>

#include <zephyr/ztest.h>

extern "C" {
#include "plejd_thermostat.h"
}

ZTEST_SUITE(thermostat, NULL, NULL, NULL, NULL, NULL);

ZTEST(thermostat, test_decodes_full_state)
{
	const uint8_t payload[] = { 0xc7, 0xde, 0x80 };
	plejd_thermostat_state state;

	zassert_equal(plejd_thermostat_decode_state(0x01, payload, sizeof(payload), &state), 0);
	zassert_equal(state.mode, 7U);
	zassert_equal(state.local_temperature_centi, 2000);
	zassert_equal(state.heating_setpoint_centi, 2100);
	zassert_false(state.error);
	zassert_true(state.heating_known);
	zassert_true(state.heating);
}

ZTEST(thermostat, test_heating_unknown_without_third_byte)
{
	const uint8_t payload[] = { 0xc7, 0xde };
	plejd_thermostat_state state;

	zassert_equal(plejd_thermostat_decode_state(0x01, payload, sizeof(payload), &state), 0);
	zassert_false(state.heating_known);
	zassert_false(state.heating);
}

ZTEST(thermostat, test_heating_flag_clear)
{
	const uint8_t payload[] = { 0xc7, 0xde, 0x00 };
	plejd_thermostat_state state;

	zassert_equal(plejd_thermostat_decode_state(0x01, payload, sizeof(payload), &state), 0);
	zassert_true(state.heating_known);
	zassert_false(state.heating);
}

ZTEST(thermostat, test_rejects_invalid_arguments)
{
	const uint8_t payload[] = { 0xc7, 0xde, 0x80 };
	plejd_thermostat_state state;

	zassert_equal(plejd_thermostat_decode_state(0x01, payload, 1U, &state), -EINVAL);
	zassert_equal(plejd_thermostat_decode_state(0x01, NULL, sizeof(payload), &state), -EINVAL);
	zassert_equal(plejd_thermostat_decode_state(0x01, payload, sizeof(payload), NULL), -EINVAL);
}
