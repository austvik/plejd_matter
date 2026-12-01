#pragma once

#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <zephyr/kernel.h>

#include "plejd_provider_common.h"

namespace PlejdMatter {

inline constexpr uint32_t kMotionOccupiedDurationMs = 75'000;

class PlejdMotionProvider final : public Nrf::BridgedDeviceDataProvider {
public:
  PlejdMotionProvider(uint8_t address, k_work_handler_t clearHandler)
      : BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate),
        mAddress(address) {
    k_work_init_delayable(&mClearWork, clearHandler);
  }

  void Init() override {}

  void NotifyUpdateState(ClusterId clusterId, AttributeId attributeId,
                         void *data, size_t dataSize) override {
    mUpdateAttributeCallback(*this, clusterId, attributeId, data, dataSize);
  }

  CHIP_ERROR UpdateState(ClusterId, AttributeId, uint8_t *) override {
    return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
  }

  void SetOccupied(bool occupied) {
    const uint8_t value = occupied ? 1U : 0U;
    if (mOccupancy != value) {
      mOccupancy = value;
      NotifyUpdateState(OccupancySensing::Id,
                        OccupancySensing::Attributes::Occupancy::Id,
                        &mOccupancy, sizeof(mOccupancy));
    }
    if (occupied) {
      (void)k_work_reschedule(&mClearWork, K_MSEC(kMotionOccupiedDurationMs));
    } else {
      (void)k_work_cancel_delayable(&mClearWork);
    }
  }

  void SetReachable(bool reachable) {
    if (mReachable == reachable) {
      return;
    }
    mReachable = reachable;
    NotifyUpdateState(BridgedDeviceBasicInformation::Id,
                      BridgedDeviceBasicInformation::Attributes::Reachable::Id,
                      &mReachable, sizeof(mReachable));
  }

  bool OwnsClearWork(const struct k_work_delayable *work) const {
    return &mClearWork == work;
  }

  void Clear() { plejd_matter_update_motion(mAddress, false); }

private:
  uint8_t mAddress;
  uint8_t mOccupancy{};
  bool mReachable{true};
  struct k_work_delayable mClearWork;
};

} // namespace PlejdMatter
