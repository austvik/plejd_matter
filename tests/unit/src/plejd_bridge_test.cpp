#include <errno.h>

#include <zephyr/ztest.h>

#include "matter/plejd_bridge.h"

ZTEST_SUITE(plejd_bridge, NULL, NULL, NULL, NULL, NULL);

ZTEST(plejd_bridge, test_monitor_errors_are_mapped)
{
	zassert_equal(Plejd::Bridge::MapMonitorError(0), Plejd::Bridge::Error::Ok);
	zassert_equal(Plejd::Bridge::MapMonitorError(-ENOTCONN),
		      Plejd::Bridge::Error::IncorrectState);
	zassert_equal(Plejd::Bridge::MapMonitorError(-ENOTSUP),
		      Plejd::Bridge::Error::Unsupported);
	zassert_equal(Plejd::Bridge::MapMonitorError(-ENOENT),
		      Plejd::Bridge::Error::NotFound);
	zassert_equal(Plejd::Bridge::MapMonitorError(-ENOBUFS),
		      Plejd::Bridge::Error::NoMemory);
	zassert_equal(Plejd::Bridge::MapMonitorError(-EINVAL),
		      Plejd::Bridge::Error::InvalidArgument);
	zassert_equal(Plejd::Bridge::MapMonitorError(-EIO),
		      Plejd::Bridge::Error::Internal);
}

ZTEST(plejd_bridge, test_matter_level_scales_to_plejd_range)
{
	zassert_equal(Plejd::Bridge::MatterLevelToPlejd(0), 0);
	zassert_equal(Plejd::Bridge::MatterLevelToPlejd(127), 127);
	zassert_equal(Plejd::Bridge::MatterLevelToPlejd(254), 255);
}

ZTEST(plejd_bridge, test_matter_modes_map_to_plejd_modes)
{
	zassert_equal(Plejd::Bridge::MatterModeToPlejd(0), 0);
	zassert_equal(Plejd::Bridge::MatterModeToPlejd(4), 7);
	zassert_equal(Plejd::Bridge::MatterModeToPlejd(3), -ENOTSUP);
	zassert_equal(Plejd::Bridge::MatterModeToPlejd(1), -ENOTSUP);
}

ZTEST(plejd_bridge, test_plejd_modes_map_to_matter_modes)
{
	zassert_equal(Plejd::Bridge::PlejdModeToMatter(0), 0);
	zassert_equal(Plejd::Bridge::PlejdModeToMatter(7), 4);
	zassert_equal(Plejd::Bridge::PlejdModeToMatter(1), 4);
}

ZTEST(plejd_bridge, test_initial_setpoint_is_20c_clamped_to_range)
{
	zassert_equal(Plejd::Bridge::InitialSetpoint(1500, 2700), 2000);
	zassert_equal(Plejd::Bridge::InitialSetpoint(2200, 2700), 2200);
	zassert_equal(Plejd::Bridge::InitialSetpoint(1000, 1800), 1800);
	zassert_equal(Plejd::Bridge::InitialSetpoint(2000, 2000), 2000);
}

ZTEST(plejd_bridge, test_setpoint_range_is_inclusive)
{
	zassert_true(Plejd::Bridge::SetpointInRange(1500, 1500, 2700));
	zassert_true(Plejd::Bridge::SetpointInRange(2700, 1500, 2700));
	zassert_false(Plejd::Bridge::SetpointInRange(1499, 1500, 2700));
	zassert_false(Plejd::Bridge::SetpointInRange(2701, 1500, 2700));
}

ZTEST(plejd_bridge, test_setpoint_adjust_uses_tenth_degree_steps)
{
	zassert_equal(Plejd::Bridge::AdjustSetpoint(2000, 5, 1500, 2700), 2050);
	zassert_equal(Plejd::Bridge::AdjustSetpoint(2000, -10, 1500, 2700), 1900);
	zassert_equal(Plejd::Bridge::AdjustSetpoint(2000, 0, 1500, 2700), 2000);
}

ZTEST(plejd_bridge, test_setpoint_adjust_is_clamped)
{
	zassert_equal(Plejd::Bridge::AdjustSetpoint(2650, 127, 1500, 2700), 2700);
	zassert_equal(Plejd::Bridge::AdjustSetpoint(1550, -128, 1500, 2700), 1500);
	zassert_equal(Plejd::Bridge::AdjustSetpoint(32000, 127, 1500, 32767), 32767);
}

ZTEST(plejd_bridge, test_endpoint_counts)
{
	zassert_true(Plejd::Bridge::CountsFit(1, 0, 10));
	zassert_true(Plejd::Bridge::CountsFit(6, 4, 10));
	zassert_false(Plejd::Bridge::CountsFit(0, 0, 10));
	zassert_false(Plejd::Bridge::CountsFit(11, 0, 10));
	zassert_false(Plejd::Bridge::CountsFit(6, 5, 10));
	zassert_false(Plejd::Bridge::CountsFit(10, 1, 10));
}

static Plejd::DeviceMap::Device light(void)
{
	Plejd::DeviceMap::Device entry = {};

	entry.address = 11;
	entry.name = "Ceiling";
	entry.room = "Living";
	entry.dimmable = 1;
	entry.endpoint_id = 5;
	return entry;
}

static Plejd::DeviceMap::Device thermostat(void)
{
	Plejd::DeviceMap::Device entry = {};

	entry.address = 36;
	entry.name = "Floor";
	entry.thermostat = 1;
	entry.min_heat_setpoint_centi = 1500;
	entry.max_heat_setpoint_centi = 2700;
	entry.endpoint_id = 6;
	return entry;
}

static Plejd::DeviceMap::Device tunable(void)
{
	Plejd::DeviceMap::Device entry = light();

	entry.tunable_white = 1;
	entry.color_temp_min_mireds = 250;
	entry.color_temp_max_mireds = 455;
	return entry;
}

ZTEST(plejd_bridge, test_valid_devices_are_accepted)
{
	Plejd::DeviceMap::Device entry = light();

	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false), Plejd::Bridge::Error::Ok);
	entry = thermostat();
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false), Plejd::Bridge::Error::Ok);
	entry = tunable();
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false), Plejd::Bridge::Error::Ok);
	entry = light();
	entry.dimmable = 0;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false), Plejd::Bridge::Error::Ok);
}

ZTEST(plejd_bridge, test_invalid_device_identity_is_rejected)
{
	Plejd::DeviceMap::Device entry = light();

	zassert_equal(Plejd::Bridge::ValidateDevice(NULL, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, true),
		      Plejd::Bridge::Error::InvalidArgument);
	entry.address = 0;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
	entry = light();
	entry.name = NULL;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
	entry.name = "";
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
}

ZTEST(plejd_bridge, test_endpoint_ids_must_increase)
{
	Plejd::DeviceMap::Device entry = light();

	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 5, false),
		      Plejd::Bridge::Error::InvalidArgument);
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 6, false),
		      Plejd::Bridge::Error::InvalidArgument);
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 4, false), Plejd::Bridge::Error::Ok);
}

ZTEST(plejd_bridge, test_invalid_thermostats_are_rejected)
{
	Plejd::DeviceMap::Device entry = thermostat();

	entry.dimmable = 1;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
	entry = thermostat();
	entry.tunable_white = 1;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
	entry = thermostat();
	entry.min_heat_setpoint_centi = entry.max_heat_setpoint_centi;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
}

ZTEST(plejd_bridge, test_invalid_tunable_white_lights_are_rejected)
{
	Plejd::DeviceMap::Device entry = tunable();

	entry.dimmable = 0;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
	entry = tunable();
	entry.color_temp_min_mireds = 0;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
	entry = tunable();
	entry.color_temp_min_mireds = entry.color_temp_max_mireds;
	zassert_equal(Plejd::Bridge::ValidateDevice(&entry, 2, false),
		      Plejd::Bridge::Error::InvalidArgument);
}

ZTEST(plejd_bridge, test_scene_validation)
{
	Plejd::DeviceMap::Scene scene = { 3, "scene-3", "Evening", 20 };

	zassert_equal(Plejd::Bridge::ValidateScene(&scene, 10, false), Plejd::Bridge::Error::Ok);
	zassert_equal(Plejd::Bridge::ValidateScene(NULL, 10, false),
		      Plejd::Bridge::Error::InvalidArgument);
	zassert_equal(Plejd::Bridge::ValidateScene(&scene, 10, true),
		      Plejd::Bridge::Error::InvalidArgument);
	zassert_equal(Plejd::Bridge::ValidateScene(&scene, 20, false),
		      Plejd::Bridge::Error::InvalidArgument);
	scene.id = NULL;
	zassert_equal(Plejd::Bridge::ValidateScene(&scene, 10, false),
		      Plejd::Bridge::Error::InvalidArgument);
	scene.id = "";
	zassert_equal(Plejd::Bridge::ValidateScene(&scene, 10, false),
		      Plejd::Bridge::Error::InvalidArgument);
	scene.id = "scene-3";
	scene.name = NULL;
	zassert_equal(Plejd::Bridge::ValidateScene(&scene, 10, false),
		      Plejd::Bridge::Error::InvalidArgument);
	scene.name = "";
	zassert_equal(Plejd::Bridge::ValidateScene(&scene, 10, false),
		      Plejd::Bridge::Error::InvalidArgument);
}
