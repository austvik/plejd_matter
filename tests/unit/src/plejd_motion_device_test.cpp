#include "matter_fakes.h"

#include "matter/plejd_motion_device.h"

using namespace PlejdMatter;
using namespace chip::app::Clusters;

static void before(void *) { matter_fake_reset(); }

ZTEST_SUITE(plejd_motion_device, NULL, NULL, before, NULL, NULL);

ZTEST(plejd_motion_device, test_constructor_wires_endpoint_and_metadata) {
  PlejdMotionDevice dev("uid", "Hallway motion");

  zassert_true(dev.IsReady());
  zassert_equal(dev.mEp, &bridgedOccupancyEndpoint);
  zassert_equal(dev.mDataVersionSize, kOccupancyDataVersionSize);
  zassert_equal(dev.mDeviceTypeList, kBridgedOccupancyDeviceTypes);
  zassert_equal(dev.mDeviceTypeListSize, 2U);
  zassert_equal(dev.GetDeviceType(), kOccupancySensorDeviceType);
  zassert_str_equal(dev.GetProductName(), "Plejd Motion Sensor");
  zassert_str_equal(dev.GetUniqueID(), "uid");
}

ZTEST(plejd_motion_device, test_occupancy_attributes_are_readable) {
  PlejdMotionDevice dev("uid", "Hallway motion");
  uint8_t bitmap = 0xff;
  uint32_t feature = 0;
  uint16_t revision = 0;

  ASSERT_OK(ReadAttr(dev, OccupancySensing::Id,
                     OccupancySensing::Attributes::Occupancy::Id, bitmap));
  zassert_equal(bitmap, 0U);
  ASSERT_OK(ReadAttr(dev, OccupancySensing::Id,
                     OccupancySensing::Attributes::OccupancySensorType::Id,
                     bitmap));
  zassert_equal(bitmap, static_cast<uint8_t>(
                            OccupancySensing::OccupancySensorTypeEnum::kPir));
  ASSERT_OK(ReadAttr(
      dev, OccupancySensing::Id,
      OccupancySensing::Attributes::OccupancySensorTypeBitmap::Id, bitmap));
  zassert_equal(bitmap, 1U);
  ASSERT_OK(ReadAttr(dev, OccupancySensing::Id,
                     OccupancySensing::Attributes::FeatureMap::Id, feature));
  zassert_equal(feature, 2U);
  ASSERT_OK(ReadAttr(dev, OccupancySensing::Id,
                     OccupancySensing::Attributes::ClusterRevision::Id,
                     revision));
  zassert_equal(revision, 5U);
}

ZTEST(plejd_motion_device, test_attribute_changes_update_occupancy) {
  PlejdMotionDevice dev("uid", "Hallway motion");
  uint8_t occupancy = 0;

  ASSERT_OK(ChangeAttr<uint8_t>(dev, OccupancySensing::Id,
                                OccupancySensing::Attributes::Occupancy::Id,
                                1));
  ASSERT_OK(ReadAttr(dev, OccupancySensing::Id,
                     OccupancySensing::Attributes::Occupancy::Id, occupancy));
  zassert_equal(occupancy, 1U);
  ASSERT_ERR(CHIP_ERROR_INVALID_ARGUMENT,
             dev.HandleAttributeChange(OccupancySensing::Id, 0xFFFF, &occupancy,
                                       sizeof(occupancy)));
}

ZTEST(plejd_motion_device, test_writes_are_rejected) {
  PlejdMotionDevice dev("uid", "Hallway motion");
  uint8_t value = 1;

  ASSERT_ERR(CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE,
             dev.HandleWrite(OccupancySensing::Id,
                             OccupancySensing::Attributes::Occupancy::Id,
                             &value, sizeof(value)));
}

ZTEST(plejd_motion_device, test_allocation_failure_is_reported) {
  matter_fake_fail_alloc(true);
  PlejdMotionDevice dev("uid", "Hallway motion");

  zassert_false(dev.IsReady());
}
