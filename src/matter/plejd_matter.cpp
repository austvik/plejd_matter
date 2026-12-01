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
#include "plejd/monitor.h"
#include "monitor.h"
#include "watchdog.h"
#include "matter_bridged_device.h"
#include "plejd_light_device.h"
#include "plejd_matter_endpoints.h"
#include "plejd_motion_device.h"
#include "plejd_scene_device.h"
#include "plejd_thermostat_device.h"

LOG_MODULE_REGISTER(app, CONFIG_CHIP_APP_LOG_LEVEL);

#include "plejd_groups_handler.h"
#include "plejd_matter_updates.h"
#include "plejd_matter_startup.h"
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
void MotionClearHandler(struct k_work *work);

PlejdOnOffProvider *sProviders[kAddressCount]{};
PlejdThermostatProvider *sThermostatProviders[kAddressCount]{};
PlejdSceneProvider *sSceneProviders[kSceneIndexCount]{};
PlejdMotionProvider *sMotionProviders[kAddressCount]{};
UpdateRouter sUpdateRouter(sProviders, sThermostatProviders, sSceneProviders,
			   sMotionProviders);
PlejdGroupsCommandHandler *sGroupsCommandHandlers[kAddressCount]{};
PlejdThermostatCommandHandler *sThermostatCommandHandlers[kAddressCount]{};
Nrf::Matter::IdentifyCluster sIdentifyCluster(kAggregatorEndpointId, true);
using MatterStartup = Startup<PlejdBridge::Monitor, PlejdBridge::Discovery>;
MatterStartup *sStartup;

constexpr bool CountsFit(size_t deviceCount, size_t sceneCount,
			 size_t motionCount, size_t maxEndpoints)
{
	return deviceCount != 0U && deviceCount <= maxEndpoints &&
	       sceneCount <= maxEndpoints - deviceCount &&
	       motionCount <= maxEndpoints - deviceCount - sceneCount;
}

static_assert(CountsFit(1, 0, 0, 10) && CountsFit(5, 3, 2, 10));
static_assert(!CountsFit(0, 0, 0, 10) && !CountsFit(11, 0, 0, 10));
static_assert(!CountsFit(5, 3, 3, 10) && !CountsFit(10, 0, 1, 10));

void ScenePulseResetHandler(struct k_work *work)
{
	auto *delayable = k_work_delayable_from_work(work);
	if (!sUpdateRouter.HandleScenePulseReset(delayable)) {
		LOG_ERR("Scene pulse timer has no Matter provider");
	}
}

void MotionClearHandler(struct k_work *work)
{
	auto *delayable = k_work_delayable_from_work(work);
	if (!sUpdateRouter.HandleMotionClear(delayable)) {
		LOG_ERR("Motion clear timer has no Matter provider");
	}
}

CHIP_ERROR AddMappedDevices()
{
	const size_t deviceCount = PlejdBridge::DeviceMap::DeviceCount();
	const size_t sceneCount = PlejdBridge::DeviceMap::SceneCount();
	const size_t motionCount = PlejdBridge::DeviceMap::MotionCount();
	LOG_INF("Preparing %u Plejd outputs, %u scenes and %u motion sensors",
		static_cast<unsigned int>(deviceCount),
		static_cast<unsigned int>(sceneCount),
		static_cast<unsigned int>(motionCount));
	if (!CountsFit(deviceCount, sceneCount, motionCount,
		       Nrf::BridgeManager::kMaxBridgedDevices)) {
		LOG_ERR("Mapped Plejd endpoint count exceeds the bridge limit");
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

	uint8_t nextPairIndex = 0;
	uint16_t lastEndpointId = 2;
	for (size_t i = 0; i < deviceCount; ++i) {
		const auto *entry = PlejdBridge::DeviceMap::DeviceAt(i);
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
					sStartup->GetMonitor(), entry->address,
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
				sStartup->GetMonitor(), entry->address, dimmable, tunableWhite);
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
		}
		LOG_INF("Added Matter endpoint %u (index=%u) for %s: %s, Plejd address %u",
			entry->endpoint_id, pairIndexes[0], nodeLabel,
			thermostat ? "thermostat" : tunableWhite ? "tunable-white light" :
			dimmable ? "dimmable light" : "on/off light", entry->address);
	}

	for (size_t i = 0; i < sceneCount; ++i) {
		const auto *scene = PlejdBridge::DeviceMap::SceneAt(i);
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
		auto *sceneDevice = chip::Platform::New<PlejdSceneDevice>(
			uniqueId, nodeLabel);
		auto *sceneProvider =
			chip::Platform::New<PlejdSceneProvider>(sStartup->GetMonitor(), scene->index,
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
		LOG_INF("Added Matter endpoint %u (index=%u) for %s: Plejd scene %u",
			scene->endpoint_id, pairIndexes[0], nodeLabel, scene->index);
	}

	for (size_t i = 0; i < motionCount; ++i) {
		const auto *motion = PlejdBridge::DeviceMap::MotionAt(i);
		if (motion == nullptr ||
		    !motion->Validate(lastEndpointId,
				      sMotionProviders[motion->address] != nullptr)) {
			LOG_ERR("Invalid or duplicate Plejd motion mapping at index %u",
				static_cast<unsigned int>(i));
			return CHIP_ERROR_INVALID_ARGUMENT;
		}

		char uniqueId[Nrf::MatterBridgedDevice::kUniqueIDSize]{};
		char nodeLabel[Nrf::MatterBridgedDevice::kNodeLabelSize]{};
		std::snprintf(uniqueId, sizeof(uniqueId), "plejd-motion-%02X-%02X",
			      motion->address, motion->input);
		std::snprintf(nodeLabel, sizeof(nodeLabel), "%s", motion->name);

		auto *motionDevice =
			chip::Platform::New<PlejdMotionDevice>(uniqueId, nodeLabel);
		auto *motionProvider =
			chip::Platform::New<PlejdMotionProvider>(
				motion->address, MotionClearHandler);
		if (motionDevice == nullptr || motionProvider == nullptr ||
		    !motionDevice->IsReady()) {
			chip::Platform::Delete(motionDevice);
			chip::Platform::Delete(motionProvider);
			return CHIP_ERROR_NO_MEMORY;
		}

		Nrf::MatterBridgedDevice *devices[] = { motionDevice };
		uint8_t pairIndexes[1]{ nextPairIndex };
		uint16_t endpointIds[1]{ motion->endpoint_id };
		CHIP_ERROR err = Nrf::BridgeManager::Instance().AddBridgedDevices(
			devices, motionProvider, 1, pairIndexes, endpointIds);
		if (err != CHIP_NO_ERROR) {
			LOG_ERR("Could not add Matter motion endpoint for Plejd address %u: %"
				CHIP_ERROR_FORMAT,
				motion->address, err.Format());
			return err;
		}
		++nextPairIndex;
		lastEndpointId = motion->endpoint_id;
		sMotionProviders[motion->address] = motionProvider;
		motionProvider->SetReachable(false);
		LOG_INF("Added Matter endpoint %u (index=%u) for %s: Plejd motion input "
			"%u address %u",
			motion->endpoint_id, pairIndexes[0], nodeLabel, motion->input,
			motion->address);
	}

	return CHIP_NO_ERROR;
}

CHIP_ERROR InitMatterBridge()
{
	return Nrf::BridgeManager::Instance().Init(AddMappedDevices);
}

bool IsCommissioned()
{
	return chip::Server::GetInstance().GetFabricTable().FabricCount() != 0;
}

void MatterEventHandler(const chip::DeviceLayer::ChipDeviceEvent *event, intptr_t arg)
{
	Nrf::Matter::DefaultEventHandler(event, arg);
	if (event->Type == chip::DeviceLayer::DeviceEventType::kCHIPoBLEAdvertisingChange &&
	    event->CHIPoBLEAdvertisingChange.Result == chip::DeviceLayer::kActivity_Started) {
		sStartup->AdvertisingStarted();
	}
}

CHIP_ERROR PostServerInit()
{
	return sStartup->Init();
}

} // namespace

int plejd_matter_start(PlejdBridge::Monitor &monitor, PlejdBridge::Discovery &discovery)
{
	if (sStartup != nullptr) {
		return -EALREADY;
	}
	static MatterStartup startup(monitor, discovery, InitMatterBridge, IsCommissioned);
	sStartup = &startup;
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

void plejd_matter_heartbeat(PlejdBridge::Watchdog &watchdog)
{
	CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
		[](intptr_t context) { reinterpret_cast<PlejdBridge::Watchdog *>(context)->MatterAlive(); },
		reinterpret_cast<intptr_t>(&watchdog));
	if (err != CHIP_NO_ERROR) {
		LOG_WRN("Matter heartbeat scheduling failed: %" CHIP_ERROR_FORMAT, err.Format());
	}
}

void plejd_matter_update_output(uint8_t address, bool on,
					   uint8_t level, bool update_level)
{
	(void)sUpdateRouter.ScheduleUpdate(LightUpdate{
		address, LightState{ on, level, update_level }, std::nullopt });
}

void plejd_matter_update_color_temperature(uint8_t address,
						      uint16_t mireds)
{
	(void)sUpdateRouter.ScheduleUpdate(LightUpdate{ address, std::nullopt, mireds });
}

void plejd_matter_update_thermostat(
	uint8_t address, int16_t local_temperature_centi,
	bool local_temperature_known, int16_t heating_setpoint_centi,
	uint8_t mode, bool heating_known, bool heating)
{
	(void)sUpdateRouter.ScheduleUpdate(ThermostatUpdate{
		address, local_temperature_centi, local_temperature_known,
		heating_setpoint_centi, mode, heating_known, heating });
}

void plejd_matter_update_scene(uint8_t scene_index, bool active)
{
	(void)sUpdateRouter.ScheduleUpdate(SceneUpdate{ scene_index, active });
}

void plejd_matter_update_motion(uint8_t address, bool occupied)
{
	(void)sUpdateRouter.ScheduleUpdate(MotionUpdate{ address, occupied });
}

void plejd_matter_set_reachable(bool reachable)
{
	(void)sUpdateRouter.ScheduleUpdate(ReachabilityUpdate{ reachable });
}
