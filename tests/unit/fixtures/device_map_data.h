#pragma once

/* Synthetic data; the firmware build generates the real header. */
inline constexpr size_t kPlejdDeviceMapCount = 3;
static const Plejd::DeviceMap::Device plejd_device_map[] = {
	{ 11, "Ceiling", "Living", 1, 0, 0, 0, 0, 0, 0, 3 },
	{ 29, "Strip", "Hall", 1, 1, 250, 455, 0, 0, 0, 8 },
	{ 36, "Floor", "Living", 0, 0, 0, 0, 1, 1500, 2700, 13 },
};

inline constexpr size_t kPlejdSceneMapCount = 2;
static const Plejd::DeviceMap::Scene plejd_scene_map[] = {
	{ 3, "scene-home", "Home", 37 },
	{ 7, "scene-morning", "Morning", 41 },
};

inline constexpr size_t kPlejdSceneButtonMapCount = 2;
static const Plejd::DeviceMap::SceneButton plejd_scene_button_map[] = {
	{ 31, 2, 7 },
	{ 55, 0, 3 },
};
