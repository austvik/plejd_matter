#include <errno.h>

#include <zephyr/ztest.h>

#include "plejd/plejd_thermostat.h"

ZTEST_SUITE(thermostat, NULL, NULL, NULL, NULL, NULL);

ZTEST(thermostat, test_decodes_full_state)
{
	const uint8_t payload[] = { 0xc7, 0xde, 0x80 };
	PlejdBridge::ThermostatState state;

	zassert_equal(state.Decode(0x01, payload, sizeof(payload)), 0);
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
	PlejdBridge::ThermostatState state;

	zassert_equal(state.Decode(0x01, payload, sizeof(payload)), 0);
	zassert_false(state.heating_known);
	zassert_false(state.heating);
}

ZTEST(thermostat, test_heating_flag_clear)
{
	const uint8_t payload[] = { 0xc7, 0xde, 0x00 };
	PlejdBridge::ThermostatState state;

	zassert_equal(state.Decode(0x01, payload, sizeof(payload)), 0);
	zassert_true(state.heating_known);
	zassert_false(state.heating);
}

ZTEST(thermostat, test_decode_method_rejects_invalid_input_without_changing_state)
{
	const uint8_t payload[] = { 0xc7, 0xde };
	PlejdBridge::ThermostatState state{ 100, 200, 3, true, true, true };

	zassert_equal(state.Decode(0x01, nullptr, sizeof(payload)), -EINVAL);
	zassert_equal(state.Decode(0x01, payload, 1U), -EINVAL);
	zassert_equal(state.local_temperature_centi, 100);
	zassert_equal(state.heating_setpoint_centi, 200);
	zassert_equal(state.mode, 3);
	zassert_true(state.error);
	zassert_true(state.heating_known);
	zassert_true(state.heating);
}
