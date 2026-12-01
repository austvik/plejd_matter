#include "matter_fakes.h"

#include "matter/plejd_scene_device.h"

using namespace PlejdMatter;
using namespace chip::app::Clusters;

static void before(void *)
{
	matter_fake_reset();
}

ZTEST_SUITE(plejd_scene_device, NULL, NULL, before, NULL, NULL);

ZTEST(plejd_scene_device, test_constructor_wires_endpoint_and_metadata)
{
	PlejdSceneDevice dev("uid", "label");

	zassert_true(dev.IsReady());
	zassert_equal(dev.mEp, &bridgedSceneEndpoint);
	zassert_equal(dev.mDataVersionSize, kSceneDataVersionSize);
	zassert_equal(dev.mDeviceTypeList, kBridgedSceneDeviceTypes);
	zassert_equal(dev.mDeviceTypeListSize, 2U);
	zassert_equal(dev.GetDeviceType(), kOnOffLightDeviceType);
	zassert_str_equal(dev.GetProductName(), "Plejd Scene");
	zassert_str_equal(dev.GetUniqueID(), "uid");
	for (size_t i = 0; i < dev.mDataVersionSize; i++) {
		zassert_equal(dev.mDataVersion[i], 0U);
	}
}

ZTEST(plejd_scene_device, test_allocation_failure_is_reported)
{
	matter_fake_fail_alloc(true);
	PlejdSceneDevice dev("uid", "label");

	zassert_false(dev.IsReady());
}

ZTEST(plejd_scene_device, test_data_version_is_released)
{
	{
		PlejdSceneDevice dev("uid", "label");
		zassert_equal(matter_fake_live_allocations(), 1);
	}
	zassert_equal(matter_fake_live_allocations(), 0);
}

ZTEST(plejd_scene_device, test_onoff_attributes_are_readable)
{
	PlejdSceneDevice dev("uid", "label");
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
}

ZTEST(plejd_scene_device, test_unknown_reads_are_rejected)
{
	PlejdSceneDevice dev("uid", "label");
	uint8_t buf[8];

	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleRead(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, buf, sizeof(buf)));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, dev.HandleRead(OnOff::Id, 0xFFFF, buf, sizeof(buf)));
}

ZTEST(plejd_scene_device, test_read_into_small_buffer_fails)
{
	PlejdSceneDevice dev("uid", "label");
	uint8_t buf[1];

	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleRead(OnOff::Id, OnOff::Attributes::ClusterRevision::Id, buf, sizeof(buf)));
}

ZTEST(plejd_scene_device, test_write_updates_onoff)
{
	PlejdSceneDevice dev("uid", "label");
	bool b = false;

	ASSERT_OK(WriteAttr<bool>(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, true));
	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, b));
	zassert_true(b);
	ASSERT_OK(WriteAttr<bool>(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, false));
	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, b));
	zassert_false(b);
}

ZTEST(plejd_scene_device, test_invalid_writes_are_rejected)
{
	PlejdSceneDevice dev("uid", "label");
	uint8_t v = 1;

	ASSERT_ERR(CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE, dev.HandleWrite(OnOff::Id, OnOff::Attributes::OnOff::Id, nullptr, 1));
	ASSERT_ERR(CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE, dev.HandleWrite(OnOff::Id, OnOff::Attributes::OnOff::Id, &v, 2));
	ASSERT_ERR(CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE, dev.HandleWrite(OnOff::Id, 0xFFFF, &v, 1));
	ASSERT_ERR(CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE,
		   dev.HandleWrite(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, &v, 1));
}

ZTEST(plejd_scene_device, test_node_label_write_is_delegated)
{
	PlejdSceneDevice dev("uid", "label");
	char label[] = "new";

	ASSERT_OK(dev.HandleWrite(BridgedDeviceBasicInformation::Id,
				  BridgedDeviceBasicInformation::Attributes::NodeLabel::Id,
				  reinterpret_cast<uint8_t *>(label), sizeof(label)));
	zassert_equal(dev.basicInfoWrites, 1);
}

ZTEST(plejd_scene_device, test_attribute_changes)
{
	PlejdSceneDevice dev("uid", "label");
	bool b = false;

	ASSERT_OK(ChangeAttr<bool>(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, true));
	ASSERT_OK(ReadAttr(dev, OnOff::Id, OnOff::Attributes::OnOff::Id, b));
	zassert_true(b);

	ASSERT_OK(ChangeAttr<bool>(dev, BridgedDeviceBasicInformation::Id,
				   BridgedDeviceBasicInformation::Attributes::Reachable::Id, false));
	zassert_equal(dev.basicInfoWrites, 1);
	zassert_equal(dev.lastBasicInfoAttribute, BridgedDeviceBasicInformation::Attributes::Reachable::Id);

	ASSERT_OK(ChangeAttr<uint16_t>(dev, Identify::Id, Identify::Attributes::IdentifyTime::Id, 5));
	zassert_equal(dev.identifyWrites, 1);

	uint8_t two[2] = {};
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, dev.HandleAttributeChange(OnOff::Id, OnOff::Attributes::OnOff::Id, two, 2));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
		   dev.HandleAttributeChange(OnOff::Id, OnOff::Attributes::OnOff::Id, nullptr, 1));
	ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT, dev.HandleAttributeChange(OnOff::Id, 0xFFFF, two, 1));
}
