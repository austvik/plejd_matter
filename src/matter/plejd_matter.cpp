#include "matter_bridge.h"

#include <cerrno>
#include <cstdio>
#include <cstring>

#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <app-common/zap-generated/ids/Clusters.h>
#include <app/server/Server.h>
#include <app/clusters/color-control-server/color-control-server.h>
#include <app/clusters/level-control/level-control.h>
#include <app/util/attribute-storage.h>
#include <protocols/interaction_model/StatusCode.h>
#include <platform/PlatformManager.h>

#include "app/matter_init.h"
#include "app/task_executor.h"
#include "bridge_manager.h"
#include "clusters/identify.h"
#include "device_map.h"
#include "plejd/discovery.h"
#include "monitor.h"
#include "plejd_bridge.h"
#include "watchdog.h"
#include "matter_bridged_device.h"
#include "plejd_light_device.h"
#include "plejd_matter_endpoints.h"
#include "plejd_scene_device.h"
#include "plejd_thermostat_device.h"

LOG_MODULE_REGISTER(app, CONFIG_CHIP_APP_LOG_LEVEL);

#include "plejd_groups_handler.h"
#include "plejd_matter_updates.h"
#include "plejd_thermostat_handler.h"

extern void emberAfLevelControlClusterServerInitCallback(chip::EndpointId endpoint);
extern void emberAfColorControlClusterServerInitCallback(chip::EndpointId endpoint);

namespace {

using chip::ClusterId;
using chip::AttributeId;
using namespace chip::app::Clusters;
using namespace PlejdMatter;

constexpr chip::EndpointId kAggregatorEndpointId = 1;
constexpr size_t kAddressCount = 256;

constexpr size_t kSceneIndexCount = 256;

void ScenePulseResetHandler(struct k_work *work);

PlejdOnOffProvider *sProviders[kAddressCount]{};
PlejdThermostatProvider *sThermostatProviders[kAddressCount]{};
PlejdSceneProvider *sSceneProviders[kSceneIndexCount]{};
UpdateRouter sUpdateRouter(sProviders, sThermostatProviders, sSceneProviders);
PlejdGroupsCommandHandler *sGroupsCommandHandlers[kAddressCount]{};
PlejdThermostatCommandHandler *sThermostatCommandHandlers[kAddressCount]{};
Nrf::Matter::IdentifyCluster sIdentifyCluster(kAggregatorEndpointId, true);
bool sPlejdDiscoveryInitialized = false;
bool sMatterBleAdvertisingStarted = false;
bool sPlejdDiscoveryStarted = false;
Plejd::Crypto *sCrypto;
Plejd::Auth *sAuth;

constexpr bool CountsFit(size_t deviceCount, size_t sceneCount, size_t maxEndpoints)
{
	return deviceCount != 0U && deviceCount <= maxEndpoints &&
	       sceneCount <= maxEndpoints - deviceCount;
}

static_assert(CountsFit(1, 0, 10) && CountsFit(6, 4, 10));
static_assert(!CountsFit(0, 0, 10) && !CountsFit(11, 0, 10));
static_assert(!CountsFit(6, 5, 10) && !CountsFit(10, 1, 10));

void ScenePulseResetHandler(struct k_work *work)
{
	auto *delayable = k_work_delayable_from_work(work);
	if (!sUpdateRouter.HandleScenePulseReset(delayable)) {
		LOG_ERR("Scene pulse timer has no Matter provider");
	}
}

CHIP_ERROR AddMappedDevices()
{
	const size_t deviceCount = Plejd::DeviceMap::DeviceCount();
	const size_t sceneCount = Plejd::DeviceMap::SceneCount();
	LOG_INF("Preparing %u Plejd outputs and %u scenes",
		static_cast<unsigned int>(deviceCount),
		static_cast<unsigned int>(sceneCount));
	if (!CountsFit(deviceCount, sceneCount, Nrf::BridgeManager::kMaxBridgedDevices)) {
		LOG_ERR("Mapped Plejd endpoint count exceeds the bridge limit");
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

	uint8_t nextPairIndex = 0;
	uint16_t lastEndpointId = 2;
	for (size_t i = 0; i < deviceCount; ++i) {
		const auto *entry = Plejd::DeviceMap::DeviceAt(i);
		if (entry == nullptr ||
		    !entry->Validate(lastEndpointId,
				     sProviders[entry->address] != nullptr ||
				     sThermostatProviders[entry->address] != nullptr)) {
			LOG_ERR("Invalid Plejd output mapping at map index %u",
				static_cast<unsigned int>(i));
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		const bool dimmable = entry->dimmable != 0U;
		const bool tunableWhite = entry->tunable_white != 0U;
		const bool thermostat = entry->thermostat != 0U;

		char uniqueId[Nrf::MatterBridgedDevice::kUniqueIDSize]{};
		char nodeLabel[Nrf::MatterBridgedDevice::kNodeLabelSize]{};
		std::snprintf(uniqueId, sizeof(uniqueId), "plejd-%02X", entry->address);
		std::snprintf(nodeLabel, sizeof(nodeLabel), "%s", entry->name);
		LOG_INF("Adding Plejd endpoint %u for %s (address %u)",
			entry->endpoint_id, nodeLabel, entry->address);

		Nrf::MatterBridgedDevice *device = nullptr;
		Nrf::BridgedDeviceDataProvider *provider = nullptr;
		bool deviceReady = false;
		if (thermostat) {
			auto *thermostatDevice =
				chip::Platform::New<PlejdThermostatDevice>(
					uniqueId, nodeLabel,
					entry->min_heat_setpoint_centi,
					entry->max_heat_setpoint_centi);
			auto *thermostatProvider =
				chip::Platform::New<PlejdThermostatProvider>(
					entry->address,
					entry->min_heat_setpoint_centi,
					entry->max_heat_setpoint_centi);
			device = thermostatDevice;
			provider = thermostatProvider;
			deviceReady = thermostatDevice != nullptr &&
				      thermostatDevice->IsReady();
		} else {
			auto *lightDevice = chip::Platform::New<PlejdOnOffLight>(
				uniqueId, nodeLabel, dimmable, tunableWhite,
				entry->color_temp_min_mireds,
				entry->color_temp_max_mireds);
			auto *lightProvider = chip::Platform::New<PlejdOnOffProvider>(
				entry->address, dimmable, tunableWhite);
			device = lightDevice;
			provider = lightProvider;
			deviceReady = lightDevice != nullptr && lightDevice->IsReady();
		}
		if (device == nullptr || provider == nullptr || !deviceReady) {
			chip::Platform::Delete(device);
			chip::Platform::Delete(provider);
			return CHIP_ERROR_NO_MEMORY;
		}

		Nrf::MatterBridgedDevice *devices[] = { device };
		uint8_t pairIndexes[1]{ nextPairIndex };
		uint16_t endpointIds[1]{ entry->endpoint_id };
		CHIP_ERROR err = Nrf::BridgeManager::Instance().AddBridgedDevices(
			devices, provider, 1, pairIndexes, endpointIds);
		if (err != CHIP_NO_ERROR) {
			LOG_ERR("Could not add Matter endpoint for Plejd address %u: %" CHIP_ERROR_FORMAT,
				entry->address, err.Format());
			return err;
		}
		++nextPairIndex;
		lastEndpointId = entry->endpoint_id;

		auto *groupsHandler = chip::Platform::New<PlejdGroupsCommandHandler>(
			device->GetEndpointId());
		if (groupsHandler == nullptr) {
			return CHIP_ERROR_NO_MEMORY;
		}
		err = groupsHandler->Init();
		if (err != CHIP_NO_ERROR) {
			LOG_ERR("Could not register Groups handler for Plejd address %u: %" CHIP_ERROR_FORMAT,
				entry->address, err.Format());
			chip::Platform::Delete(groupsHandler);
			return err;
		}
		sGroupsCommandHandlers[entry->address] = groupsHandler;

		if (thermostat) {
			auto *thermostatHandler =
				chip::Platform::New<PlejdThermostatCommandHandler>(
					device->GetEndpointId(),
					static_cast<PlejdThermostatProvider *>(provider));
			if (thermostatHandler == nullptr) {
				return CHIP_ERROR_NO_MEMORY;
			}
			err = thermostatHandler->Init();
			if (err != CHIP_NO_ERROR) {
				LOG_ERR("Could not register Thermostat handler for Plejd address %u: %" CHIP_ERROR_FORMAT,
					entry->address, err.Format());
				chip::Platform::Delete(thermostatHandler);
				return err;
			}
			sThermostatCommandHandlers[entry->address] =
				thermostatHandler;
			sThermostatProviders[entry->address] =
				static_cast<PlejdThermostatProvider *>(provider);
			sThermostatProviders[entry->address]->SetReachable(false);
			LOG_INF("Added thermostat Matter endpoint for %s (Plejd address %u)",
				nodeLabel, entry->address);
		} else {
			if (dimmable) {
				emberAfLevelControlClusterServerInitCallback(
					device->GetEndpointId());
			}
			if (tunableWhite) {
				emberAfColorControlClusterServerInitCallback(
					device->GetEndpointId());
			}
			sProviders[entry->address] =
				static_cast<PlejdOnOffProvider *>(provider);
			sProviders[entry->address]->SetReachable(false);
			LOG_INF("Added %s Matter light endpoint for %s (Plejd address %u)",
				tunableWhite ? "tunable-white" :
				dimmable ? "dimmable" : "on/off",
				nodeLabel, entry->address);
		}
	}

	for (size_t i = 0; i < sceneCount; ++i) {
		const auto *scene = Plejd::DeviceMap::SceneAt(i);
		if (scene == nullptr ||
		    !scene->Validate(lastEndpointId, sSceneProviders[scene->index] != nullptr)) {
			LOG_ERR("Invalid or duplicate Plejd scene mapping at index %u",
				static_cast<unsigned int>(i));
			return CHIP_ERROR_INVALID_ARGUMENT;
		}

		char uniqueId[Nrf::MatterBridgedDevice::kUniqueIDSize]{};
		char nodeLabel[Nrf::MatterBridgedDevice::kNodeLabelSize]{};
		std::snprintf(uniqueId, sizeof(uniqueId), "%.31s", scene->id);
		std::snprintf(nodeLabel, sizeof(nodeLabel), "%s", scene->name);
		LOG_INF("Adding Plejd scene endpoint %u for %s (scene %u)",
			scene->endpoint_id, nodeLabel, scene->index);

		auto *sceneDevice = chip::Platform::New<PlejdSceneDevice>(
			uniqueId, nodeLabel);
		auto *sceneProvider =
			chip::Platform::New<PlejdSceneProvider>(scene->index,
						       ScenePulseResetHandler);
		if (sceneDevice == nullptr || sceneProvider == nullptr ||
		    !sceneDevice->IsReady()) {
			chip::Platform::Delete(sceneDevice);
			chip::Platform::Delete(sceneProvider);
			return CHIP_ERROR_NO_MEMORY;
		}

		Nrf::MatterBridgedDevice *devices[] = { sceneDevice };
		uint8_t pairIndexes[1]{ nextPairIndex };
		uint16_t endpointIds[1]{ scene->endpoint_id };
		CHIP_ERROR err = Nrf::BridgeManager::Instance().AddBridgedDevices(
			devices, sceneProvider, 1, pairIndexes, endpointIds);
		if (err != CHIP_NO_ERROR) {
			LOG_ERR("Could not add Matter endpoint for Plejd scene %u: %" CHIP_ERROR_FORMAT,
				scene->index, err.Format());
			return err;
		}
		++nextPairIndex;
		lastEndpointId = scene->endpoint_id;

		sSceneProviders[scene->index] = sceneProvider;
		sSceneProviders[scene->index]->SetReachable(false);
		LOG_INF("Added Matter scene endpoint for %s (Plejd scene %u)",
			nodeLabel, scene->index);
	}

	return CHIP_NO_ERROR;
}

int StartPlejdDiscoveryWhenReady()
{
	if (!sPlejdDiscoveryInitialized || sPlejdDiscoveryStarted) {
		return 0;
	}

	const bool commissioned =
		chip::Server::GetInstance().GetFabricTable().FabricCount() != 0;
	if (!commissioned && !sMatterBleAdvertisingStarted) {
		return 0;
	}

	LOG_INF("Starting Plejd discovery");
	const int err = Plejd::Discovery::Instance().Start();
	if (err != 0) {
		LOG_ERR("Plejd discovery could not start after Matter BLE advertising: %d", err);
		return err;
	}

	sPlejdDiscoveryStarted = true;
	LOG_INF("Plejd discovery started after Matter BLE advertising");
	return 0;
}

void HandleMatterEvent(const chip::DeviceLayer::ChipDeviceEvent *event)
{
	if (event->Type == chip::DeviceLayer::DeviceEventType::kCHIPoBLEAdvertisingChange &&
	    event->CHIPoBLEAdvertisingChange.Result == chip::DeviceLayer::kActivity_Started) {
		sMatterBleAdvertisingStarted = true;
		(void)StartPlejdDiscoveryWhenReady();
	}
}

void MatterEventHandler(const chip::DeviceLayer::ChipDeviceEvent *event, intptr_t arg)
{
	Nrf::Matter::DefaultEventHandler(event, arg);
	HandleMatterEvent(event);
}

CHIP_ERROR PostServerInit()
{
	CHIP_ERROR err = Nrf::BridgeManager::Instance().Init(AddMappedDevices);
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Matter bridge initialization failed: %" CHIP_ERROR_FORMAT, err.Format());
		return err;
	}

	int plejdErr = plejd_monitor_init(*sCrypto, *sAuth);
	if (plejdErr != 0) {
		LOG_ERR("Plejd monitor initialization failed: %d", plejdErr);
		return CHIP_ERROR_INTERNAL;
	}

	plejdErr = Plejd::Discovery::Instance().Init(plejd_monitor_connected,
						    plejd_monitor_disconnected);
	if (plejdErr != 0) {
		LOG_ERR("Plejd discovery initialization failed: %d", plejdErr);
		return CHIP_ERROR_INTERNAL;
	}

	sPlejdDiscoveryInitialized = true;
	if (StartPlejdDiscoveryWhenReady() != 0) {
		return CHIP_ERROR_INTERNAL;
	}

	return CHIP_NO_ERROR;
}

} // namespace

int plejd_matter_start(Plejd::Crypto &crypto, Plejd::Auth &auth)
{
	sCrypto = &crypto;
	sAuth = &auth;
	CHIP_ERROR err = Nrf::Matter::PrepareServer(
		Nrf::Matter::InitData{ .mEventHandler = MatterEventHandler,
				       .mPostServerInitClbk = PostServerInit });
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Matter server preparation failed: %" CHIP_ERROR_FORMAT, err.Format());
		return -EIO;
	}

	err = sIdentifyCluster.Init();
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Matter Identify cluster initialization failed: %" CHIP_ERROR_FORMAT,
			err.Format());
		return -EIO;
	}

	err = Nrf::Matter::StartServer();
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Matter server start failed: %" CHIP_ERROR_FORMAT, err.Format());
		return -EIO;
	}

	while (true) {
		Nrf::DispatchNextTask();
	}
}

void plejd_matter_heartbeat(void)
{
	CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
		[](intptr_t) { Plejd::Watchdog::Instance().MatterAlive(); }, 0);
	if (err != CHIP_NO_ERROR) {
		LOG_WRN("Matter heartbeat scheduling failed: %" CHIP_ERROR_FORMAT, err.Format());
	}
}

void plejd_matter_update_output(uint8_t address, bool on,
					   uint8_t level, bool update_level)
{
	(void)sUpdateRouter.ScheduleUpdate(OutputUpdate{ address, on, level, update_level,
					   false, false });
}

void plejd_matter_update_color_temperature(uint8_t address,
						      uint16_t mireds)
{
	(void)sUpdateRouter.ScheduleUpdate(OutputUpdate{ address, false, 0, false, false,
					   false, true, mireds });
}

void plejd_matter_update_thermostat(
	uint8_t address, int16_t local_temperature_centi,
	bool local_temperature_known, int16_t heating_setpoint_centi,
	uint8_t mode, bool heating_known, bool heating)
{
	OutputUpdate update{};
	update.address = address;
	update.updateThermostat = true;
	update.localTemperatureCenti = local_temperature_centi;
	update.localTemperatureKnown = local_temperature_known;
	update.heatingSetpointCenti = heating_setpoint_centi;
	update.thermostatMode = mode;
	update.heatingKnown = heating_known;
	update.heating = heating;
	(void)sUpdateRouter.ScheduleUpdate(update);
}

void plejd_matter_update_scene(uint8_t scene_index, bool active)
{
	OutputUpdate update{};
	update.updateScene = true;
	update.sceneIndex = scene_index;
	update.sceneActive = active;
	(void)sUpdateRouter.ScheduleUpdate(update);
}

void plejd_matter_set_reachable(bool reachable)
{
	(void)sUpdateRouter.ScheduleUpdate(OutputUpdate{ 0, false, 0, false, true,
					   reachable });
}
