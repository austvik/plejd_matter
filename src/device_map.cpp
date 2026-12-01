#include "device_map.h"

#include "device_map_data.h"

bool PlejdBridge::DeviceMap::Device::Validate(uint16_t last_endpoint_id, bool address_in_use) const
{
	if (address == 0U || name == nullptr || name[0] == '\0' ||
	    endpoint_id <= last_endpoint_id || address_in_use) {
		return false;
	}
	if (thermostat != 0U &&
	    (dimmable != 0U || tunable_white != 0U ||
	     min_heat_setpoint_centi >= max_heat_setpoint_centi)) {
		return false;
	}
	if (tunable_white != 0U &&
	    (dimmable == 0U || color_temp_min_mireds == 0U ||
	     color_temp_min_mireds >= color_temp_max_mireds)) {
		return false;
	}
	return true;
}

bool PlejdBridge::DeviceMap::Scene::Validate(uint16_t last_endpoint_id, bool index_in_use) const
{
	return id != nullptr && id[0] != '\0' && name != nullptr && name[0] != '\0' &&
	       endpoint_id > last_endpoint_id && !index_in_use;
}

bool PlejdBridge::DeviceMap::Motion::Validate(uint16_t last_endpoint_id,
					bool address_in_use) const
{
	return address != 0U && name != nullptr && name[0] != '\0' &&
	       endpoint_id > last_endpoint_id && !address_in_use;
}

size_t PlejdBridge::DeviceMap::DeviceCount()
{
	return Generated::kDevices.size();
}

const PlejdBridge::DeviceMap::Device *PlejdBridge::DeviceMap::DeviceAt(size_t index)
{
	if (index >= DeviceCount()) {
		return nullptr;
	}

	return &Generated::kDevices[index];
}

const PlejdBridge::DeviceMap::Device *PlejdBridge::DeviceMap::FindDevice(uint8_t address)
{
	for (size_t i = 0; i < DeviceCount(); i++) {
		if (Generated::kDevices[i].address == address) {
			return &Generated::kDevices[i];
		}
	}

	return nullptr;
}

size_t PlejdBridge::DeviceMap::SceneCount()
{
	return Generated::kScenes.size();
}

const PlejdBridge::DeviceMap::Scene *PlejdBridge::DeviceMap::SceneAt(size_t index)
{
	if (index >= SceneCount()) {
		return nullptr;
	}

	return &Generated::kScenes[index];
}

const PlejdBridge::DeviceMap::Scene *PlejdBridge::DeviceMap::FindScene(uint8_t scene_index)
{
	for (size_t i = 0; i < SceneCount(); i++) {
		if (Generated::kScenes[i].index == scene_index) {
			return &Generated::kScenes[i];
		}
	}

	return nullptr;
}

const PlejdBridge::DeviceMap::SceneButton *
PlejdBridge::DeviceMap::FindSceneButton(uint8_t address, uint8_t button)
{
	for (const auto &sceneButton : Generated::kSceneButtons) {
		if (sceneButton.address == address && sceneButton.button == button) {
			return &sceneButton;
		}
	}

	return nullptr;
}

size_t PlejdBridge::DeviceMap::MotionCount()
{
	return Generated::kMotions.size();
}

const PlejdBridge::DeviceMap::Motion *PlejdBridge::DeviceMap::MotionAt(size_t index)
{
	return index < MotionCount() ? &Generated::kMotions[index] : nullptr;
}

const PlejdBridge::DeviceMap::Motion *PlejdBridge::DeviceMap::FindMotion(uint8_t address)
{
	for (const auto &motion : Generated::kMotions) {
		if (motion.address == address) {
			return &motion;
		}
	}
	return nullptr;
}
