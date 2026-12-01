#include "plejd_matter_endpoints.h"

#include <app/util/attribute-storage.h>
#include <protocols/interaction_model/StatusCode.h>

namespace PlejdMatter {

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

DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(occupancyAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(OccupancySensing::Attributes::Occupancy::Id, BITMAP8,
			  1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(
		OccupancySensing::Attributes::OccupancySensorType::Id, ENUM8, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(
		OccupancySensing::Attributes::OccupancySensorTypeBitmap::Id,
		BITMAP8, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(OccupancySensing::Attributes::FeatureMap::Id,
				  BITMAP32, 4, 0),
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

DECLARE_DYNAMIC_CLUSTER_LIST_BEGIN(bridgedOccupancyClusters)
DECLARE_DYNAMIC_CLUSTER(OccupancySensing::Id, occupancyAttrs,
			ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Descriptor::Id, descriptorAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(BridgedDeviceBasicInformation::Id,
				bridgedDeviceBasicAttrs, ZAP_CLUSTER_MASK(SERVER),
				nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER_LIST_END;

} // namespace

DECLARE_DYNAMIC_ENDPOINT(bridgedLightEndpoint, bridgedLightClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedDimmableLightEndpoint, bridgedDimmableLightClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedTunableWhiteLightEndpoint,
			 bridgedTunableWhiteLightClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedSceneEndpoint, bridgedSceneClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedThermostatEndpoint, bridgedThermostatClusters);
DECLARE_DYNAMIC_ENDPOINT(bridgedOccupancyEndpoint, bridgedOccupancyClusters);

const size_t kLightDataVersionSize = MATTER_ARRAY_SIZE(bridgedLightClusters);
const size_t kDimmableLightDataVersionSize =
	MATTER_ARRAY_SIZE(bridgedDimmableLightClusters);
const size_t kTunableWhiteLightDataVersionSize =
	MATTER_ARRAY_SIZE(bridgedTunableWhiteLightClusters);
const size_t kThermostatDataVersionSize =
	MATTER_ARRAY_SIZE(bridgedThermostatClusters);
const size_t kSceneDataVersionSize = MATTER_ARRAY_SIZE(bridgedSceneClusters);
const size_t kOccupancyDataVersionSize =
	MATTER_ARRAY_SIZE(bridgedOccupancyClusters);

} // namespace PlejdMatter
