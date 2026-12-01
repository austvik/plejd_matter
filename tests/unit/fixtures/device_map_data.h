#pragma once

#include <array>
#include "device_map.h"

/* Synthetic data; the firmware build generates the real header. */
namespace PlejdBridge::DeviceMap::Generated {

inline constexpr std::array<Device, 3> kDevices = {{
	{ 11, "Ceiling", "Living", 1, 0, 0, 0, 0, 0, 0, 3 },
	{ 29, "Strip", "Hall", 1, 1, 250, 455, 0, 0, 0, 8 },
	{ 36, "Floor", "Living", 0, 0, 0, 0, 1, 1500, 2700, 13 },
}};

inline constexpr std::array<Scene, 2> kScenes = {{
	{ 3, "scene-home", "Home", 37 },
	{ 7, "scene-morning", "Morning", 41 },
}};

inline constexpr std::array<SceneButton, 2> kSceneButtons = {{
	{ 31, 2, 7 },
	{ 55, 0, 3 },
}};

inline constexpr std::array<Motion, 2> kMotions = {{
	{ 46, 0, "Hallway motion", "Hallway", 0, 43 },
	{ 67, 1, "Closet motion", "Bedroom", 1, 44 },
}};

} // namespace PlejdBridge::DeviceMap::Generated
