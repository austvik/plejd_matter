#pragma once

#include <stddef.h>
#include <stdint.h>

#include <app/util/af-types.h>

#include "matter_bridged_device.h"

namespace PlejdMatter {

template <typename T, size_t N> constexpr size_t ArraySize(const T (&)[N])
{
	return N;
}

extern EmberAfEndpointType bridgedLightEndpoint;
extern EmberAfEndpointType bridgedDimmableLightEndpoint;
extern EmberAfEndpointType bridgedTunableWhiteLightEndpoint;
extern EmberAfEndpointType bridgedSceneEndpoint;
extern EmberAfEndpointType bridgedThermostatEndpoint;
extern EmberAfEndpointType bridgedOccupancyEndpoint;

extern const size_t kLightDataVersionSize;
extern const size_t kDimmableLightDataVersionSize;
extern const size_t kTunableWhiteLightDataVersionSize;
extern const size_t kThermostatDataVersionSize;
extern const size_t kSceneDataVersionSize;
extern const size_t kOccupancyDataVersionSize;

inline constexpr uint8_t kBridgedOnOffEndpointVersion = 3;
inline constexpr chip::DeviceTypeId kOnOffLightDeviceType =
	static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::OnOffLight);
inline constexpr chip::DeviceTypeId kDimmableLightDeviceType = 0x0101;
inline constexpr chip::DeviceTypeId kColorTemperatureLightDeviceType = 0x010c;
inline constexpr chip::DeviceTypeId kThermostatDeviceType = 0x0301;
inline constexpr chip::DeviceTypeId kOccupancySensorDeviceType = 0x0107;
inline constexpr EmberAfDeviceType kBridgedOnOffDeviceTypes[] = {
	{ kOnOffLightDeviceType, kBridgedOnOffEndpointVersion },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

inline constexpr EmberAfDeviceType kBridgedDimmableLightDeviceTypes[] = {
	{ kDimmableLightDeviceType, kBridgedOnOffEndpointVersion },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

inline constexpr EmberAfDeviceType kBridgedColorTemperatureLightDeviceTypes[] = {
	{ kColorTemperatureLightDeviceType, 1 },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

inline constexpr EmberAfDeviceType kBridgedThermostatDeviceTypes[] = {
	{ kThermostatDeviceType, 4 },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

inline constexpr EmberAfDeviceType kBridgedSceneDeviceTypes[] = {
	{ kOnOffLightDeviceType, kBridgedOnOffEndpointVersion },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

inline constexpr EmberAfDeviceType kBridgedOccupancyDeviceTypes[] = {
	{ kOccupancySensorDeviceType, 4 },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};


} // namespace PlejdMatter
