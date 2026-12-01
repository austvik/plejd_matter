#pragma once

#include <stddef.h>
#include <stdint.h>

namespace PlejdBridge::DeviceMap {

struct Device {
	uint8_t address;
	const char *name;
	const char *room;
	uint8_t dimmable;
	uint8_t tunable_white;
	uint16_t color_temp_min_mireds;
	uint16_t color_temp_max_mireds;
	uint8_t thermostat;
	int16_t min_heat_setpoint_centi;
	int16_t max_heat_setpoint_centi;
	uint16_t endpoint_id;

	bool Validate(uint16_t last_endpoint_id, bool address_in_use) const;
};

struct Scene {
	uint8_t index;
	const char *id;
	const char *name;
	uint16_t endpoint_id;

	bool Validate(uint16_t last_endpoint_id, bool index_in_use) const;
};

struct SceneButton {
	uint8_t address;
	uint8_t button;
	uint8_t scene_index;
};

struct Motion {
	uint8_t address;
	uint8_t input;
	const char *name;
	const char *room;
	uint8_t infer_from_output;
	uint16_t endpoint_id;

	bool Validate(uint16_t last_endpoint_id, bool address_in_use) const;
};

size_t DeviceCount();
const Device *DeviceAt(size_t index);
const Device *FindDevice(uint8_t address);
size_t SceneCount();
const Scene *SceneAt(size_t index);
const Scene *FindScene(uint8_t scene_index);
const SceneButton *FindSceneButton(uint8_t address, uint8_t button);
size_t MotionCount();
const Motion *MotionAt(size_t index);
const Motion *FindMotion(uint8_t address);
} // namespace PlejdBridge::DeviceMap
