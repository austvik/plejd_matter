#include <zephyr/ztest.h>

extern "C" {
#include "device_map.h"
}

ZTEST_SUITE(device_map, NULL, NULL, NULL, NULL, NULL);

ZTEST(device_map, test_counts)
{
	zassert_equal(plejd_device_map_count(), 3U);
	zassert_equal(plejd_scene_map_count(), 2U);
}

ZTEST(device_map, test_at_bounds)
{
	zassert_not_null(plejd_device_map_at(0));
	zassert_not_null(plejd_device_map_at(2));
	zassert_is_null(plejd_device_map_at(3));
	zassert_not_null(plejd_scene_map_at(1));
	zassert_is_null(plejd_scene_map_at(2));
}

ZTEST(device_map, test_find_device_by_address)
{
	const plejd_device_map_entry *strip = plejd_device_map_find(29);

	zassert_not_null(strip);
	zassert_equal(strip->endpoint_id, 8U);
	zassert_true(strip->tunable_white);
	zassert_equal(strip->color_temp_min_mireds, 250U);
	zassert_equal(strip->color_temp_max_mireds, 455U);

	const plejd_device_map_entry *floor = plejd_device_map_find(36);

	zassert_not_null(floor);
	zassert_true(floor->thermostat);
	zassert_equal(floor->min_heat_setpoint_centi, 1500);
	zassert_equal(floor->max_heat_setpoint_centi, 2700);

	zassert_is_null(plejd_device_map_find(99));
}

ZTEST(device_map, test_find_scene_by_index)
{
	const plejd_scene_map_entry *scene = plejd_scene_map_find(7);

	zassert_not_null(scene);
	zassert_equal(scene->endpoint_id, 41U);
	zassert_is_null(plejd_scene_map_find(4));
}

ZTEST(device_map, test_find_scene_button)
{
	const plejd_scene_button_map_entry *entry = plejd_scene_button_map_find(31, 2);

	zassert_not_null(entry);
	zassert_equal(entry->scene_index, 7U);
	zassert_is_null(plejd_scene_button_map_find(31, 0));
	zassert_is_null(plejd_scene_button_map_find(99, 2));
}
