#pragma once

#include "plejd_provider_common.h"
#include "plejd_thermostat_setpoint.h"

namespace PlejdMatter {

class PlejdThermostatProvider final : public Nrf::BridgedDeviceDataProvider {
public:
	PlejdThermostatProvider(PlejdBridge::CommandSink &commands, uint8_t address, int16_t minSetpointCenti,
				int16_t maxSetpointCenti)
		: BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate),
		  mCommands(commands), mAddress(address), mSetpointRange(minSetpointCenti, maxSetpointCenti),
		  mHeatingSetpointCenti(mSetpointRange.Initial())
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
			const int plejdMode = MatterModeToPlejd(*buffer);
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

		const auto systemMode = PlejdModeToMatter(plejdMode);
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
		const int16_t setpoint = mSetpointRange.Adjust(mHeatingSetpointCenti, amount);
		return SetHeatingSetpoint(setpoint) ==
			       CHIP_NO_ERROR ?
			chip::Protocols::InteractionModel::Status::Success :
			chip::Protocols::InteractionModel::Status::Failure;
	}

private:
	static int MatterModeToPlejd(uint8_t matterMode)
	{
		switch (matterMode) {
		case static_cast<uint8_t>(Thermostat::SystemModeEnum::kOff):
			return 0;
		case static_cast<uint8_t>(Thermostat::SystemModeEnum::kHeat):
			return 7;
		default:
			return -ENOTSUP;
		}
	}

	static Thermostat::SystemModeEnum PlejdModeToMatter(uint8_t plejdMode)
	{
		return plejdMode == 0 ? Thermostat::SystemModeEnum::kOff :
					Thermostat::SystemModeEnum::kHeat;
	}

	CHIP_ERROR SetHeatingSetpoint(int16_t setpointCenti)
	{
		if (!mSetpointRange.InRange(setpointCenti)) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		const int error = mCommands.WriteThermostatSetpoint(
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
		const int error = mCommands.WriteThermostatMode(mAddress, mode);
		if (error != 0) {
			return MapMonitorError(error);
		}
		const auto systemMode = PlejdModeToMatter(mode);
		if (mSystemMode != systemMode) {
			mSystemMode = systemMode;
			NotifyUpdateState(Thermostat::Id,
					  Thermostat::Attributes::SystemMode::Id,
					  &mSystemMode, sizeof(mSystemMode));
		}
		return CHIP_NO_ERROR;
	}

	PlejdBridge::CommandSink &mCommands;
	uint8_t mAddress;
	ThermostatSetpoint mSetpointRange;
	int16_t mLocalTemperatureCenti{ INT16_MIN };
	int16_t mHeatingSetpointCenti;
	Thermostat::SystemModeEnum mSystemMode{
		Thermostat::SystemModeEnum::kHeat
	};
	chip::BitMask<Thermostat::RelayStateBitmap> mRunningState{};
	bool mReachable{ true };
};

} // namespace PlejdMatter
