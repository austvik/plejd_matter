#include <zephyr/ztest.h>

#include "matter/plejd_thermostat_setpoint.h"

using PlejdMatter::ThermostatSetpoint;

ZTEST_SUITE(plejd_thermostat_setpoint, NULL, NULL, NULL, NULL, NULL);

ZTEST(plejd_thermostat_setpoint, test_initial_setpoint_is_20c_clamped_to_range)
{
	zassert_equal(ThermostatSetpoint(1500, 2700).Initial(), 2000);
	zassert_equal(ThermostatSetpoint(2200, 2700).Initial(), 2200);
	zassert_equal(ThermostatSetpoint(1000, 1800).Initial(), 1800);
	zassert_equal(ThermostatSetpoint(2000, 2000).Initial(), 2000);
}

ZTEST(plejd_thermostat_setpoint, test_setpoint_range_is_inclusive)
{
	const ThermostatSetpoint range(1500, 2700);
	zassert_true(range.InRange(1500));
	zassert_true(range.InRange(2700));
	zassert_false(range.InRange(1499));
	zassert_false(range.InRange(2701));
}

ZTEST(plejd_thermostat_setpoint, test_setpoint_adjust_uses_tenth_degree_steps)
{
	const ThermostatSetpoint range(1500, 2700);
	zassert_equal(range.Adjust(2000, 5), 2050);
	zassert_equal(range.Adjust(2000, -10), 1900);
	zassert_equal(range.Adjust(2000, 0), 2000);
}

ZTEST(plejd_thermostat_setpoint, test_setpoint_adjust_is_clamped)
{
	const ThermostatSetpoint range(1500, 2700);
	zassert_equal(range.Adjust(2650, 127), 2700);
	zassert_equal(range.Adjust(1550, -128), 1500);
	zassert_equal(ThermostatSetpoint(1500, 32'767).Adjust(32'000, 127), 32'767);
}
