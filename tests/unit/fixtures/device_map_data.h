#pragma once

/* Synthetic data; the firmware build generates the real header. */
#define PLEJD_DEVICE_MAP_COUNT 3
static const struct plejd_device_map_entry plejd_device_map[] = {
	{ 11, "Ceiling", "Living", 1, 0, 0, 0, 0, 0, 0, 3 },
	{ 29, "Strip", "Hall", 1, 1, 250, 455, 0, 0, 0, 8 },
	{ 36, "Floor", "Living", 0, 0, 0, 0, 1, 1500, 2700, 13 },
};

#define PLEJD_SCENE_MAP_COUNT 2
static const struct plejd_scene_map_entry plejd_scene_map[] = {
	{ 3, "scene-home", "Home", 37 },
	{ 7, "scene-morning", "Morning", 41 },
};

#define PLEJD_SCENE_BUTTON_MAP_COUNT 2
static const struct plejd_scene_button_map_entry plejd_scene_button_map[] = {
	{ 31, 2, 7 },
	{ 55, 0, 3 },
};
