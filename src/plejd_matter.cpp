#include "matter_bridge.h"

#include <cerrno>
#include <cstdio>
#include <cstring>

#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <app-common/zap-generated/ids/Clusters.h>
#include <app/server/Server.h>
#include <app/CommandHandlerInterface.h>
#include <app/CommandHandlerInterfaceRegistry.h>
#include <app/clusters/color-control-server/color-control-server.h>
#include <app/clusters/identify-server/CodegenIntegration.h>
#include <app/clusters/level-control/level-control.h>
#include <app/util/attribute-storage.h>
#include <protocols/interaction_model/StatusCode.h>
#include <platform/PlatformManager.h>

#include "app/matter_init.h"
#include "app/task_executor.h"
#include "bridge_manager.h"
#include "clusters/identify.h"
#include "device_map.h"
#include "discovery.h"
#include "monitor.h"
#include "plejd_bridge.h"
#include "watchdog.h"
#include "matter_bridged_device.h"
#include "plejd_light_device.h"
#include "plejd_matter_endpoints.h"
#include "plejd_scene_device.h"
#include "plejd_thermostat_device.h"

LOG_MODULE_REGISTER(app, CONFIG_CHIP_APP_LOG_LEVEL);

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
constexpr uint32_t kScenePulseDurationMs = 1000;

void ScenePulseResetHandler(struct k_work *work);

CHIP_ERROR MapMonitorError(int error)
{
	switch (plejd_bridge_map_monitor_error(error)) {
	case PLEJD_BRIDGE_OK:
		return CHIP_NO_ERROR;
	case PLEJD_BRIDGE_ERR_INCORRECT_STATE:
		return CHIP_ERROR_INCORRECT_STATE;
	case PLEJD_BRIDGE_ERR_UNSUPPORTED:
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	case PLEJD_BRIDGE_ERR_NOT_FOUND:
		return CHIP_ERROR_NOT_FOUND;
	case PLEJD_BRIDGE_ERR_NO_MEMORY:
		return CHIP_ERROR_NO_MEMORY;
	case PLEJD_BRIDGE_ERR_INVALID_ARGUMENT:
		return CHIP_ERROR_INVALID_ARGUMENT;
	default:
		return CHIP_ERROR_INTERNAL;
	}
}

class PlejdGroupsCommandHandler final : public chip::app::CommandHandlerInterface {
public:
	explicit PlejdGroupsCommandHandler(chip::EndpointId endpointId)
		: CommandHandlerInterface(chip::MakeOptional(endpointId), Groups::Id)
	{
	}

	CHIP_ERROR Init()
	{
		return chip::app::CommandHandlerInterfaceRegistry::Instance()
			.RegisterCommandHandler(this);
	}

	void InvokeCommand(HandlerContext &ctx) override
	{
		using Status = chip::Protocols::InteractionModel::Status;

		HandleCommand<Groups::Commands::AddGroup::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &request) {
				Groups::Commands::AddGroupResponse::Type response;
				response.status = chip::to_underlying(Status::ResourceExhausted);
				response.groupID = request.groupID;
				commandContext.mCommandHandler.AddResponse(
					commandContext.mRequestPath, response);
			});
		HandleCommand<Groups::Commands::ViewGroup::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &request) {
				Groups::Commands::ViewGroupResponse::Type response;
				response.status = chip::to_underlying(Status::NotFound);
				response.groupID = request.groupID;
				commandContext.mCommandHandler.AddResponse(
					commandContext.mRequestPath, response);
			});
		HandleCommand<Groups::Commands::GetGroupMembership::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &) {
				Groups::Commands::GetGroupMembershipResponse::Type response;
				response.capacity.SetNonNull(0);
				response.groupList = chip::app::DataModel::List<const chip::GroupId>();
				commandContext.mCommandHandler.AddResponse(
					commandContext.mRequestPath, response);
			});
		HandleCommand<Groups::Commands::RemoveGroup::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &request) {
				Groups::Commands::RemoveGroupResponse::Type response;
				response.status = chip::to_underlying(Status::NotFound);
				response.groupID = request.groupID;
				commandContext.mCommandHandler.AddResponse(
					commandContext.mRequestPath, response);
			});
		HandleCommand<Groups::Commands::RemoveAllGroups::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &) {
				commandContext.mCommandHandler.AddStatus(
					commandContext.mRequestPath, Status::Success);
			});
		HandleCommand<Groups::Commands::AddGroupIfIdentifying::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &) {
				auto *identify = FindIdentifyClusterOnEndpoint(
					commandContext.mRequestPath.mEndpointId);
				if (identify != nullptr && identify->GetIdentifyTime() > 0) {
					commandContext.mCommandHandler.AddStatus(
						commandContext.mRequestPath,
						Status::ResourceExhausted);
				}
			});
	}
};

class PlejdOnOffProvider final : public Nrf::BridgedDeviceDataProvider {
public:
	PlejdOnOffProvider(uint8_t address, bool dimmable, bool tunableWhite)
		: BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate),
		  mAddress(address), mDimmable(dimmable),
		  mTunableWhite(tunableWhite)
	{
	}

	void Init() override {}

	void NotifyUpdateState(ClusterId clusterId, AttributeId attributeId, void *data,
			       size_t dataSize) override
	{
		mUpdateAttributeCallback(*this, clusterId, attributeId, data, dataSize);
	}

	CHIP_ERROR UpdateState(ClusterId clusterId, AttributeId attributeId, uint8_t *buffer) override
	{
		if (buffer == nullptr) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		if (clusterId == OnOff::Id &&
		    attributeId == OnOff::Attributes::OnOff::Id) {
			const bool on = *buffer != 0U;
			LOG_INF("Matter->Plejd OnOff request: address=%u on=%u",
				mAddress, on);
			const int error = plejd_monitor_write_output(
				mAddress, on, false, 0);
			if (error == 0) {
				mOnOff = on;
			}
			return MapMonitorError(error);
		}
		if (clusterId == LevelControl::Id &&
		    attributeId == LevelControl::Attributes::CurrentLevel::Id) {
			if (!mDimmable) {
				return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
			}
			const uint8_t matterLevel = *buffer;
			const uint8_t plejdLevel = plejd_bridge_matter_level_to_plejd(matterLevel);
			LOG_INF("Matter->Plejd Level request: address=%u on=%u matter=%u plejd=%u",
				mAddress, mOnOff, matterLevel, plejdLevel);
			return MapMonitorError(plejd_monitor_write_output(
				mAddress, mOnOff, true, plejdLevel));
		}
		if (clusterId == ColorControl::Id &&
		    attributeId == ColorControl::Attributes::ColorTemperatureMireds::Id) {
			if (!mTunableWhite) {
				return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
			}
			uint16_t mireds;
			std::memcpy(&mireds, buffer, sizeof(mireds));
			LOG_INF("Matter->Plejd ColorTemperature request: address=%u mireds=%u",
				mAddress, mireds);
			return MapMonitorError(
				plejd_monitor_write_color_temperature(mAddress, mireds));
		}
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	void SetState(bool on, bool updateLevel, uint8_t level)
	{
		if (mOnOff != on) {
			mOnOff = on;
			NotifyUpdateState(OnOff::Id, OnOff::Attributes::OnOff::Id,
					  &mOnOff, sizeof(mOnOff));
		}
		if (mDimmable && updateLevel && mLevel != level) {
			mLevel = level;
			NotifyUpdateState(LevelControl::Id,
					  LevelControl::Attributes::CurrentLevel::Id,
					  &mLevel, sizeof(mLevel));
		}
	}

	void SetReachable(bool reachable)
	{
		if (mReachable == reachable) {
			return;
		}
		mReachable = reachable;
		NotifyUpdateState(BridgedDeviceBasicInformation::Id,
				  BridgedDeviceBasicInformation::Attributes::Reachable::Id,
				  &mReachable, sizeof(mReachable));
	}

	void SetColorTemperature(uint16_t mireds)
	{
		if (!mTunableWhite) {
			return;
		}
		mColorTemperatureMireds = mireds;
		NotifyUpdateState(
			ColorControl::Id,
			ColorControl::Attributes::ColorTemperatureMireds::Id,
			&mColorTemperatureMireds, sizeof(mColorTemperatureMireds));
	}

private:
	uint8_t mAddress;
	bool mDimmable;
	bool mTunableWhite;
	bool mOnOff{ false };
	uint8_t mLevel{ 254 };
	uint16_t mColorTemperatureMireds{ 250 };
	bool mReachable{ true };
};

class PlejdSceneProvider final : public Nrf::BridgedDeviceDataProvider {
public:
	explicit PlejdSceneProvider(uint8_t sceneIndex)
		: BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate),
		  mSceneIndex(sceneIndex)
	{
		k_work_init_delayable(&mPulseResetWork, ScenePulseResetHandler);
	}

	void Init() override {}

	void NotifyUpdateState(ClusterId clusterId, AttributeId attributeId,
			       void *data, size_t dataSize) override
	{
		mUpdateAttributeCallback(*this, clusterId, attributeId, data,
					 dataSize);
	}

	CHIP_ERROR UpdateState(ClusterId clusterId, AttributeId attributeId,
			       uint8_t *buffer) override
	{
		if (buffer == nullptr || clusterId != OnOff::Id ||
		    attributeId != OnOff::Attributes::OnOff::Id) {
			return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
		}

		const bool active = *buffer != 0U;
		if (active) {
			LOG_INF("Matter->Plejd scene request: index=%u", mSceneIndex);
			const int error =
				plejd_monitor_activate_scene(mSceneIndex);
			if (error != 0) {
				return MapMonitorError(error);
			}
		}
		SetState(active);
		return CHIP_NO_ERROR;
	}

	void SetState(bool active)
	{
		if (mOnOff != active) {
			mOnOff = active;
			NotifyUpdateState(OnOff::Id, OnOff::Attributes::OnOff::Id,
					  &mOnOff, sizeof(mOnOff));
		}
		if (active) {
			(void)k_work_reschedule(&mPulseResetWork,
						K_MSEC(kScenePulseDurationMs));
		} else {
			(void)k_work_cancel_delayable(&mPulseResetWork);
		}
	}

	void SetReachable(bool reachable)
	{
		if (mReachable == reachable) {
			return;
		}
		mReachable = reachable;
		NotifyUpdateState(
			BridgedDeviceBasicInformation::Id,
			BridgedDeviceBasicInformation::Attributes::Reachable::Id,
			&mReachable, sizeof(mReachable));
	}

	bool OwnsPulseResetWork(const struct k_work_delayable *work) const
	{
		return &mPulseResetWork == work;
	}

	void HandlePulseReset()
	{
		plejd_matter_update_scene(mSceneIndex, false);
	}

private:
	uint8_t mSceneIndex;
	bool mOnOff{ false };
	bool mReachable{ true };
	struct k_work_delayable mPulseResetWork;
};

class PlejdThermostatProvider final : public Nrf::BridgedDeviceDataProvider {
public:
	PlejdThermostatProvider(uint8_t address, int16_t minSetpointCenti,
				int16_t maxSetpointCenti)
		: BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate),
		  mAddress(address), mMinSetpointCenti(minSetpointCenti),
		  mMaxSetpointCenti(maxSetpointCenti),
		  mHeatingSetpointCenti(plejd_bridge_initial_setpoint(
			  minSetpointCenti, maxSetpointCenti))
	{
	}

	void Init() override {}

	void NotifyUpdateState(ClusterId clusterId, AttributeId attributeId,
			       void *data, size_t dataSize) override
	{
		mUpdateAttributeCallback(*this, clusterId, attributeId, data, dataSize);
	}

	CHIP_ERROR UpdateState(ClusterId clusterId, AttributeId attributeId,
			       uint8_t *buffer) override
	{
		if (buffer == nullptr) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::OccupiedHeatingSetpoint::Id) {
			int16_t setpointCenti;
			std::memcpy(&setpointCenti, buffer, sizeof(setpointCenti));
			return SetHeatingSetpoint(setpointCenti);
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::SystemMode::Id) {
			const int plejdMode = plejd_bridge_matter_mode_to_plejd(*buffer);
			if (plejdMode < 0) {
				return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
			}
			return SetPlejdMode(static_cast<uint8_t>(plejdMode));
		}
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	void SetState(int16_t localTemperatureCenti, bool localTemperatureKnown,
		      int16_t heatingSetpointCenti, uint8_t plejdMode,
		      bool heatingKnown, bool heating)
	{
		const int16_t reportedTemperature = localTemperatureKnown ?
			localTemperatureCenti : INT16_MIN;
		if (mLocalTemperatureCenti != reportedTemperature) {
			mLocalTemperatureCenti = reportedTemperature;
			NotifyUpdateState(Thermostat::Id,
					  Thermostat::Attributes::LocalTemperature::Id,
					  &mLocalTemperatureCenti,
					  sizeof(mLocalTemperatureCenti));
			NotifyUpdateState(
				TemperatureMeasurement::Id,
				TemperatureMeasurement::Attributes::MeasuredValue::Id,
				&mLocalTemperatureCenti, sizeof(mLocalTemperatureCenti));
		}
		if (mHeatingSetpointCenti != heatingSetpointCenti) {
			mHeatingSetpointCenti = heatingSetpointCenti;
			NotifyUpdateState(
				Thermostat::Id,
				Thermostat::Attributes::OccupiedHeatingSetpoint::Id,
				&mHeatingSetpointCenti, sizeof(mHeatingSetpointCenti));
		}

		const auto systemMode = static_cast<Thermostat::SystemModeEnum>(
			plejd_bridge_plejd_mode_to_matter(plejdMode));
		if (mSystemMode != systemMode) {
			mSystemMode = systemMode;
			NotifyUpdateState(Thermostat::Id,
					  Thermostat::Attributes::SystemMode::Id,
					  &mSystemMode, sizeof(mSystemMode));
		}
		if (heatingKnown) {
			chip::BitMask<Thermostat::RelayStateBitmap> runningState;
			if (heating) {
				runningState.Set(Thermostat::RelayStateBitmap::kHeat);
			}
			if (mRunningState.Raw() != runningState.Raw()) {
				mRunningState = runningState;
				NotifyUpdateState(
					Thermostat::Id,
					Thermostat::Attributes::ThermostatRunningState::Id,
					&mRunningState, sizeof(mRunningState));
			}
		}
	}

	void SetReachable(bool reachable)
	{
		if (mReachable == reachable) {
			return;
		}
		mReachable = reachable;
		NotifyUpdateState(
			BridgedDeviceBasicInformation::Id,
			BridgedDeviceBasicInformation::Attributes::Reachable::Id,
			&mReachable, sizeof(mReachable));
	}

	chip::Protocols::InteractionModel::Status AdjustSetpoint(int8_t amount)
	{
		const int16_t setpoint = plejd_bridge_adjust_setpoint(
			mHeatingSetpointCenti, amount, mMinSetpointCenti,
			mMaxSetpointCenti);
		return SetHeatingSetpoint(setpoint) ==
			       CHIP_NO_ERROR ?
			chip::Protocols::InteractionModel::Status::Success :
			chip::Protocols::InteractionModel::Status::Failure;
	}

private:
	CHIP_ERROR SetHeatingSetpoint(int16_t setpointCenti)
	{
		if (!plejd_bridge_setpoint_in_range(setpointCenti, mMinSetpointCenti,
						    mMaxSetpointCenti)) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		const int error = plejd_monitor_write_thermostat_setpoint(
			mAddress, setpointCenti);
		if (error != 0) {
			return MapMonitorError(error);
		}
		if (mHeatingSetpointCenti != setpointCenti) {
			mHeatingSetpointCenti = setpointCenti;
			NotifyUpdateState(
				Thermostat::Id,
				Thermostat::Attributes::OccupiedHeatingSetpoint::Id,
				&mHeatingSetpointCenti, sizeof(mHeatingSetpointCenti));
		}
		return CHIP_NO_ERROR;
	}

	CHIP_ERROR SetPlejdMode(uint8_t mode)
	{
		const int error = plejd_monitor_write_thermostat_mode(mAddress, mode);
		if (error != 0) {
			return MapMonitorError(error);
		}
		const auto systemMode = static_cast<Thermostat::SystemModeEnum>(
			plejd_bridge_plejd_mode_to_matter(mode));
		if (mSystemMode != systemMode) {
			mSystemMode = systemMode;
			NotifyUpdateState(Thermostat::Id,
					  Thermostat::Attributes::SystemMode::Id,
					  &mSystemMode, sizeof(mSystemMode));
		}
		return CHIP_NO_ERROR;
	}

	uint8_t mAddress;
	int16_t mMinSetpointCenti;
	int16_t mMaxSetpointCenti;
	int16_t mLocalTemperatureCenti{ INT16_MIN };
	int16_t mHeatingSetpointCenti;
	Thermostat::SystemModeEnum mSystemMode{
		Thermostat::SystemModeEnum::kHeat
	};
	chip::BitMask<Thermostat::RelayStateBitmap> mRunningState{};
	bool mReachable{ true };
};

class PlejdThermostatCommandHandler final :
	public chip::app::CommandHandlerInterface {
public:
	PlejdThermostatCommandHandler(chip::EndpointId endpointId,
				      PlejdThermostatProvider *provider)
		: CommandHandlerInterface(chip::MakeOptional(endpointId),
					  Thermostat::Id),
		  mProvider(provider)
	{
	}

	CHIP_ERROR Init()
	{
		return chip::app::CommandHandlerInterfaceRegistry::Instance()
			.RegisterCommandHandler(this);
	}

	void InvokeCommand(HandlerContext &ctx) override
	{
		HandleCommand<Thermostat::Commands::SetpointRaiseLower::DecodableType>(
			ctx, [this](HandlerContext &commandContext,
				    const auto &request) {
				auto status =
					request.mode == Thermostat::SetpointRaiseLowerModeEnum::kHeat ?
					mProvider->AdjustSetpoint(request.amount) :
					chip::Protocols::InteractionModel::Status::UnsupportedCommand;
				commandContext.mCommandHandler.AddStatus(
					commandContext.mRequestPath, status);
			});
	}

private:
	PlejdThermostatProvider *mProvider;
};

PlejdOnOffProvider *sProviders[kAddressCount]{};
PlejdThermostatProvider *sThermostatProviders[kAddressCount]{};
PlejdSceneProvider *sSceneProviders[kSceneIndexCount]{};
PlejdGroupsCommandHandler *sGroupsCommandHandlers[kAddressCount]{};
PlejdThermostatCommandHandler *sThermostatCommandHandlers[kAddressCount]{};
Nrf::Matter::IdentifyCluster sIdentifyCluster(kAggregatorEndpointId, true);
bool sPlejdDiscoveryInitialized = false;
bool sMatterBleAdvertisingStarted = false;
bool sPlejdDiscoveryStarted = false;

void ScenePulseResetHandler(struct k_work *work)
{
	auto *delayable = k_work_delayable_from_work(work);
	for (auto *provider : sSceneProviders) {
		if (provider != nullptr &&
		    provider->OwnsPulseResetWork(delayable)) {
			provider->HandlePulseReset();
			return;
		}
	}
	LOG_ERR("Scene pulse timer has no Matter provider");
}

struct OutputUpdate {
	uint8_t address;
	bool on;
	uint8_t level;
	bool updateLevel;
	bool updateReachability;
	bool reachable;
	bool updateColorTemperature;
	uint16_t colorTemperatureMireds;
	bool updateThermostat;
	int16_t localTemperatureCenti;
	bool localTemperatureKnown;
	int16_t heatingSetpointCenti;
	uint8_t thermostatMode;
	bool heatingKnown;
	bool heating;
	bool updateScene;
	uint8_t sceneIndex;
	bool sceneActive;
};

void ApplyUpdate(intptr_t context)
{
	auto *update = reinterpret_cast<OutputUpdate *>(context);
	if (update->updateReachability) {
		for (auto *provider : sProviders) {
			if (provider != nullptr) {
				provider->SetReachable(update->reachable);
			}
		}
		for (auto *provider : sThermostatProviders) {
			if (provider != nullptr) {
				provider->SetReachable(update->reachable);
			}
		}
		for (auto *provider : sSceneProviders) {
			if (provider != nullptr) {
				provider->SetReachable(update->reachable);
			}
		}
	} else if (update->updateScene) {
		if (sSceneProviders[update->sceneIndex] != nullptr) {
			sSceneProviders[update->sceneIndex]->SetState(
				update->sceneActive);
		}
	} else if (update->updateThermostat &&
		   sThermostatProviders[update->address] != nullptr) {
		sThermostatProviders[update->address]->SetState(
			update->localTemperatureCenti, update->localTemperatureKnown,
			update->heatingSetpointCenti, update->thermostatMode,
			update->heatingKnown, update->heating);
	} else if (sProviders[update->address] != nullptr) {
		sProviders[update->address]->SetState(update->on,
						      update->updateLevel,
						      update->level);
		if (update->updateColorTemperature) {
			sProviders[update->address]->SetColorTemperature(
				update->colorTemperatureMireds);
		}
	}

	chip::Platform::Delete(update);
}

int ScheduleUpdate(const OutputUpdate &update)
{
	auto *context = chip::Platform::New<OutputUpdate>(update);
	if (context == nullptr) {
		LOG_ERR("Matter state update allocation failed");
		return -ENOMEM;
	}

	CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
		ApplyUpdate, reinterpret_cast<intptr_t>(context));
	if (err != CHIP_NO_ERROR) {
		chip::Platform::Delete(context);
		LOG_ERR("Matter state update scheduling failed: %" CHIP_ERROR_FORMAT, err.Format());
		return -EIO;
	}
	return 0;
}

CHIP_ERROR AddMappedDevices()
{
	const size_t deviceCount = plejd_device_map_count();
	const size_t sceneCount = plejd_scene_map_count();
	LOG_INF("Preparing %u Plejd outputs and %u scenes",
		static_cast<unsigned int>(deviceCount),
		static_cast<unsigned int>(sceneCount));
	if (!plejd_bridge_counts_fit(deviceCount, sceneCount,
				     Nrf::BridgeManager::kMaxBridgedDevices)) {
		LOG_ERR("Mapped Plejd endpoint count exceeds the bridge limit");
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

	uint8_t nextPairIndex = 0;
	uint16_t lastEndpointId = 2;
	for (size_t i = 0; i < deviceCount; ++i) {
		const auto *entry = plejd_device_map_at(i);
		if (plejd_bridge_validate_device(
			    entry, lastEndpointId,
			    entry != nullptr &&
				    (sProviders[entry->address] != nullptr ||
				     sThermostatProviders[entry->address] != nullptr)) !=
		    PLEJD_BRIDGE_OK) {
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
		const auto *scene = plejd_scene_map_at(i);
		if (plejd_bridge_validate_scene(
			    scene, lastEndpointId,
			    scene != nullptr &&
				    sSceneProviders[scene->index] != nullptr) !=
		    PLEJD_BRIDGE_OK) {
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
			chip::Platform::New<PlejdSceneProvider>(scene->index);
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
	const int err = plejd_discovery_start();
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

	int plejdErr = plejd_monitor_init();
	if (plejdErr != 0) {
		LOG_ERR("Plejd monitor initialization failed: %d", plejdErr);
		return CHIP_ERROR_INTERNAL;
	}

	plejdErr = plejd_discovery_init(plejd_monitor_connected, plejd_monitor_disconnected);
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

extern "C" int plejd_matter_start(void)
{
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

extern "C" void plejd_matter_heartbeat(void)
{
	CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
		[](intptr_t) { plejd_watchdog_matter_alive(); }, 0);
	if (err != CHIP_NO_ERROR) {
		LOG_WRN("Matter heartbeat scheduling failed: %" CHIP_ERROR_FORMAT, err.Format());
	}
}

extern "C" void plejd_matter_update_output(uint8_t address, bool on,
					   uint8_t level, bool update_level)
{
	(void)ScheduleUpdate(OutputUpdate{ address, on, level, update_level,
					   false, false });
}

extern "C" void plejd_matter_update_color_temperature(uint8_t address,
						      uint16_t mireds)
{
	(void)ScheduleUpdate(OutputUpdate{ address, false, 0, false, false,
					   false, true, mireds });
}

extern "C" void plejd_matter_update_thermostat(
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
	(void)ScheduleUpdate(update);
}

extern "C" void plejd_matter_update_scene(uint8_t scene_index, bool active)
{
	OutputUpdate update{};
	update.updateScene = true;
	update.sceneIndex = scene_index;
	update.sceneActive = active;
	(void)ScheduleUpdate(update);
}

extern "C" void plejd_matter_set_reachable(bool reachable)
{
	(void)ScheduleUpdate(OutputUpdate{ 0, false, 0, false, true,
					   reachable });
}
