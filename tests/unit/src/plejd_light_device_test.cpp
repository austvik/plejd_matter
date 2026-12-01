#include "matter_fakes.h"

#include "matter/plejd_light_device.h"

using namespace PlejdMatter;
using namespace chip::app::Clusters;

static void before(void *)
{
	matter_fake_reset();
}

ZTEST_SUITE(plejd_light_device, NULL, NULL, before, NULL, NULL);

ZTEST(plejd_light_device, test_plain_light_wiring)
{
	PlejdOnOffLight dev("uid", "label", false, false, 0, 0);

	zassert_true(dev.IsReady());
	zassert_equal(dev.mEp, &bridgedLightEndpoint);
	zassert_equal(dev.mDataVersionSize, kLightDataVersionSize);
	zassert_equal(dev.mDeviceTypeList, kBridgedOnOffDeviceTypes);
	zassert_equal(dev.mDeviceTypeListSize, 2U);
	zassert_equal(dev.GetDeviceType(), kOnOffLightDeviceType);
	zassert_str_equal(dev.GetProductName(), "Plejd On/Off Light");
	for (size_t i = 0; i < dev.mDataVersionSize; i++) {
		zassert_equal(dev.mDataVersion[i], 0U);
	}
}

ZTEST(plejd_light_device, test_dimmable_light_wiring)
{
	PlejdOnOffLight dev("uid", "label", true, false, 0, 0);

	zassert_equal(dev.mEp, &bridgedDimmableLightEndpoint);
	zassert_equal(dev.mDataVersionSize, kDimmableLightDataVersionSize);
	zassert_equal(dev.mDeviceTypeList, kBridgedDimmableLightDeviceTypes);
	zassert_equal(dev.GetDeviceType(), kDimmableLightDeviceType);
	zassert_str_equal(dev.GetProductName(), "Plejd Dimmable Light");
}

ZTEST(plejd_light_device, test_tunable_white_light_wiring)
{
	PlejdOnOffLight dev("uid", "label", true, true, 153, 370);

	zassert_equal(dev.mEp, &bridgedTunableWhiteLightEndpoint);
	zassert_equal(dev.mDataVersionSize, kTunableWhiteLightDataVersionSize);
	zassert_equal(dev.mDeviceTypeList, kBridgedColorTemperatureLightDeviceTypes);
	zassert_equal(dev.GetDeviceType(), kColorTemperatureLightDeviceType);
	zassert_str_equal(dev.GetProductName(), "Plejd Tunable White Light");
}

ZTEST(plejd_light_device, test_allocation_failure_and_release)
{
	matter_fake_fail_alloc(true);
	{
		PlejdOnOffLight failed("uid", "label", false, false, 0, 0);
		zassert_false(failed.IsReady());
	}
	matter_fake_fail_alloc(false);
	{
		PlejdOnOffLight dev("uid", "label", false, false, 0, 0);
		zassert_equal(matter_fake_live_allocations(), 1);
	}
	zassert_equal(matter_fake_live_allocations(), 0);
}

ZTEST(plejd_light_device, test_groups_attributes_are_served)
{
	PlejdOnOffLight dev("uid", "label", false, false, 0, 0);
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

ZTEST(plejd_light_device, test_onoff_attributes_are_served)
{
	PlejdOnOffLight dev("uid", "label", false, false, 0, 0);
	bool b = true;
	uint32_t u32 = 1;
	uint16_t u16 = 0;

	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, b));
	zassert_false(b);
	b = true;
	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::GlobalSceneControl::Id, b));
	zassert_false(b);
	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::FeatureMap::Id, u32));
	zassert_equal(u32, 0U);
	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::ClusterRevision::Id, u16));
	zassert_equal(u16, 6U);
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, ReadAttr(dev, OnOff::Id, 0xFFFF, u16));
}

ZTEST(plejd_light_device, test_unsupported_clusters_are_rejected_on_read)
{
	PlejdOnOffLight plain("uid", "label", false, false, 0, 0);
	PlejdOnOffLight dimmable("uid", "label", true, false, 0, 0);
	uint8_t v = 0;

	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   ReadAttr(plain, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, v));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   ReadAttr(dimmable, ColorControl::Id, ColorControl::Attributes::ColorMode::Id, v));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, ReadAttr(plain, Thermostat::Id, 0, v));
}

ZTEST(plejd_light_device, test_read_into_small_buffer_fails)
{
	PlejdOnOffLight dev("uid", "label", false, false, 0, 0);
	uint8_t buf[1];

	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleRead(OnOff::Id, OnOff::Attributes::ClusterRevision::Id, buf, sizeof(buf)));
}

ZTEST(plejd_light_device, test_level_control_attributes_are_served)
{
	PlejdOnOffLight dev("uid", "label", true, false, 0, 0);
	uint8_t u8 = 0;
	uint16_t u16 = 1;
	uint32_t u32 = 0;

	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, u8));
	zassert_equal(u8, 254U);
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::RemainingTime::Id, u16));
	zassert_equal(u16, 0U);
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::MinLevel::Id, u8));
	zassert_equal(u8, 1U);
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::MaxLevel::Id, u8));
	zassert_equal(u8, 254U);
	u8 = 1;
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::Options::Id, u8));
	zassert_equal(u8, 0U);
	u16 = 1;
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::OnOffTransitionTime::Id, u16));
	zassert_equal(u16, 0U);
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::OnLevel::Id, u8));
	zassert_equal(u8, 254U);
	u16 = 1;
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::OnTransitionTime::Id, u16));
	zassert_equal(u16, 0U);
	u16 = 1;
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::OffTransitionTime::Id, u16));
	zassert_equal(u16, 0U);
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::DefaultMoveRate::Id, u8));
	zassert_equal(u8, 50U);
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::FeatureMap::Id, u32));
	zassert_equal(u32, 3U);
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::ClusterRevision::Id, u16));
	zassert_equal(u16, 6U);
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, ReadAttr(dev, LevelControl::Id, 0xFFFF, u8));
}

ZTEST(plejd_light_device, test_color_control_attributes_are_served)
{
	PlejdOnOffLight dev("uid", "label", true, true, 153, 370);
	uint8_t u8 = 1;
	uint16_t u16 = 0;
	uint32_t u32 = 0;

	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::RemainingTime::Id, u16));
	zassert_equal(u16, 0U);
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id, u16));
	zassert_equal(u16, (153 + 370) / 2);
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ColorMode::Id, u8));
	zassert_equal(u8, static_cast<uint8_t>(ColorControl::ColorModeEnum::kColorTemperatureMireds));
	u8 = 1;
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::Options::Id, u8));
	zassert_equal(u8, 0U);
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::EnhancedColorMode::Id, u8));
	zassert_equal(u8, static_cast<uint8_t>(ColorControl::EnhancedColorModeEnum::kColorTemperatureMireds));
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ColorCapabilities::Id, u16));
	zassert_equal(u16, 0x0010U);
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ColorTempPhysicalMinMireds::Id, u16));
	zassert_equal(u16, 153U);
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ColorTempPhysicalMaxMireds::Id, u16));
	zassert_equal(u16, 370U);
	u16 = 1;
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::CoupleColorTempToLevelMinMireds::Id, u16));
	zassert_equal(u16, 0U);
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::StartUpColorTemperatureMireds::Id, u16));
	zassert_equal(u16, UINT16_MAX);
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::FeatureMap::Id, u32));
	zassert_equal(u32, 0x10U);
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ClusterRevision::Id, u16));
	zassert_equal(u16, 7U);
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, ReadAttr(dev, ColorControl::Id, 0xFFFF, u16));
}

ZTEST(plejd_light_device, test_writes_update_state)
{
	PlejdOnOffLight dev("uid", "label", true, true, 153, 370);
	bool b = false;
	uint8_t u8 = 0;
	uint16_t u16 = 0;

	ASSERT_OK(WriteAttr<bool>(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, true));
	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, b));
	zassert_true(b);

	ASSERT_OK(WriteAttr<uint8_t>(dev, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, 42));
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, u8));
	zassert_equal(u8, 42U);

	ASSERT_OK(WriteAttr<uint16_t>(dev, ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id, 200));
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id, u16));
	zassert_equal(u16, 200U);

	ASSERT_OK(WriteAttr<uint16_t>(dev, ColorControl::Id, ColorControl::Attributes::RemainingTime::Id, 7));
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::RemainingTime::Id, u16));
	zassert_equal(u16, 7U);

	ASSERT_OK(WriteAttr<uint16_t>(dev, ColorControl::Id,
				      ColorControl::Attributes::StartUpColorTemperatureMireds::Id, 250));
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::StartUpColorTemperatureMireds::Id, u16));
	zassert_equal(u16, 250U);

	ASSERT_OK(WriteAttr<uint8_t>(dev, ColorControl::Id, ColorControl::Attributes::ColorMode::Id, 0));
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ColorMode::Id, u8));
	zassert_equal(u8, 0U);
	ASSERT_OK(WriteAttr<uint8_t>(dev, ColorControl::Id, ColorControl::Attributes::EnhancedColorMode::Id, 1));
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::EnhancedColorMode::Id, u8));
	zassert_equal(u8, 1U);
}

ZTEST(plejd_light_device, test_invalid_writes_are_rejected)
{
	PlejdOnOffLight plain("uid", "label", false, false, 0, 0);
	PlejdOnOffLight tunable("uid", "label", true, true, 153, 370);
	uint8_t v[2] = { 1, 0 };
	const CHIP_ERROR unsupported = CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;

	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, plain.HandleWrite(OnOff::Id, OnOff::Attributes::OnOff::Id, nullptr, 1));
	ASSERT_ERR(unsupported, plain.HandleWrite(OnOff::Id, OnOff::Attributes::OnOff::Id, v, 2));
	ASSERT_ERR(unsupported, plain.HandleWrite(OnOff::Id, 0xFFFF, v, 1));
	ASSERT_ERR(unsupported, plain.HandleWrite(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, v, 1));
	ASSERT_ERR(unsupported, plain.HandleWrite(ColorControl::Id,
						  ColorControl::Attributes::ColorTemperatureMireds::Id, v, 2));

	ASSERT_ERR(unsupported, tunable.HandleWrite(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, v, 2));
	ASSERT_ERR(unsupported,
		   tunable.HandleWrite(ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id, v, 1));
	ASSERT_ERR(unsupported, tunable.HandleWrite(ColorControl::Id, ColorControl::Attributes::ColorMode::Id, v, 2));
	ASSERT_ERR(unsupported,
		   tunable.HandleWrite(ColorControl::Id, ColorControl::Attributes::EnhancedColorMode::Id, v, 2));
	ASSERT_ERR(unsupported, tunable.HandleWrite(ColorControl::Id, ColorControl::Attributes::RemainingTime::Id, v, 1));
	ASSERT_ERR(unsupported,
		   tunable.HandleWrite(ColorControl::Id,
				       ColorControl::Attributes::StartUpColorTemperatureMireds::Id, v, 1));
	ASSERT_ERR(unsupported, tunable.HandleWrite(ColorControl::Id, 0xFFFF, v, 2));
}

ZTEST(plejd_light_device, test_node_label_write_is_delegated)
{
	PlejdOnOffLight dev("uid", "label", false, false, 0, 0);
	char label[] = "new";

	ASSERT_OK(dev.HandleWrite(BridgedDeviceBasicInformation::Id,
				  BridgedDeviceBasicInformation::Attributes::NodeLabel::Id,
				  reinterpret_cast<uint8_t *>(label), sizeof(label)));
	zassert_equal(dev.basicInfoWrites, 1);
}

ZTEST(plejd_light_device, test_attribute_changes_update_state)
{
	PlejdOnOffLight dev("uid", "label", true, true, 153, 370);
	bool b = false;
	uint8_t u8 = 0;
	uint16_t u16 = 0;

	ASSERT_OK(ChangeAttr<bool>(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, true));
	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, b));
	zassert_true(b);
	ASSERT_OK(ChangeAttr<uint8_t>(dev, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, 77));
	ASSERT_OK(ReadAttr(dev, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, u8));
	zassert_equal(u8, 77U);
	ASSERT_OK(ChangeAttr<uint16_t>(dev, ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id, 300));
	ASSERT_OK(ReadAttr(dev, ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id, u16));
	zassert_equal(u16, 300U);
}

ZTEST(plejd_light_device, test_attribute_changes_delegate_basic_info_and_identify)
{
	PlejdOnOffLight dev("uid", "label", false, false, 0, 0);

	ASSERT_OK(ChangeAttr<bool>(dev, BridgedDeviceBasicInformation::Id,
				   BridgedDeviceBasicInformation::Attributes::Reachable::Id, false));
	zassert_equal(dev.basicInfoWrites, 1);
	ASSERT_OK(ChangeAttr<uint16_t>(dev, Identify::Id, Identify::Attributes::IdentifyTime::Id, 3));
	zassert_equal(dev.identifyWrites, 1);
}

ZTEST(plejd_light_device, test_invalid_attribute_changes_are_rejected)
{
	PlejdOnOffLight plain("uid", "label", false, false, 0, 0);
	PlejdOnOffLight tunable("uid", "label", true, true, 153, 370);
	uint8_t two[2] = {};

	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, plain.HandleAttributeChange(OnOff::Id, OnOff::Attributes::OnOff::Id, nullptr, 1));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, plain.HandleAttributeChange(OnOff::Id, OnOff::Attributes::OnOff::Id, two, 2));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, plain.HandleAttributeChange(OnOff::Id, 0xFFFF, two, 1));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   plain.HandleAttributeChange(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, two, 1));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   plain.HandleAttributeChange(ColorControl::Id,
					       ColorControl::Attributes::ColorTemperatureMireds::Id, two, 2));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   tunable.HandleAttributeChange(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, two, 2));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   tunable.HandleAttributeChange(ColorControl::Id,
						 ColorControl::Attributes::ColorTemperatureMireds::Id, two, 1));
}
