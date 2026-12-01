#include "matter_fakes.h"

#include "matter/plejd_thermostat_device.h"

using namespace PlejdMatter;
using namespace chip::app::Clusters;

static void before(void *)
{
	matter_fake_reset();
}

ZTEST_SUITE(plejd_thermostat_device, NULL, NULL, before, NULL, NULL);

ZTEST(plejd_thermostat_device, test_constructor_wires_endpoint_and_metadata)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);

	zassert_true(dev.IsReady());
	zassert_equal(dev.mEp, &bridgedThermostatEndpoint);
	zassert_equal(dev.mDataVersionSize, kThermostatDataVersionSize);
	zassert_equal(dev.mDeviceTypeList, kBridgedThermostatDeviceTypes);
	zassert_equal(dev.mDeviceTypeListSize, 2U);
	zassert_equal(dev.GetDeviceType(), kThermostatDeviceType);
	zassert_str_equal(dev.GetProductName(), "Plejd Thermostat");
}

ZTEST(plejd_thermostat_device, test_allocation_failure_and_release)
{
	matter_fake_fail_alloc(true);
	{
		PlejdThermostatDevice failed("uid", "label", 500, 3000);
		zassert_false(failed.IsReady());
	}
	matter_fake_fail_alloc(false);
	{
		PlejdThermostatDevice dev("uid", "label", 500, 3000);
		zassert_equal(matter_fake_live_allocations(), 1);
	}
	zassert_equal(matter_fake_live_allocations(), 0);
}

ZTEST(plejd_thermostat_device, test_defaults)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	int16_t i16 = 0;
	uint8_t u8 = 0;
	uint16_t runningState = 1;

	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, i16));
	zassert_equal(i16, INT16_MIN);
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, i16));
	zassert_equal(i16, 2000);
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::SystemMode::Id, u8));
	zassert_equal(u8, static_cast<uint8_t>(Thermostat::SystemModeEnum::kHeat));
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::ThermostatRunningState::Id, runningState));
	zassert_equal(runningState, 0U);
}

ZTEST(plejd_thermostat_device, test_initial_setpoint_is_clamped_to_limits)
{
	PlejdThermostatDevice high("uid", "label", 2500, 3000);
	PlejdThermostatDevice low("uid", "label", 500, 1500);
	int16_t i16 = 0;

	ASSERT_OK(ReadAttr(high, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, i16));
	zassert_equal(i16, 2500);
	ASSERT_OK(ReadAttr(low, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, i16));
	zassert_equal(i16, 1500);
}

ZTEST(plejd_thermostat_device, test_groups_attributes_are_served)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	uint8_t u8 = 1;
	uint32_t u32 = 1;
	uint16_t u16 = 0;

	ASSERT_OK(ReadAttr(dev, Groups::Id, Groups::Attributes::NameSupport::Id, u8));
	zassert_equal(u8, 0U);
	ASSERT_OK(ReadAttr(dev, Groups::Id, Groups::Attributes::FeatureMap::Id, u32));
	zassert_equal(u32, 0U);
	ASSERT_OK(ReadAttr(dev, Groups::Id, Groups::Attributes::ClusterRevision::Id, u16));
	zassert_equal(u16, 4U);
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, ReadAttr(dev, Groups::Id, 0xFFFF, u16));
}

ZTEST(plejd_thermostat_device, test_thermostat_attributes_are_served)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	int16_t i16 = 0;
	uint8_t u8 = 0;
	uint32_t u32 = 0;
	uint16_t u16 = 0;

	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::MinHeatSetpointLimit::Id, i16));
	zassert_equal(i16, 500);
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::MaxHeatSetpointLimit::Id, i16));
	zassert_equal(i16, 3000);
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::ControlSequenceOfOperation::Id, u8));
	zassert_equal(u8, static_cast<uint8_t>(Thermostat::ControlSequenceOfOperationEnum::kHeatingOnly));
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::FeatureMap::Id, u32));
	zassert_equal(u32, 0x01U);
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::ClusterRevision::Id, u16));
	zassert_equal(u16, 9U);
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, ReadAttr(dev, Thermostat::Id, 0xFFFF, u16));
}

ZTEST(plejd_thermostat_device, test_temperature_measurement_attributes_are_served)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	int16_t i16 = 0;
	uint32_t u32 = 1;
	uint16_t u16 = 0;

	ASSERT_OK(ReadAttr(dev, TemperatureMeasurement::Id, TemperatureMeasurement::Attributes::MeasuredValue::Id, i16));
	zassert_equal(i16, INT16_MIN);
	ASSERT_OK(ReadAttr(dev, TemperatureMeasurement::Id, TemperatureMeasurement::Attributes::MinMeasuredValue::Id, i16));
	zassert_equal(i16, -27'315);
	ASSERT_OK(ReadAttr(dev, TemperatureMeasurement::Id, TemperatureMeasurement::Attributes::MaxMeasuredValue::Id, i16));
	zassert_equal(i16, 32'766);
	ASSERT_OK(ReadAttr(dev, TemperatureMeasurement::Id, TemperatureMeasurement::Attributes::FeatureMap::Id, u32));
	zassert_equal(u32, 0U);
	ASSERT_OK(ReadAttr(dev, TemperatureMeasurement::Id, TemperatureMeasurement::Attributes::ClusterRevision::Id, u16));
	zassert_equal(u16, 4U);
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, ReadAttr(dev, TemperatureMeasurement::Id, 0xFFFF, u16));
}

ZTEST(plejd_thermostat_device, test_unknown_cluster_and_small_buffer_are_rejected)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	uint8_t buf[1];

	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, dev.HandleRead(OnOff::Id, OnOff::Attributes::OnOff::Id, buf, sizeof(buf)));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleRead(Thermostat::Id, Thermostat::Attributes::ClusterRevision::Id, buf, sizeof(buf)));
}

ZTEST(plejd_thermostat_device, test_setpoint_writes_are_range_checked)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);

	ASSERT_OK(WriteAttr<int16_t>(dev, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, 500));
	ASSERT_OK(WriteAttr<int16_t>(dev, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, 3000));
	ASSERT_OK(WriteAttr<int16_t>(dev, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, 2150));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   WriteAttr<int16_t>(dev, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, 499));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   WriteAttr<int16_t>(dev, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, 3001));
}

ZTEST(plejd_thermostat_device, test_system_mode_writes_accept_only_off_and_heat)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	const CHIP_ERROR unsupported = CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;

	ASSERT_OK(WriteAttr<uint8_t>(dev, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
				     static_cast<uint8_t>(Thermostat::SystemModeEnum::kOff)));
	ASSERT_OK(WriteAttr<uint8_t>(dev, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
				     static_cast<uint8_t>(Thermostat::SystemModeEnum::kHeat)));
	ASSERT_ERR(unsupported, WriteAttr<uint8_t>(dev, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
						   static_cast<uint8_t>(Thermostat::SystemModeEnum::kCool)));
	ASSERT_ERR(unsupported, WriteAttr<uint8_t>(dev, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
						   static_cast<uint8_t>(Thermostat::SystemModeEnum::kAuto)));
}

ZTEST(plejd_thermostat_device, test_invalid_writes_are_rejected)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	uint8_t v[4] = {};
	const CHIP_ERROR unsupported = CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;

	ASSERT_ERR(unsupported,
		   dev.HandleWrite(Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, nullptr, 2));
	ASSERT_ERR(unsupported,
		   dev.HandleWrite(Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, v, 1));
	ASSERT_ERR(unsupported, dev.HandleWrite(Thermostat::Id, Thermostat::Attributes::SystemMode::Id, nullptr, 1));
	ASSERT_ERR(unsupported, dev.HandleWrite(Thermostat::Id, Thermostat::Attributes::SystemMode::Id, v, 2));
	ASSERT_ERR(unsupported, dev.HandleWrite(Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, v, 2));
	ASSERT_ERR(unsupported, dev.HandleWrite(OnOff::Id, OnOff::Attributes::OnOff::Id, v, 1));
}

ZTEST(plejd_thermostat_device, test_node_label_write_is_delegated)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	char label[] = "new";

	ASSERT_OK(dev.HandleWrite(BridgedDeviceBasicInformation::Id,
				  BridgedDeviceBasicInformation::Attributes::NodeLabel::Id,
				  reinterpret_cast<uint8_t *>(label), sizeof(label)));
	zassert_equal(dev.basicInfoWrites, 1);
}

ZTEST(plejd_thermostat_device, test_attribute_changes_update_state)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	int16_t i16 = 0;
	uint8_t u8 = 0;
	uint16_t u16 = 0;

	ASSERT_OK(ChangeAttr<int16_t>(dev, Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, 2150));
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, i16));
	zassert_equal(i16, 2150);
	ASSERT_OK(ReadAttr(dev, TemperatureMeasurement::Id, TemperatureMeasurement::Attributes::MeasuredValue::Id, i16));
	zassert_equal(i16, 2150);

	ASSERT_OK(ChangeAttr<int16_t>(dev, TemperatureMeasurement::Id,
				      TemperatureMeasurement::Attributes::MeasuredValue::Id, 1900));
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, i16));
	zassert_equal(i16, 1900);

	ASSERT_OK(ChangeAttr<int16_t>(dev, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, 2300));
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, i16));
	zassert_equal(i16, 2300);

	ASSERT_OK(ChangeAttr<uint8_t>(dev, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
				      static_cast<uint8_t>(Thermostat::SystemModeEnum::kOff)));
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::SystemMode::Id, u8));
	zassert_equal(u8, static_cast<uint8_t>(Thermostat::SystemModeEnum::kOff));

	ASSERT_OK(ChangeAttr<uint16_t>(dev, Thermostat::Id, Thermostat::Attributes::ThermostatRunningState::Id, 1));
	ASSERT_OK(ReadAttr(dev, Thermostat::Id, Thermostat::Attributes::ThermostatRunningState::Id, u16));
	zassert_equal(u16, 1U);
}

ZTEST(plejd_thermostat_device, test_attribute_changes_delegate_basic_info_and_identify)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);

	ASSERT_OK(ChangeAttr<bool>(dev, BridgedDeviceBasicInformation::Id,
				   BridgedDeviceBasicInformation::Attributes::Reachable::Id, false));
	zassert_equal(dev.basicInfoWrites, 1);
	ASSERT_OK(ChangeAttr<uint16_t>(dev, Identify::Id, Identify::Attributes::IdentifyTime::Id, 3));
	zassert_equal(dev.identifyWrites, 1);
}

ZTEST(plejd_thermostat_device, test_invalid_attribute_changes_are_rejected)
{
	PlejdThermostatDevice dev("uid", "label", 500, 3000);
	uint8_t v[4] = {};

	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleAttributeChange(Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, nullptr, 2));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleAttributeChange(Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, v, 1));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleAttributeChange(Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, v, 1));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleAttributeChange(Thermostat::Id, Thermostat::Attributes::SystemMode::Id, v, 2));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleAttributeChange(Thermostat::Id, Thermostat::Attributes::ThermostatRunningState::Id, v, 1));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleAttributeChange(TemperatureMeasurement::Id,
					     TemperatureMeasurement::Attributes::MeasuredValue::Id, v, 1));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, dev.HandleAttributeChange(Thermostat::Id, 0xFFFF, v, 2));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, dev.HandleAttributeChange(OnOff::Id, OnOff::Attributes::OnOff::Id, v, 1));
}
