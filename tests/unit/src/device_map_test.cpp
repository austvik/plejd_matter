#include <zephyr/ztest.h>

#include "device_map.h"

ZTEST_SUITE(device_map, NULL, NULL, NULL, NULL, NULL);

ZTEST(device_map, test_counts)
{
	zassert_equal(PlejdBridge::DeviceMap::DeviceCount(), 3U);
	zassert_equal(PlejdBridge::DeviceMap::SceneCount(), 2U);
}

ZTEST(device_map, test_at_bounds)
{
	zassert_not_null(PlejdBridge::DeviceMap::DeviceAt(0));
	zassert_not_null(PlejdBridge::DeviceMap::DeviceAt(2));
	zassert_is_null(PlejdBridge::DeviceMap::DeviceAt(3));
	zassert_not_null(PlejdBridge::DeviceMap::SceneAt(1));
	zassert_is_null(PlejdBridge::DeviceMap::SceneAt(2));
}

ZTEST(device_map, test_find_device_by_address)
{
	const PlejdBridge::DeviceMap::Device *strip = PlejdBridge::DeviceMap::FindDevice(29);

	zassert_not_null(strip);
	zassert_equal(strip->endpoint_id, 8U);
	zassert_true(strip->tunable_white);
	zassert_equal(strip->color_temp_min_mireds, 250U);
	zassert_equal(strip->color_temp_max_mireds, 455U);

	const PlejdBridge::DeviceMap::Device *floor = PlejdBridge::DeviceMap::FindDevice(36);

	zassert_not_null(floor);
	zassert_true(floor->thermostat);
	zassert_equal(floor->min_heat_setpoint_centi, 1500);
	zassert_equal(floor->max_heat_setpoint_centi, 2700);

	zassert_is_null(PlejdBridge::DeviceMap::FindDevice(99));
}

ZTEST(device_map, test_find_scene_by_index)
{
	const PlejdBridge::DeviceMap::Scene *scene = PlejdBridge::DeviceMap::FindScene(7);

	zassert_not_null(scene);
	zassert_equal(scene->endpoint_id, 41U);
	zassert_is_null(PlejdBridge::DeviceMap::FindScene(4));
}

ZTEST(device_map, test_find_scene_button)
{
	const PlejdBridge::DeviceMap::SceneButton *entry = PlejdBridge::DeviceMap::FindSceneButton(31, 2);

	zassert_not_null(entry);
	zassert_equal(entry->scene_index, 7U);
	zassert_is_null(PlejdBridge::DeviceMap::FindSceneButton(31, 0));
	zassert_is_null(PlejdBridge::DeviceMap::FindSceneButton(99, 2));
}

static PlejdBridge::DeviceMap::Device light(void)
{
	PlejdBridge::DeviceMap::Device entry = {};

	entry.address = 11;
	entry.name = "Ceiling";
	entry.room = "Living";
	entry.dimmable = 1;
	entry.endpoint_id = 5;
	return entry;
}

static PlejdBridge::DeviceMap::Device thermostat(void)
{
	PlejdBridge::DeviceMap::Device entry = {};

	entry.address = 36;
	entry.name = "Floor";
	entry.thermostat = 1;
	entry.min_heat_setpoint_centi = 1500;
	entry.max_heat_setpoint_centi = 2700;
	entry.endpoint_id = 6;
	return entry;
}

static PlejdBridge::DeviceMap::Device tunable(void)
{
	PlejdBridge::DeviceMap::Device entry = light();

	entry.tunable_white = 1;
	entry.color_temp_min_mireds = 250;
	entry.color_temp_max_mireds = 455;
	return entry;
}

ZTEST(device_map, test_valid_devices_are_accepted)
{
	PlejdBridge::DeviceMap::Device entry = light();

	zassert_true(entry.Validate(2, false));
	entry = thermostat();
	zassert_true(entry.Validate(2, false));
	entry = tunable();
	zassert_true(entry.Validate(2, false));
	entry = light();
	entry.dimmable = 0;
	zassert_true(entry.Validate(2, false));
}

ZTEST(device_map, test_invalid_device_identity_is_rejected)
{
	PlejdBridge::DeviceMap::Device entry = light();

	zassert_false(entry.Validate(2, true));
	entry.address = 0;
	zassert_false(entry.Validate(2, false));
	entry = light();
	entry.name = NULL;
	zassert_false(entry.Validate(2, false));
	entry.name = "";
	zassert_false(entry.Validate(2, false));
}

ZTEST(device_map, test_endpoint_ids_must_increase)
{
	PlejdBridge::DeviceMap::Device entry = light();

	zassert_false(entry.Validate(5, false));
	zassert_false(entry.Validate(6, false));
	zassert_true(entry.Validate(4, false));
}

ZTEST(device_map, test_invalid_thermostats_are_rejected)
{
	PlejdBridge::DeviceMap::Device entry = thermostat();

	entry.dimmable = 1;
	zassert_false(entry.Validate(2, false));
	entry = thermostat();
	entry.tunable_white = 1;
	zassert_false(entry.Validate(2, false));
	entry = thermostat();
	entry.min_heat_setpoint_centi = entry.max_heat_setpoint_centi;
	zassert_false(entry.Validate(2, false));
}

ZTEST(device_map, test_invalid_tunable_white_lights_are_rejected)
{
	PlejdBridge::DeviceMap::Device entry = tunable();

	entry.dimmable = 0;
	zassert_false(entry.Validate(2, false));
	entry = tunable();
	entry.color_temp_min_mireds = 0;
	zassert_false(entry.Validate(2, false));
	entry = tunable();
	entry.color_temp_min_mireds = entry.color_temp_max_mireds;
	zassert_false(entry.Validate(2, false));
}

ZTEST(device_map, test_scene_validation)
{
	PlejdBridge::DeviceMap::Scene scene = { 3, "scene-3", "Evening", 20 };

	zassert_true(scene.Validate(10, false));
	zassert_false(scene.Validate(10, true));
	zassert_false(scene.Validate(20, false));
	scene.id = NULL;
	zassert_false(scene.Validate(10, false));
	scene.id = "";
	zassert_false(scene.Validate(10, false));
	scene.id = "scene-3";
	scene.name = NULL;
	zassert_false(scene.Validate(10, false));
	scene.name = "";
	zassert_false(scene.Validate(10, false));
}
