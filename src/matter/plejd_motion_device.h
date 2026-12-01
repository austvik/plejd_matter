#pragma once

#include <errno.h>
#include <stdint.h>

#include <app-common/zap-generated/cluster-enums.h>
#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <clusters/OccupancySensing/Enums.h>
#include <lib/support/CHIPMem.h>

#include "matter_bridged_device.h"
#include "plejd_matter_endpoints.h"

namespace PlejdMatter {

using chip::AttributeId;
using chip::ClusterId;
using namespace chip::app::Clusters;

class PlejdMotionDevice final : public Nrf::MatterBridgedDevice {
public:
  PlejdMotionDevice(const char *uniqueId, const char *nodeLabel)
      : MatterBridgedDevice(uniqueId, nodeLabel, "Plejd Motion Sensor") {
    mDataVersionSize = kOccupancyDataVersionSize;
    mEp = &bridgedOccupancyEndpoint;
    mDeviceTypeList = kBridgedOccupancyDeviceTypes;
    mDeviceTypeListSize = ArraySize(kBridgedOccupancyDeviceTypes);
    mDataVersion = static_cast<chip::DataVersion *>(
        chip::Platform::MemoryCalloc(mDataVersionSize, sizeof(*mDataVersion)));
  }

  bool IsReady() const { return mDataVersion != nullptr; }

  uint16_t GetDeviceType() const override { return kOccupancySensorDeviceType; }

  CHIP_ERROR HandleRead(ClusterId clusterId, AttributeId attributeId,
                        uint8_t *buffer, uint16_t maxReadLength) override {
    if (clusterId != OccupancySensing::Id) {
      return CHIP_ERROR_INVALID_ARGUMENT;
    }
    switch (attributeId) {
    case OccupancySensing::Attributes::Occupancy::Id:
      return CopyAttribute(&mOccupancy, sizeof(mOccupancy), buffer,
                           maxReadLength);
    case OccupancySensing::Attributes::OccupancySensorType::Id: {
      const auto type = OccupancySensing::OccupancySensorTypeEnum::kPir;
      return CopyAttribute(&type, sizeof(type), buffer, maxReadLength);
    }
    case OccupancySensing::Attributes::OccupancySensorTypeBitmap::Id: {
      const uint8_t types = static_cast<uint8_t>(
          OccupancySensing::OccupancySensorTypeBitmap::kPir);
      return CopyAttribute(&types, sizeof(types), buffer, maxReadLength);
    }
    case OccupancySensing::Attributes::FeatureMap::Id: {
      const uint32_t features =
          static_cast<uint32_t>(OccupancySensing::Feature::kPassiveInfrared);
      return CopyAttribute(&features, sizeof(features), buffer, maxReadLength);
    }
    case OccupancySensing::Attributes::ClusterRevision::Id: {
      const uint16_t revision = 5;
      return CopyAttribute(&revision, sizeof(revision), buffer, maxReadLength);
    }
    default:
      return CHIP_ERROR_INVALID_ARGUMENT;
    }
  }

  CHIP_ERROR HandleWrite(ClusterId clusterId, AttributeId attributeId,
                         uint8_t *buffer, size_t size) override {
    if (clusterId == BridgedDeviceBasicInformation::Id &&
        attributeId ==
            BridgedDeviceBasicInformation::Attributes::NodeLabel::Id) {
      return HandleWriteDeviceBasicInformation(clusterId, attributeId, buffer,
                                               size);
    }
    return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
  }

  CHIP_ERROR HandleAttributeChange(ClusterId clusterId, AttributeId attributeId,
                                   void *data, size_t dataSize) override {
    if (clusterId == BridgedDeviceBasicInformation::Id) {
      return HandleWriteDeviceBasicInformation(clusterId, attributeId, data,
                                               dataSize);
    }
    if (clusterId == Identify::Id) {
      return HandleWriteIdentify(attributeId, data, dataSize);
    }
    if (clusterId == OccupancySensing::Id &&
        attributeId == OccupancySensing::Attributes::Occupancy::Id &&
        data != nullptr && dataSize == sizeof(mOccupancy)) {
      mOccupancy = *static_cast<uint8_t *>(data);
      return CHIP_NO_ERROR;
    }
    return CHIP_ERROR_INVALID_ARGUMENT;
  }

private:
  uint8_t mOccupancy{};
};

} // namespace PlejdMatter
