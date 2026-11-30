#pragma once

#include "plejd_provider_common.h"

namespace PlejdMatter {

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
			memcpy(&setpointCenti, buffer, sizeof(setpointCenti));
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

} // namespace PlejdMatter
