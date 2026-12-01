#include "device_map.h"

#include "device_map_data.h"

bool Plejd::DeviceMap::Device::Validate(uint16_t last_endpoint_id, bool address_in_use) const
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

bool Plejd::DeviceMap::Scene::Validate(uint16_t last_endpoint_id, bool index_in_use) const
{
	return id != nullptr && id[0] != '\0' && name != nullptr && name[0] != '\0' &&
	       endpoint_id > last_endpoint_id && !index_in_use;
}

size_t Plejd::DeviceMap::DeviceCount()
{
	return sizeof(plejd_device_map) / sizeof(plejd_device_map[0]);
}

const Plejd::DeviceMap::Device *Plejd::DeviceMap::DeviceAt(size_t index)
{
	if (index >= DeviceCount()) {
		return nullptr;
	}

	return &plejd_device_map[index];
}

const Plejd::DeviceMap::Device *Plejd::DeviceMap::FindDevice(uint8_t address)
{
	for (size_t i = 0; i < DeviceCount(); i++) {
		if (plejd_device_map[i].address == address) {
			return &plejd_device_map[i];
		}
	}

	return nullptr;
}

size_t Plejd::DeviceMap::SceneCount()
{
	return PLEJD_SCENE_MAP_COUNT;
}

const Plejd::DeviceMap::Scene *Plejd::DeviceMap::SceneAt(size_t index)
{
	if (index >= SceneCount()) {
		return nullptr;
	}

	return &plejd_scene_map[index];
}

const Plejd::DeviceMap::Scene *Plejd::DeviceMap::FindScene(uint8_t scene_index)
{
	for (size_t i = 0; i < SceneCount(); i++) {
		if (plejd_scene_map[i].index == scene_index) {
			return &plejd_scene_map[i];
		}
	}

	return nullptr;
}

const Plejd::DeviceMap::SceneButton *
Plejd::DeviceMap::FindSceneButton(uint8_t address, uint8_t button)
{
	for (size_t i = 0; i < PLEJD_SCENE_BUTTON_MAP_COUNT; i++) {
		if (plejd_scene_button_map[i].address == address &&
		    plejd_scene_button_map[i].button == button) {
			return &plejd_scene_button_map[i];
		}
	}

	return nullptr;
}
