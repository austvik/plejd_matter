#include <errno.h>

#include <zephyr/ztest.h>

#include "plejd_bridge.h"

ZTEST_SUITE(plejd_bridge, NULL, NULL, NULL, NULL, NULL);

ZTEST(plejd_bridge, test_monitor_errors_are_mapped)
{
	zassert_equal(plejd_bridge_map_monitor_error(0), PLEJD_BRIDGE_OK);
	zassert_equal(plejd_bridge_map_monitor_error(-ENOTCONN),
		      PLEJD_BRIDGE_ERR_INCORRECT_STATE);
	zassert_equal(plejd_bridge_map_monitor_error(-ENOTSUP),
		      PLEJD_BRIDGE_ERR_UNSUPPORTED);
	zassert_equal(plejd_bridge_map_monitor_error(-ENOENT),
		      PLEJD_BRIDGE_ERR_NOT_FOUND);
	zassert_equal(plejd_bridge_map_monitor_error(-ENOBUFS),
		      PLEJD_BRIDGE_ERR_NO_MEMORY);
	zassert_equal(plejd_bridge_map_monitor_error(-EINVAL),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	zassert_equal(plejd_bridge_map_monitor_error(-EIO),
		      PLEJD_BRIDGE_ERR_INTERNAL);
}

ZTEST(plejd_bridge, test_matter_level_scales_to_plejd_range)
{
	zassert_equal(plejd_bridge_matter_level_to_plejd(0), 0);
	zassert_equal(plejd_bridge_matter_level_to_plejd(127), 127);
	zassert_equal(plejd_bridge_matter_level_to_plejd(254), 255);
}

ZTEST(plejd_bridge, test_matter_modes_map_to_plejd_modes)
{
	zassert_equal(plejd_bridge_matter_mode_to_plejd(0), 0);
	zassert_equal(plejd_bridge_matter_mode_to_plejd(4), 7);
	zassert_equal(plejd_bridge_matter_mode_to_plejd(3), -ENOTSUP);
	zassert_equal(plejd_bridge_matter_mode_to_plejd(1), -ENOTSUP);
}

ZTEST(plejd_bridge, test_plejd_modes_map_to_matter_modes)
{
	zassert_equal(plejd_bridge_plejd_mode_to_matter(0), 0);
	zassert_equal(plejd_bridge_plejd_mode_to_matter(7), 4);
	zassert_equal(plejd_bridge_plejd_mode_to_matter(1), 4);
}

ZTEST(plejd_bridge, test_initial_setpoint_is_20c_clamped_to_range)
{
	zassert_equal(plejd_bridge_initial_setpoint(1500, 2700), 2000);
	zassert_equal(plejd_bridge_initial_setpoint(2200, 2700), 2200);
	zassert_equal(plejd_bridge_initial_setpoint(1000, 1800), 1800);
	zassert_equal(plejd_bridge_initial_setpoint(2000, 2000), 2000);
}

ZTEST(plejd_bridge, test_setpoint_range_is_inclusive)
{
	zassert_true(plejd_bridge_setpoint_in_range(1500, 1500, 2700));
	zassert_true(plejd_bridge_setpoint_in_range(2700, 1500, 2700));
	zassert_false(plejd_bridge_setpoint_in_range(1499, 1500, 2700));
	zassert_false(plejd_bridge_setpoint_in_range(2701, 1500, 2700));
}

ZTEST(plejd_bridge, test_setpoint_adjust_uses_tenth_degree_steps)
{
	zassert_equal(plejd_bridge_adjust_setpoint(2000, 5, 1500, 2700), 2050);
	zassert_equal(plejd_bridge_adjust_setpoint(2000, -10, 1500, 2700), 1900);
	zassert_equal(plejd_bridge_adjust_setpoint(2000, 0, 1500, 2700), 2000);
}

ZTEST(plejd_bridge, test_setpoint_adjust_is_clamped)
{
	zassert_equal(plejd_bridge_adjust_setpoint(2650, 127, 1500, 2700), 2700);
	zassert_equal(plejd_bridge_adjust_setpoint(1550, -128, 1500, 2700), 1500);
	zassert_equal(plejd_bridge_adjust_setpoint(32000, 127, 1500, 32767), 32767);
}

ZTEST(plejd_bridge, test_endpoint_counts)
{
	zassert_true(plejd_bridge_counts_fit(1, 0, 10));
	zassert_true(plejd_bridge_counts_fit(6, 4, 10));
	zassert_false(plejd_bridge_counts_fit(0, 0, 10));
	zassert_false(plejd_bridge_counts_fit(11, 0, 10));
	zassert_false(plejd_bridge_counts_fit(6, 5, 10));
	zassert_false(plejd_bridge_counts_fit(10, 1, 10));
}

static struct plejd_device_map_entry light(void)
{
	struct plejd_device_map_entry entry = {};

	entry.address = 11;
	entry.name = "Ceiling";
	entry.room = "Living";
	entry.dimmable = 1;
	entry.endpoint_id = 5;
	return entry;
}

static struct plejd_device_map_entry thermostat(void)
{
	struct plejd_device_map_entry entry = {};

	entry.address = 36;
	entry.name = "Floor";
	entry.thermostat = 1;
	entry.min_heat_setpoint_centi = 1500;
	entry.max_heat_setpoint_centi = 2700;
	entry.endpoint_id = 6;
	return entry;
}

static struct plejd_device_map_entry tunable(void)
{
	struct plejd_device_map_entry entry = light();

	entry.tunable_white = 1;
	entry.color_temp_min_mireds = 250;
	entry.color_temp_max_mireds = 455;
	return entry;
}

ZTEST(plejd_bridge, test_valid_devices_are_accepted)
{
	struct plejd_device_map_entry entry = light();

	zassert_equal(plejd_bridge_validate_device(&entry, 2, false), PLEJD_BRIDGE_OK);
	entry = thermostat();
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false), PLEJD_BRIDGE_OK);
	entry = tunable();
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false), PLEJD_BRIDGE_OK);
	entry = light();
	entry.dimmable = 0;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false), PLEJD_BRIDGE_OK);
}

ZTEST(plejd_bridge, test_invalid_device_identity_is_rejected)
{
	struct plejd_device_map_entry entry = light();

	zassert_equal(plejd_bridge_validate_device(NULL, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	zassert_equal(plejd_bridge_validate_device(&entry, 2, true),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	entry.address = 0;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	entry = light();
	entry.name = NULL;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	entry.name = "";
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
}

ZTEST(plejd_bridge, test_endpoint_ids_must_increase)
{
	struct plejd_device_map_entry entry = light();

	zassert_equal(plejd_bridge_validate_device(&entry, 5, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	zassert_equal(plejd_bridge_validate_device(&entry, 6, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	zassert_equal(plejd_bridge_validate_device(&entry, 4, false), PLEJD_BRIDGE_OK);
}

ZTEST(plejd_bridge, test_invalid_thermostats_are_rejected)
{
	struct plejd_device_map_entry entry = thermostat();

	entry.dimmable = 1;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	entry = thermostat();
	entry.tunable_white = 1;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	entry = thermostat();
	entry.min_heat_setpoint_centi = entry.max_heat_setpoint_centi;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
}

ZTEST(plejd_bridge, test_invalid_tunable_white_lights_are_rejected)
{
	struct plejd_device_map_entry entry = tunable();

	entry.dimmable = 0;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	entry = tunable();
	entry.color_temp_min_mireds = 0;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	entry = tunable();
	entry.color_temp_min_mireds = entry.color_temp_max_mireds;
	zassert_equal(plejd_bridge_validate_device(&entry, 2, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
}

ZTEST(plejd_bridge, test_scene_validation)
{
	struct plejd_scene_map_entry scene = { 3, "scene-3", "Evening", 20 };

	zassert_equal(plejd_bridge_validate_scene(&scene, 10, false), PLEJD_BRIDGE_OK);
	zassert_equal(plejd_bridge_validate_scene(NULL, 10, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	zassert_equal(plejd_bridge_validate_scene(&scene, 10, true),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	zassert_equal(plejd_bridge_validate_scene(&scene, 20, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	scene.id = NULL;
	zassert_equal(plejd_bridge_validate_scene(&scene, 10, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	scene.id = "";
	zassert_equal(plejd_bridge_validate_scene(&scene, 10, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	scene.id = "scene-3";
	scene.name = NULL;
	zassert_equal(plejd_bridge_validate_scene(&scene, 10, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
	scene.name = "";
	zassert_equal(plejd_bridge_validate_scene(&scene, 10, false),
		      PLEJD_BRIDGE_ERR_INVALID_ARGUMENT);
}
