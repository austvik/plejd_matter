#pragma once

#include <errno.h>
#include <stdint.h>
#include <string.h>

#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app-common/zap-generated/cluster-enums.h>
#include <lib/support/BitMask.h>
#include <lib/support/CHIPMem.h>

#include "matter_bridged_device.h"
#include "plejd_matter_endpoints.h"
#include "plejd_thermostat_setpoint.h"

namespace PlejdMatter {

using chip::AttributeId;
using chip::ClusterId;
using namespace chip::app::Clusters;

class PlejdThermostatDevice final : public Nrf::MatterBridgedDevice {
public:
	PlejdThermostatDevice(const char *uniqueId, const char *nodeLabel,
			      int16_t minSetpointCenti,
			      int16_t maxSetpointCenti)
		: MatterBridgedDevice(uniqueId, nodeLabel, "Plejd Thermostat"),
		  mSetpointRange(minSetpointCenti, maxSetpointCenti)
	{
		mDataVersionSize = kThermostatDataVersionSize;
		mEp = &bridgedThermostatEndpoint;
		mDeviceTypeList = kBridgedThermostatDeviceTypes;
		mDeviceTypeListSize = ArraySize(kBridgedThermostatDeviceTypes);
		mDataVersion = static_cast<chip::DataVersion *>(
			chip::Platform::MemoryCalloc(mDataVersionSize, sizeof(*mDataVersion)));
		mHeatingSetpointCenti = mSetpointRange.Initial();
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
			case Thermostat::Attributes::MinHeatSetpointLimit::Id: {
				const int16_t min = mSetpointRange.Min();
				return CopyAttribute(&min, sizeof(min), buffer, maxReadLength);
			}
			case Thermostat::Attributes::MaxHeatSetpointLimit::Id: {
				const int16_t max = mSetpointRange.Max();
				return CopyAttribute(&max, sizeof(max), buffer, maxReadLength);
			}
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
				const int16_t minimum = -27'315;
				return CopyAttribute(&minimum, sizeof(minimum), buffer,
						     maxReadLength);
			}
			case TemperatureMeasurement::Attributes::MaxMeasuredValue::Id: {
				const int16_t maximum = 32'766;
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
			memcpy(&setpointCenti, buffer, sizeof(setpointCenti));
			if (!mSetpointRange.InRange(setpointCenti)) {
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
			memcpy(&mLocalTemperatureCenti, data, dataSize);
			return CHIP_NO_ERROR;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::OccupiedHeatingSetpoint::Id &&
		    dataSize == sizeof(mHeatingSetpointCenti)) {
			memcpy(&mHeatingSetpointCenti, data, dataSize);
			return CHIP_NO_ERROR;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::SystemMode::Id &&
		    dataSize == sizeof(mSystemMode)) {
			memcpy(&mSystemMode, data, dataSize);
			return CHIP_NO_ERROR;
		}
		if (clusterId == Thermostat::Id &&
		    attributeId == Thermostat::Attributes::ThermostatRunningState::Id &&
		    dataSize == sizeof(mRunningState)) {
			memcpy(&mRunningState, data, dataSize);
			return CHIP_NO_ERROR;
		}
		if (clusterId == TemperatureMeasurement::Id &&
		    attributeId == TemperatureMeasurement::Attributes::MeasuredValue::Id &&
		    dataSize == sizeof(mLocalTemperatureCenti)) {
			memcpy(&mLocalTemperatureCenti, data, dataSize);
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

private:
	ThermostatSetpoint mSetpointRange;
	int16_t mLocalTemperatureCenti{ INT16_MIN };
	int16_t mHeatingSetpointCenti{ 2000 };
	Thermostat::SystemModeEnum mSystemMode{
		Thermostat::SystemModeEnum::kHeat
	};
	chip::BitMask<Thermostat::RelayStateBitmap> mRunningState{};
};

} // namespace PlejdMatter
