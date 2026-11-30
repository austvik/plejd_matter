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
#include "watchdog.h"
#include "matter_bridged_device.h"

LOG_MODULE_REGISTER(app, CONFIG_CHIP_APP_LOG_LEVEL);

extern void emberAfLevelControlClusterServerInitCallback(chip::EndpointId endpoint);
extern void emberAfColorControlClusterServerInitCallback(chip::EndpointId endpoint);

namespace {

using chip::ClusterId;
using chip::AttributeId;
using namespace chip::app::Clusters;

// Dynamic descriptor arrays must fit the generated Matter attribute I/O buffer.
DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(descriptorAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(Descriptor::Attributes::DeviceTypeList::Id, ARRAY,
			  ATTRIBUTE_LARGEST, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Descriptor::Attributes::ServerList::Id, ARRAY,
				  ATTRIBUTE_LARGEST, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Descriptor::Attributes::ClientList::Id, ARRAY,
				  ATTRIBUTE_LARGEST, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Descriptor::Attributes::PartsList::Id, ARRAY,
				  ATTRIBUTE_LARGEST, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Descriptor::Attributes::FeatureMap::Id, BITMAP32, 4, 0),
	DECLARE_DYNAMIC_ATTRIBUTE_LIST_END();
BRIDGED_DEVICE_BASIC_INFORMATION_CLUSTER_ATTRIBUTES(bridgedDeviceBasicAttrs);

DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(onOffAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(OnOff::Attributes::OnOff::Id, BOOLEAN, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(OnOff::Attributes::GlobalSceneControl::Id, BOOLEAN, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(OnOff::Attributes::FeatureMap::Id, BITMAP32, 4, 0),
	DECLARE_DYNAMIC_ATTRIBUTE_LIST_END();

DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(levelControlAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::CurrentLevel::Id, INT8U, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::RemainingTime::Id, INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::MinLevel::Id, INT8U, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::MaxLevel::Id, INT8U, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::Options::Id, BITMAP8, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::OnOffTransitionTime::Id, INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::OnLevel::Id, INT8U, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::OnTransitionTime::Id, INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::OffTransitionTime::Id, INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::DefaultMoveRate::Id, INT8U, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(LevelControl::Attributes::FeatureMap::Id, BITMAP32, 4, 0),
	DECLARE_DYNAMIC_ATTRIBUTE_LIST_END();

DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(colorControlAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::RemainingTime::Id, INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::ColorTemperatureMireds::Id,
				  INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::ColorMode::Id, ENUM8, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::Options::Id, BITMAP8, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::EnhancedColorMode::Id, ENUM8, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::ColorCapabilities::Id, BITMAP16, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::ColorTempPhysicalMinMireds::Id,
				  INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::ColorTempPhysicalMaxMireds::Id,
				  INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::CoupleColorTempToLevelMinMireds::Id,
				  INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::StartUpColorTemperatureMireds::Id,
				  INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::FeatureMap::Id, BITMAP32, 4, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(ColorControl::Attributes::ClusterRevision::Id, INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE_LIST_END();

DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(groupsAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(Groups::Attributes::NameSupport::Id, BITMAP8, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Groups::Attributes::FeatureMap::Id, BITMAP32, 4, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Groups::Attributes::ClusterRevision::Id, INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE_LIST_END();

DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(thermostatAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::LocalTemperature::Id, INT16S, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::OccupiedHeatingSetpoint::Id,
				  INT16S, 2, ZAP_ATTRIBUTE_MASK(WRITABLE)),
	DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::MinHeatSetpointLimit::Id,
				  INT16S, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::MaxHeatSetpointLimit::Id,
				  INT16S, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::ControlSequenceOfOperation::Id,
				  ENUM8, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::SystemMode::Id, ENUM8, 1,
				  ZAP_ATTRIBUTE_MASK(WRITABLE)),
	DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::ThermostatRunningState::Id,
				  BITMAP16, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::FeatureMap::Id, BITMAP32, 4, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(Thermostat::Attributes::ClusterRevision::Id, INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE_LIST_END();

DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(temperatureMeasurementAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(TemperatureMeasurement::Attributes::MeasuredValue::Id,
			  INT16S, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(TemperatureMeasurement::Attributes::MinMeasuredValue::Id,
				  INT16S, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(TemperatureMeasurement::Attributes::MaxMeasuredValue::Id,
				  INT16S, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(TemperatureMeasurement::Attributes::FeatureMap::Id,
				  BITMAP32, 4, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(TemperatureMeasurement::Attributes::ClusterRevision::Id,
				  INT16U, 2, 0),
	DECLARE_DYNAMIC_ATTRIBUTE_LIST_END();

constexpr chip::CommandId onOffIncomingCommands[] = {
	OnOff::Commands::Off::Id,
	OnOff::Commands::On::Id,
	OnOff::Commands::Toggle::Id,
	OnOff::Commands::OffWithEffect::Id,
	OnOff::Commands::OnWithRecallGlobalScene::Id,
	OnOff::Commands::OnWithTimedOff::Id,
	chip::kInvalidCommandId,
};

constexpr chip::CommandId sceneOnOffIncomingCommands[] = {
	OnOff::Commands::Off::Id,
	OnOff::Commands::On::Id,
	OnOff::Commands::Toggle::Id,
	chip::kInvalidCommandId,
};

constexpr chip::CommandId levelControlIncomingCommands[] = {
	LevelControl::Commands::MoveToLevel::Id,
	LevelControl::Commands::Move::Id,
	LevelControl::Commands::Step::Id,
	LevelControl::Commands::Stop::Id,
	LevelControl::Commands::MoveToLevelWithOnOff::Id,
	LevelControl::Commands::MoveWithOnOff::Id,
	LevelControl::Commands::StepWithOnOff::Id,
	LevelControl::Commands::StopWithOnOff::Id,
	chip::kInvalidCommandId,
};

constexpr chip::CommandId colorControlIncomingCommands[] = {
	ColorControl::Commands::MoveToColorTemperature::Id,
	ColorControl::Commands::StopMoveStep::Id,
	ColorControl::Commands::MoveColorTemperature::Id,
	ColorControl::Commands::StepColorTemperature::Id,
	chip::kInvalidCommandId,
};

constexpr chip::CommandId groupsIncomingCommands[] = {
	Groups::Commands::AddGroup::Id,
	Groups::Commands::ViewGroup::Id,
	Groups::Commands::GetGroupMembership::Id,
	Groups::Commands::RemoveGroup::Id,
	Groups::Commands::RemoveAllGroups::Id,
	Groups::Commands::AddGroupIfIdentifying::Id,
	chip::kInvalidCommandId,
};

constexpr chip::CommandId groupsGeneratedCommands[] = {
	Groups::Commands::AddGroupResponse::Id,
	Groups::Commands::RemoveGroupResponse::Id,
	Groups::Commands::ViewGroupResponse::Id,
	Groups::Commands::GetGroupMembershipResponse::Id,
	chip::kInvalidCommandId,
};

constexpr chip::CommandId thermostatIncomingCommands[] = {
	Thermostat::Commands::SetpointRaiseLower::Id,
	chip::kInvalidCommandId,
};

DECLARE_DYNAMIC_CLUSTER_LIST_BEGIN(bridgedLightClusters)
DECLARE_DYNAMIC_CLUSTER(OnOff::Id, onOffAttrs, ZAP_CLUSTER_MASK(SERVER),
			onOffIncomingCommands, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Descriptor::Id, descriptorAttrs, ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Groups::Id, groupsAttrs, ZAP_CLUSTER_MASK(SERVER),
				groupsIncomingCommands, groupsGeneratedCommands),
	DECLARE_DYNAMIC_CLUSTER(BridgedDeviceBasicInformation::Id, bridgedDeviceBasicAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER_LIST_END;

DECLARE_DYNAMIC_CLUSTER_LIST_BEGIN(bridgedDimmableLightClusters)
DECLARE_DYNAMIC_CLUSTER(OnOff::Id, onOffAttrs, ZAP_CLUSTER_MASK(SERVER),
			onOffIncomingCommands, nullptr),
	DECLARE_DYNAMIC_CLUSTER(LevelControl::Id, levelControlAttrs,
				ZAP_CLUSTER_MASK(SERVER), levelControlIncomingCommands,
				nullptr),
	DECLARE_DYNAMIC_CLUSTER(Descriptor::Id, descriptorAttrs, ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Groups::Id, groupsAttrs, ZAP_CLUSTER_MASK(SERVER),
				groupsIncomingCommands, groupsGeneratedCommands),
	DECLARE_DYNAMIC_CLUSTER(BridgedDeviceBasicInformation::Id, bridgedDeviceBasicAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER_LIST_END;

DECLARE_DYNAMIC_CLUSTER_LIST_BEGIN(bridgedTunableWhiteLightClusters)
DECLARE_DYNAMIC_CLUSTER(OnOff::Id, onOffAttrs, ZAP_CLUSTER_MASK(SERVER),
			onOffIncomingCommands, nullptr),
	DECLARE_DYNAMIC_CLUSTER(LevelControl::Id, levelControlAttrs,
				ZAP_CLUSTER_MASK(SERVER), levelControlIncomingCommands,
				nullptr),
	DECLARE_DYNAMIC_CLUSTER(ColorControl::Id, colorControlAttrs,
				ZAP_CLUSTER_MASK(SERVER), colorControlIncomingCommands,
				nullptr),
	DECLARE_DYNAMIC_CLUSTER(Descriptor::Id, descriptorAttrs, ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Groups::Id, groupsAttrs, ZAP_CLUSTER_MASK(SERVER),
				groupsIncomingCommands, groupsGeneratedCommands),
	DECLARE_DYNAMIC_CLUSTER(BridgedDeviceBasicInformation::Id, bridgedDeviceBasicAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER_LIST_END;

DECLARE_DYNAMIC_CLUSTER_LIST_BEGIN(bridgedSceneClusters)
DECLARE_DYNAMIC_CLUSTER(OnOff::Id, onOffAttrs, ZAP_CLUSTER_MASK(SERVER),
			sceneOnOffIncomingCommands, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Descriptor::Id, descriptorAttrs, ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(BridgedDeviceBasicInformation::Id, bridgedDeviceBasicAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER_LIST_END;

DECLARE_DYNAMIC_CLUSTER_LIST_BEGIN(bridgedThermostatClusters)
DECLARE_DYNAMIC_CLUSTER(Thermostat::Id, thermostatAttrs,
			ZAP_CLUSTER_MASK(SERVER), thermostatIncomingCommands,
			nullptr),
	DECLARE_DYNAMIC_CLUSTER(TemperatureMeasurement::Id,
				temperatureMeasurementAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Descriptor::Id, descriptorAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Groups::Id, groupsAttrs, ZAP_CLUSTER_MASK(SERVER),
				groupsIncomingCommands, groupsGeneratedCommands),
	DECLARE_DYNAMIC_CLUSTER(BridgedDeviceBasicInformation::Id,
				bridgedDeviceBasicAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER_LIST_END;

DECLARE_DYNAMIC_ENDPOINT(bridgedLightEndpoint, bridgedLightClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedDimmableLightEndpoint, bridgedDimmableLightClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedTunableWhiteLightEndpoint,
			 bridgedTunableWhiteLightClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedSceneEndpoint, bridgedSceneClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedThermostatEndpoint, bridgedThermostatClusters);

constexpr uint8_t kBridgedOnOffEndpointVersion = 3;
constexpr chip::DeviceTypeId kOnOffLightDeviceType =
	static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::OnOffLight);
constexpr chip::DeviceTypeId kDimmableLightDeviceType = 0x0101;
constexpr chip::DeviceTypeId kColorTemperatureLightDeviceType = 0x010c;
constexpr chip::DeviceTypeId kThermostatDeviceType = 0x0301;
constexpr chip::EndpointId kAggregatorEndpointId = 1;
constexpr size_t kAddressCount = 256;

constexpr EmberAfDeviceType kBridgedOnOffDeviceTypes[] = {
	{ kOnOffLightDeviceType, kBridgedOnOffEndpointVersion },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

constexpr EmberAfDeviceType kBridgedDimmableLightDeviceTypes[] = {
	{ kDimmableLightDeviceType, kBridgedOnOffEndpointVersion },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

constexpr EmberAfDeviceType kBridgedColorTemperatureLightDeviceTypes[] = {
	{ kColorTemperatureLightDeviceType, 1 },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

constexpr EmberAfDeviceType kBridgedThermostatDeviceTypes[] = {
	{ kThermostatDeviceType, 4 },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

constexpr EmberAfDeviceType kBridgedSceneDeviceTypes[] = {
	{ kOnOffLightDeviceType, kBridgedOnOffEndpointVersion },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

constexpr size_t kLightDataVersionSize = MATTER_ARRAY_SIZE(bridgedLightClusters);
constexpr size_t kDimmableLightDataVersionSize =
	MATTER_ARRAY_SIZE(bridgedDimmableLightClusters);
constexpr size_t kTunableWhiteLightDataVersionSize =
	MATTER_ARRAY_SIZE(bridgedTunableWhiteLightClusters);
constexpr size_t kThermostatDataVersionSize =
	MATTER_ARRAY_SIZE(bridgedThermostatClusters);
constexpr size_t kSceneDataVersionSize = MATTER_ARRAY_SIZE(bridgedSceneClusters);
constexpr size_t kSceneIndexCount = 256;
constexpr uint32_t kScenePulseDurationMs = 1000;

void ScenePulseResetHandler(struct k_work *work);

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

class PlejdOnOffLight final : public Nrf::MatterBridgedDevice {
public:
	PlejdOnOffLight(const char *uniqueId, const char *nodeLabel, bool dimmable,
			bool tunableWhite, uint16_t colorTempMinMireds,
			uint16_t colorTempMaxMireds)
		: MatterBridgedDevice(uniqueId, nodeLabel,
				      tunableWhite ? "Plejd Tunable White Light" :
				      dimmable ? "Plejd Dimmable Light" :
						 "Plejd On/Off Light"),
		  mDimmable(dimmable),
		  mTunableWhite(tunableWhite),
		  mColorTempMinMireds(colorTempMinMireds),
		  mColorTempMaxMireds(colorTempMaxMireds),
		  mColorTemperatureMireds((colorTempMinMireds + colorTempMaxMireds) / 2U)
	{
		mDataVersionSize = mTunableWhite ? kTunableWhiteLightDataVersionSize :
				  mDimmable ? kDimmableLightDataVersionSize :
					      kLightDataVersionSize;
		mEp = mTunableWhite ? &bridgedTunableWhiteLightEndpoint :
		      mDimmable ? &bridgedDimmableLightEndpoint :
				  &bridgedLightEndpoint;
		mDeviceTypeList = mTunableWhite ? kBridgedColorTemperatureLightDeviceTypes :
				  mDimmable ? kBridgedDimmableLightDeviceTypes :
					      kBridgedOnOffDeviceTypes;
		mDeviceTypeListSize = mTunableWhite ?
					      MATTER_ARRAY_SIZE(kBridgedColorTemperatureLightDeviceTypes) :
				      mDimmable ?
					      MATTER_ARRAY_SIZE(kBridgedDimmableLightDeviceTypes) :
					      MATTER_ARRAY_SIZE(kBridgedOnOffDeviceTypes);
		mDataVersion = static_cast<chip::DataVersion *>(
			chip::Platform::MemoryAlloc(sizeof(chip::DataVersion) * mDataVersionSize));
		if (mDataVersion != nullptr) {
			std::memset(mDataVersion, 0, sizeof(chip::DataVersion) * mDataVersionSize);
		}
	}

	bool IsReady() const { return mDataVersion != nullptr; }

	uint16_t GetDeviceType() const override
	{
		return mTunableWhite ? kColorTemperatureLightDeviceType :
		       mDimmable ? kDimmableLightDeviceType :
				   Nrf::MatterBridgedDevice::DeviceType::OnOffLight;
	}

	CHIP_ERROR HandleRead(ClusterId clusterId, AttributeId attributeId, uint8_t *buffer,
			      uint16_t maxReadLength) override
	{
		if (clusterId == Groups::Id) {
			switch (attributeId) {
			case Groups::Attributes::NameSupport::Id: {
				const uint8_t nameSupport = 0;
				return CopyAttribute(&nameSupport, sizeof(nameSupport), buffer,
						     maxReadLength);
			}
			case Groups::Attributes::FeatureMap::Id: {
				const uint32_t featureMap = 0;
				return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
						     maxReadLength);
			}
			case Groups::Attributes::ClusterRevision::Id: {
				const uint16_t revision = 4;
				return CopyAttribute(&revision, sizeof(revision), buffer,
						     maxReadLength);
			}
			default:
				return CHIP_ERROR_INVALID_ARGUMENT;
			}
		}
		if (clusterId == LevelControl::Id && mDimmable) {
			return HandleReadLevelControl(attributeId, buffer, maxReadLength);
		}
		if (clusterId == ColorControl::Id && mTunableWhite) {
			return HandleReadColorControl(attributeId, buffer, maxReadLength);
		}
		if (clusterId == OnOff::Id) {
			switch (attributeId) {
			case OnOff::Attributes::OnOff::Id:
				return CopyAttribute(&mOnOff, sizeof(mOnOff), buffer,
						     maxReadLength);
			case OnOff::Attributes::GlobalSceneControl::Id: {
				const bool globalSceneControl = false;
				return CopyAttribute(&globalSceneControl,
						     sizeof(globalSceneControl), buffer,
						     maxReadLength);
			}
			case OnOff::Attributes::FeatureMap::Id: {
				const uint32_t featureMap = 0;
				return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
						     maxReadLength);
			}
			case OnOff::Attributes::ClusterRevision::Id: {
				const uint16_t revision = 6;
				return CopyAttribute(&revision, sizeof(revision), buffer,
						     maxReadLength);
			}
			default:
				return CHIP_ERROR_INVALID_ARGUMENT;
			}
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

	CHIP_ERROR HandleWrite(ClusterId clusterId, AttributeId attributeId, uint8_t *buffer,
			       size_t size) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id &&
		    attributeId == BridgedDeviceBasicInformation::Attributes::NodeLabel::Id) {
			return HandleWriteDeviceBasicInformation(clusterId, attributeId, buffer, size);
		}
		if (buffer == nullptr) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		if (clusterId == OnOff::Id &&
		    attributeId == OnOff::Attributes::OnOff::Id &&
		    size == sizeof(bool)) {
			mOnOff = *buffer != 0U;
			return CHIP_NO_ERROR;
		}
		if (mDimmable && clusterId == LevelControl::Id &&
		    attributeId == LevelControl::Attributes::CurrentLevel::Id &&
		    size == sizeof(uint8_t)) {
			mCurrentLevel = *buffer;
			return CHIP_NO_ERROR;
		}
		if (mTunableWhite && clusterId == ColorControl::Id) {
			switch (attributeId) {
			case ColorControl::Attributes::ColorTemperatureMireds::Id:
				if (size == sizeof(mColorTemperatureMireds)) {
					std::memcpy(&mColorTemperatureMireds, buffer,
						    size);
					return CHIP_NO_ERROR;
				}
				break;
			case ColorControl::Attributes::ColorMode::Id:
				if (size == sizeof(mColorMode)) {
					std::memcpy(&mColorMode, buffer, size);
					return CHIP_NO_ERROR;
				}
				break;
			case ColorControl::Attributes::EnhancedColorMode::Id:
				if (size == sizeof(mEnhancedColorMode)) {
					std::memcpy(&mEnhancedColorMode, buffer,
						    size);
					return CHIP_NO_ERROR;
				}
				break;
			case ColorControl::Attributes::RemainingTime::Id:
				if (size == sizeof(mColorRemainingTime)) {
					std::memcpy(&mColorRemainingTime, buffer,
						    size);
					return CHIP_NO_ERROR;
				}
				break;
			case ColorControl::Attributes::StartUpColorTemperatureMireds::Id:
				if (size == sizeof(mStartupColorTemperatureMireds)) {
					std::memcpy(&mStartupColorTemperatureMireds,
						    buffer, size);
					return CHIP_NO_ERROR;
				}
				break;
			}
		}
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	CHIP_ERROR HandleAttributeChange(ClusterId clusterId, AttributeId attributeId, void *data,
					 size_t dataSize) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id) {
			return HandleWriteDeviceBasicInformation(clusterId, attributeId, data, dataSize);
		}
		if (clusterId == chip::app::Clusters::Identify::Id) {
			return HandleWriteIdentify(attributeId, data, dataSize);
		}
		if (clusterId == OnOff::Id && attributeId == OnOff::Attributes::OnOff::Id &&
		    data != nullptr && dataSize == sizeof(mOnOff)) {
			mOnOff = *static_cast<bool *>(data);
			return CHIP_NO_ERROR;
		}
		if (mDimmable && clusterId == LevelControl::Id &&
		    attributeId == LevelControl::Attributes::CurrentLevel::Id &&
		    data != nullptr && dataSize == sizeof(mCurrentLevel)) {
			mCurrentLevel = *static_cast<uint8_t *>(data);
			return CHIP_NO_ERROR;
		}
		if (mTunableWhite && clusterId == ColorControl::Id &&
		    attributeId == ColorControl::Attributes::ColorTemperatureMireds::Id &&
		    data != nullptr && dataSize == sizeof(mColorTemperatureMireds)) {
			std::memcpy(&mColorTemperatureMireds, data, dataSize);
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

private:
	CHIP_ERROR HandleReadLevelControl(AttributeId attributeId, uint8_t *buffer,
					  uint16_t maxReadLength)
	{
		switch (attributeId) {
		case LevelControl::Attributes::CurrentLevel::Id:
			return CopyAttribute(&mCurrentLevel, sizeof(mCurrentLevel), buffer,
					     maxReadLength);
		case LevelControl::Attributes::RemainingTime::Id: {
			const uint16_t remainingTime = 0;
			return CopyAttribute(&remainingTime, sizeof(remainingTime), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::MinLevel::Id: {
			const uint8_t minLevel = 1;
			return CopyAttribute(&minLevel, sizeof(minLevel), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::MaxLevel::Id: {
			const uint8_t maxLevel = 254;
			return CopyAttribute(&maxLevel, sizeof(maxLevel), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::Options::Id: {
			const uint8_t options = 0;
			return CopyAttribute(&options, sizeof(options), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::OnOffTransitionTime::Id: {
			const uint16_t transitionTime = 0;
			return CopyAttribute(&transitionTime, sizeof(transitionTime), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::OnLevel::Id: {
			const uint8_t onLevel = 254;
			return CopyAttribute(&onLevel, sizeof(onLevel), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::OnTransitionTime::Id:
		case LevelControl::Attributes::OffTransitionTime::Id: {
			const uint16_t transitionTime = 0;
			return CopyAttribute(&transitionTime, sizeof(transitionTime), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::DefaultMoveRate::Id: {
			const uint8_t defaultMoveRate = 50;
			return CopyAttribute(&defaultMoveRate, sizeof(defaultMoveRate), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::FeatureMap::Id: {
			const uint32_t featureMap = 3;
			return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::ClusterRevision::Id: {
			const uint16_t revision = 6;
			return CopyAttribute(&revision, sizeof(revision), buffer,
					     maxReadLength);
		}
		default:
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
	}

	CHIP_ERROR HandleReadColorControl(AttributeId attributeId, uint8_t *buffer,
					  uint16_t maxReadLength)
	{
		switch (attributeId) {
		case ColorControl::Attributes::RemainingTime::Id:
			return CopyAttribute(&mColorRemainingTime,
					     sizeof(mColorRemainingTime), buffer,
					     maxReadLength);
		case ColorControl::Attributes::ColorTemperatureMireds::Id:
			return CopyAttribute(&mColorTemperatureMireds,
					     sizeof(mColorTemperatureMireds), buffer,
					     maxReadLength);
		case ColorControl::Attributes::ColorMode::Id:
			return CopyAttribute(&mColorMode, sizeof(mColorMode), buffer,
					     maxReadLength);
		case ColorControl::Attributes::Options::Id: {
			const uint8_t options = 0;
			return CopyAttribute(&options, sizeof(options), buffer,
					     maxReadLength);
		}
		case ColorControl::Attributes::EnhancedColorMode::Id:
			return CopyAttribute(&mEnhancedColorMode,
					     sizeof(mEnhancedColorMode), buffer,
					     maxReadLength);
		case ColorControl::Attributes::ColorCapabilities::Id: {
			const uint16_t capabilities = 0x0010;
			return CopyAttribute(&capabilities, sizeof(capabilities),
					     buffer, maxReadLength);
		}
		case ColorControl::Attributes::ColorTempPhysicalMinMireds::Id:
			return CopyAttribute(&mColorTempMinMireds,
					     sizeof(mColorTempMinMireds), buffer,
					     maxReadLength);
		case ColorControl::Attributes::ColorTempPhysicalMaxMireds::Id:
			return CopyAttribute(&mColorTempMaxMireds,
					     sizeof(mColorTempMaxMireds), buffer,
					     maxReadLength);
		case ColorControl::Attributes::CoupleColorTempToLevelMinMireds::Id: {
			const uint16_t minMireds = 0;
			return CopyAttribute(&minMireds, sizeof(minMireds), buffer,
					     maxReadLength);
		}
		case ColorControl::Attributes::StartUpColorTemperatureMireds::Id:
			return CopyAttribute(&mStartupColorTemperatureMireds,
					     sizeof(mStartupColorTemperatureMireds),
					     buffer, maxReadLength);
		case ColorControl::Attributes::FeatureMap::Id: {
			const uint32_t featureMap = 0x10;
			return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
					     maxReadLength);
		}
		case ColorControl::Attributes::ClusterRevision::Id: {
			const uint16_t revision = 7;
			return CopyAttribute(&revision, sizeof(revision), buffer,
					     maxReadLength);
		}
		default:
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
	}

	bool mDimmable;
	bool mTunableWhite;
	bool mOnOff{ false };
	uint8_t mCurrentLevel{ 254 };
	uint16_t mColorTempMinMireds;
	uint16_t mColorTempMaxMireds;
	uint16_t mColorTemperatureMireds;
	uint16_t mStartupColorTemperatureMireds{ UINT16_MAX };
	uint16_t mColorRemainingTime{ 0 };
	ColorControl::ColorModeEnum mColorMode{
		ColorControl::ColorModeEnum::kColorTemperatureMireds
	};
	ColorControl::EnhancedColorModeEnum mEnhancedColorMode{
		ColorControl::EnhancedColorModeEnum::kColorTemperatureMireds
	};
};

class PlejdSceneDevice final : public Nrf::MatterBridgedDevice {
public:
	PlejdSceneDevice(const char *uniqueId, const char *nodeLabel)
		: MatterBridgedDevice(uniqueId, nodeLabel, "Plejd Scene")
	{
		mDataVersionSize = kSceneDataVersionSize;
		mEp = &bridgedSceneEndpoint;
		mDeviceTypeList = kBridgedSceneDeviceTypes;
		mDeviceTypeListSize = MATTER_ARRAY_SIZE(kBridgedSceneDeviceTypes);
		mDataVersion = static_cast<chip::DataVersion *>(
			chip::Platform::MemoryAlloc(sizeof(chip::DataVersion) *
						    mDataVersionSize));
		if (mDataVersion != nullptr) {
			std::memset(mDataVersion, 0,
				    sizeof(chip::DataVersion) * mDataVersionSize);
		}
	}

	bool IsReady() const { return mDataVersion != nullptr; }

	uint16_t GetDeviceType() const override
	{
		return kOnOffLightDeviceType;
	}

	CHIP_ERROR HandleRead(ClusterId clusterId, AttributeId attributeId,
			      uint8_t *buffer, uint16_t maxReadLength) override
	{
		if (clusterId != OnOff::Id) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		switch (attributeId) {
		case OnOff::Attributes::OnOff::Id:
			return CopyAttribute(&mOnOff, sizeof(mOnOff), buffer,
					     maxReadLength);
		case OnOff::Attributes::GlobalSceneControl::Id: {
			const bool globalSceneControl = false;
			return CopyAttribute(&globalSceneControl,
					     sizeof(globalSceneControl), buffer,
					     maxReadLength);
		}
		case OnOff::Attributes::FeatureMap::Id: {
			const uint32_t featureMap = 0;
			return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
					     maxReadLength);
		}
		case OnOff::Attributes::ClusterRevision::Id: {
			const uint16_t revision = 6;
			return CopyAttribute(&revision, sizeof(revision), buffer,
					     maxReadLength);
		}
		default:
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
	}

	CHIP_ERROR HandleWrite(ClusterId clusterId, AttributeId attributeId,
			       uint8_t *buffer, size_t size) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id &&
		    attributeId ==
			    BridgedDeviceBasicInformation::Attributes::NodeLabel::Id) {
			return HandleWriteDeviceBasicInformation(clusterId,
								 attributeId, buffer,
								 size);
		}
		if (buffer != nullptr && clusterId == OnOff::Id &&
		    attributeId == OnOff::Attributes::OnOff::Id &&
		    size == sizeof(mOnOff)) {
			mOnOff = *buffer != 0U;
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	CHIP_ERROR HandleAttributeChange(ClusterId clusterId,
					 AttributeId attributeId, void *data,
					 size_t dataSize) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id) {
			return HandleWriteDeviceBasicInformation(clusterId,
								 attributeId, data,
								 dataSize);
		}
		if (clusterId == Identify::Id) {
			return HandleWriteIdentify(attributeId, data, dataSize);
		}
		if (clusterId == OnOff::Id &&
		    attributeId == OnOff::Attributes::OnOff::Id && data != nullptr &&
		    dataSize == sizeof(mOnOff)) {
			mOnOff = *static_cast<bool *>(data);
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

private:
	bool mOnOff{ false };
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
			const uint8_t plejdLevel = static_cast<uint8_t>(
				(static_cast<uint16_t>(matterLevel) * 255U) / 254U);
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
	static CHIP_ERROR MapMonitorError(int error)
	{
		switch (error) {
		case 0:
			return CHIP_NO_ERROR;
		case -ENOTCONN:
			return CHIP_ERROR_INCORRECT_STATE;
		case -ENOTSUP:
			return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
		case -ENOENT:
			return CHIP_ERROR_NOT_FOUND;
		case -ENOBUFS:
			return CHIP_ERROR_NO_MEMORY;
		default:
			return CHIP_ERROR_INTERNAL;
		}
	}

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
	static CHIP_ERROR MapMonitorError(int error)
	{
		switch (error) {
		case -ENOTCONN:
			return CHIP_ERROR_INCORRECT_STATE;
		case -ENOENT:
			return CHIP_ERROR_NOT_FOUND;
		case -ENOBUFS:
			return CHIP_ERROR_NO_MEMORY;
		default:
			return CHIP_ERROR_INTERNAL;
		}
	}

	uint8_t mSceneIndex;
	bool mOnOff{ false };
	bool mReachable{ true };
	struct k_work_delayable mPulseResetWork;
};

class PlejdThermostatDevice final : public Nrf::MatterBridgedDevice {
public:
	PlejdThermostatDevice(const char *uniqueId, const char *nodeLabel,
			      int16_t minSetpointCenti,
			      int16_t maxSetpointCenti)
		: MatterBridgedDevice(uniqueId, nodeLabel, "Plejd Thermostat"),
		  mMinSetpointCenti(minSetpointCenti),
		  mMaxSetpointCenti(maxSetpointCenti)
	{
		mDataVersionSize = kThermostatDataVersionSize;
		mEp = &bridgedThermostatEndpoint;
		mDeviceTypeList = kBridgedThermostatDeviceTypes;
		mDeviceTypeListSize = MATTER_ARRAY_SIZE(kBridgedThermostatDeviceTypes);
		mDataVersion = static_cast<chip::DataVersion *>(
			chip::Platform::MemoryAlloc(sizeof(chip::DataVersion) *
						    mDataVersionSize));
		if (mDataVersion != nullptr) {
			std::memset(mDataVersion, 0,
				    sizeof(chip::DataVersion) * mDataVersionSize);
		}
		mHeatingSetpointCenti = mMinSetpointCenti > 2000 ?
			mMinSetpointCenti :
			mMaxSetpointCenti < 2000 ? mMaxSetpointCenti : 2000;
	}

	bool IsReady() const { return mDataVersion != nullptr; }

	uint16_t GetDeviceType() const override
	{
		return kThermostatDeviceType;
	}

	CHIP_ERROR HandleRead(ClusterId clusterId, AttributeId attributeId,
			      uint8_t *buffer, uint16_t maxReadLength) override
	{
		if (clusterId == Groups::Id) {
			switch (attributeId) {
			case Groups::Attributes::NameSupport::Id: {
				const uint8_t nameSupport = 0;
				return CopyAttribute(&nameSupport, sizeof(nameSupport),
						     buffer, maxReadLength);
			}
			case Groups::Attributes::FeatureMap::Id: {
				const uint32_t featureMap = 0;
				return CopyAttribute(&featureMap, sizeof(featureMap),
						     buffer, maxReadLength);
			}
			case Groups::Attributes::ClusterRevision::Id: {
				const uint16_t revision = 4;
				return CopyAttribute(&revision, sizeof(revision),
						     buffer, maxReadLength);
			}
			default:
				return CHIP_ERROR_INVALID_ARGUMENT;
			}
		}
		if (clusterId == Thermostat::Id) {
			switch (attributeId) {
			case Thermostat::Attributes::LocalTemperature::Id:
				return CopyAttribute(&mLocalTemperatureCenti,
						     sizeof(mLocalTemperatureCenti),
						     buffer, maxReadLength);
			case Thermostat::Attributes::OccupiedHeatingSetpoint::Id:
				return CopyAttribute(&mHeatingSetpointCenti,
						     sizeof(mHeatingSetpointCenti),
						     buffer, maxReadLength);
			case Thermostat::Attributes::MinHeatSetpointLimit::Id:
				return CopyAttribute(&mMinSetpointCenti,
						     sizeof(mMinSetpointCenti),
						     buffer, maxReadLength);
			case Thermostat::Attributes::MaxHeatSetpointLimit::Id:
				return CopyAttribute(&mMaxSetpointCenti,
						     sizeof(mMaxSetpointCenti),
						     buffer, maxReadLength);
			case Thermostat::Attributes::ControlSequenceOfOperation::Id: {
				const auto sequence =
					Thermostat::ControlSequenceOfOperationEnum::kHeatingOnly;
				return CopyAttribute(&sequence, sizeof(sequence), buffer,
						     maxReadLength);
			}
			case Thermostat::Attributes::SystemMode::Id:
				return CopyAttribute(&mSystemMode, sizeof(mSystemMode),
						     buffer, maxReadLength);
			case Thermostat::Attributes::ThermostatRunningState::Id:
				return CopyAttribute(&mRunningState,
						     sizeof(mRunningState), buffer,
						     maxReadLength);
			case Thermostat::Attributes::FeatureMap::Id: {
				const uint32_t featureMap = 0x01;
				return CopyAttribute(&featureMap, sizeof(featureMap),
						     buffer, maxReadLength);
			}
			case Thermostat::Attributes::ClusterRevision::Id: {
				const uint16_t revision = 9;
				return CopyAttribute(&revision, sizeof(revision),
						     buffer, maxReadLength);
			}
			default:
				return CHIP_ERROR_INVALID_ARGUMENT;
			}
		}
		if (clusterId == TemperatureMeasurement::Id) {
			switch (attributeId) {
			case TemperatureMeasurement::Attributes::MeasuredValue::Id:
				return CopyAttribute(&mLocalTemperatureCenti,
						     sizeof(mLocalTemperatureCenti),
						     buffer, maxReadLength);
			case TemperatureMeasurement::Attributes::MinMeasuredValue::Id: {
				const int16_t minimum = -27315;
				return CopyAttribute(&minimum, sizeof(minimum), buffer,
						     maxReadLength);
			}
			case TemperatureMeasurement::Attributes::MaxMeasuredValue::Id: {
				const int16_t maximum = 32766;
				return CopyAttribute(&maximum, sizeof(maximum), buffer,
						     maxReadLength);
			}
			case TemperatureMeasurement::Attributes::FeatureMap::Id: {
				const uint32_t featureMap = 0;
				return CopyAttribute(&featureMap, sizeof(featureMap),
						     buffer, maxReadLength);
			}
			case TemperatureMeasurement::Attributes::ClusterRevision::Id: {
				const uint16_t revision = 4;
				return CopyAttribute(&revision, sizeof(revision), buffer,
						     maxReadLength);
			}
			default:
				return CHIP_ERROR_INVALID_ARGUMENT;
			}
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

	CHIP_ERROR HandleWrite(ClusterId clusterId, AttributeId attributeId,
			       uint8_t *buffer, size_t size) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id &&
		    attributeId == BridgedDeviceBasicInformation::Attributes::NodeLabel::Id) {
			return HandleWriteDeviceBasicInformation(clusterId, attributeId,
								 buffer, size);
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::OccupiedHeatingSetpoint::Id &&
		    buffer != nullptr && size == sizeof(mHeatingSetpointCenti)) {
			int16_t setpointCenti;
			std::memcpy(&setpointCenti, buffer, sizeof(setpointCenti));
			if (setpointCenti < mMinSetpointCenti ||
			    setpointCenti > mMaxSetpointCenti) {
				return CHIP_ERROR_INVALID_ARGUMENT;
			}
			return CHIP_NO_ERROR;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::SystemMode::Id &&
		    buffer != nullptr && size == sizeof(mSystemMode)) {
			const auto mode =
				static_cast<Thermostat::SystemModeEnum>(*buffer);
			if (mode != Thermostat::SystemModeEnum::kOff &&
			    mode != Thermostat::SystemModeEnum::kHeat) {
				return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
			}
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	CHIP_ERROR HandleAttributeChange(ClusterId clusterId, AttributeId attributeId,
					 void *data, size_t dataSize) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id) {
			return HandleWriteDeviceBasicInformation(clusterId, attributeId,
								 data, dataSize);
		}
		if (clusterId == chip::app::Clusters::Identify::Id) {
			return HandleWriteIdentify(attributeId, data, dataSize);
		}
		if (data == nullptr) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::LocalTemperature::Id &&
		    dataSize == sizeof(mLocalTemperatureCenti)) {
			std::memcpy(&mLocalTemperatureCenti, data, dataSize);
			return CHIP_NO_ERROR;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::OccupiedHeatingSetpoint::Id &&
		    dataSize == sizeof(mHeatingSetpointCenti)) {
			std::memcpy(&mHeatingSetpointCenti, data, dataSize);
			return CHIP_NO_ERROR;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::SystemMode::Id &&
		    dataSize == sizeof(mSystemMode)) {
			std::memcpy(&mSystemMode, data, dataSize);
			return CHIP_NO_ERROR;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::ThermostatRunningState::Id &&
		    dataSize == sizeof(mRunningState)) {
			std::memcpy(&mRunningState, data, dataSize);
			return CHIP_NO_ERROR;
		}
		if (clusterId == TemperatureMeasurement::Id &&
		    attributeId == TemperatureMeasurement::Attributes::MeasuredValue::Id &&
		    dataSize == sizeof(mLocalTemperatureCenti)) {
			std::memcpy(&mLocalTemperatureCenti, data, dataSize);
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

private:
	int16_t mMinSetpointCenti;
	int16_t mMaxSetpointCenti;
	int16_t mLocalTemperatureCenti{ INT16_MIN };
	int16_t mHeatingSetpointCenti{ 2000 };
	Thermostat::SystemModeEnum mSystemMode{
		Thermostat::SystemModeEnum::kHeat
	};
	chip::BitMask<Thermostat::RelayStateBitmap> mRunningState{};
};

class PlejdThermostatProvider final : public Nrf::BridgedDeviceDataProvider {
public:
	PlejdThermostatProvider(uint8_t address, int16_t minSetpointCenti,
				int16_t maxSetpointCenti)
		: BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate),
		  mAddress(address), mMinSetpointCenti(minSetpointCenti),
		  mMaxSetpointCenti(maxSetpointCenti),
		  mHeatingSetpointCenti(minSetpointCenti > 2000 ?
						minSetpointCenti :
						maxSetpointCenti < 2000 ?
						maxSetpointCenti : 2000)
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
			const auto mode =
				static_cast<Thermostat::SystemModeEnum>(*buffer);
			if (mode == Thermostat::SystemModeEnum::kOff) {
				return SetPlejdMode(0);
			}
			if (mode == Thermostat::SystemModeEnum::kHeat) {
				return SetPlejdMode(7);
			}
			return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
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

		const auto systemMode = plejdMode == 0U ?
			Thermostat::SystemModeEnum::kOff :
			Thermostat::SystemModeEnum::kHeat;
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
		int32_t setpoint = static_cast<int32_t>(mHeatingSetpointCenti) +
				   static_cast<int32_t>(amount) * 10;
		if (setpoint < mMinSetpointCenti) {
			setpoint = mMinSetpointCenti;
		}
		if (setpoint > mMaxSetpointCenti) {
			setpoint = mMaxSetpointCenti;
		}
		return SetHeatingSetpoint(static_cast<int16_t>(setpoint)) ==
			       CHIP_NO_ERROR ?
			chip::Protocols::InteractionModel::Status::Success :
			chip::Protocols::InteractionModel::Status::Failure;
	}

private:
	CHIP_ERROR SetHeatingSetpoint(int16_t setpointCenti)
	{
		if (setpointCenti < mMinSetpointCenti ||
		    setpointCenti > mMaxSetpointCenti) {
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
		const auto systemMode = mode == 0U ?
			Thermostat::SystemModeEnum::kOff :
			Thermostat::SystemModeEnum::kHeat;
		if (mSystemMode != systemMode) {
			mSystemMode = systemMode;
			NotifyUpdateState(Thermostat::Id,
					  Thermostat::Attributes::SystemMode::Id,
					  &mSystemMode, sizeof(mSystemMode));
		}
		return CHIP_NO_ERROR;
	}

	static CHIP_ERROR MapMonitorError(int error)
	{
		switch (error) {
		case 0:
			return CHIP_NO_ERROR;
		case -ENOTCONN:
			return CHIP_ERROR_INCORRECT_STATE;
		case -ENOTSUP:
			return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
		case -ENOENT:
			return CHIP_ERROR_NOT_FOUND;
		case -ENOBUFS:
			return CHIP_ERROR_NO_MEMORY;
		case -EINVAL:
			return CHIP_ERROR_INVALID_ARGUMENT;
		default:
			return CHIP_ERROR_INTERNAL;
		}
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
	if (deviceCount == 0 ||
	    deviceCount > Nrf::BridgeManager::kMaxBridgedDevices ||
	    sceneCount >
		    Nrf::BridgeManager::kMaxBridgedDevices - deviceCount) {
		LOG_ERR("Mapped Plejd endpoint count exceeds the bridge limit");
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

	uint8_t nextPairIndex = 0;
	uint16_t lastEndpointId = 2;
	for (size_t i = 0; i < deviceCount; ++i) {
		const auto *entry = plejd_device_map_at(i);
		if (entry == nullptr || entry->address == 0U || entry->name == nullptr ||
		    entry->name[0] == '\0' ||
		    entry->endpoint_id <= lastEndpointId ||
		    sProviders[entry->address] != nullptr ||
		    sThermostatProviders[entry->address] != nullptr) {
			LOG_ERR("Invalid or duplicate Plejd output address at map index %u",
				static_cast<unsigned int>(i));
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		const bool dimmable = entry->dimmable != 0U;
		const bool tunableWhite = entry->tunable_white != 0U;
		const bool thermostat = entry->thermostat != 0U;
		if (thermostat &&
		    (dimmable || tunableWhite ||
		     entry->min_heat_setpoint_centi >=
			     entry->max_heat_setpoint_centi)) {
			LOG_ERR("Invalid or ambiguous Plejd thermostat mapping for address %u",
				entry->address);
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		if (tunableWhite &&
		    (!dimmable || entry->color_temp_min_mireds == 0U ||
		     entry->color_temp_min_mireds >= entry->color_temp_max_mireds)) {
			LOG_ERR("Invalid Plejd color temperature range for address %u",
				entry->address);
			return CHIP_ERROR_INVALID_ARGUMENT;
		}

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
		if (scene == nullptr || scene->id == nullptr ||
		    scene->id[0] == '\0' || scene->name == nullptr ||
		    scene->name[0] == '\0' ||
		    scene->endpoint_id <= lastEndpointId ||
		    sSceneProviders[scene->index] != nullptr) {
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
