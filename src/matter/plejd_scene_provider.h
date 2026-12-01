#pragma once

#include "plejd_provider_common.h"

namespace PlejdMatter {

constexpr uint32_t kScenePulseDurationMs = 1000;

class PlejdSceneProvider final : public Nrf::BridgedDeviceDataProvider {
public:
	PlejdSceneProvider(PlejdBridge::CommandSink &commands, uint8_t sceneIndex, k_work_handler_t pulseResetHandler)
		: BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate),
		  mCommands(commands), mSceneIndex(sceneIndex)
	{
		k_work_init_delayable(&mPulseResetWork, pulseResetHandler);
	}

	void Init() override {}

	void NotifyUpdateState(ClusterId clusterId, AttributeId attributeId,
			       void *data, size_t dataSize) override
	{
		mUpdateAttributeCallback(*this, clusterId, attributeId, data,
					 dataSize);
	}

	CHIP_ERROR UpdateState(ClusterId clusterId, AttributeId attributeId,
			       uint8_t *buffer) override
	{
		if (buffer == nullptr || clusterId != OnOff::Id ||
		    attributeId != OnOff::Attributes::OnOff::Id) {
			return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
		}

		const bool active = *buffer != 0U;
		if (active) {
			LOG_INF("Matter->Plejd scene request: index=%u", mSceneIndex);
			const int error =
				mCommands.ActivateScene(mSceneIndex);
			if (error != 0) {
				return MapMonitorError(error);
			}
		}
		SetState(active);
		return CHIP_NO_ERROR;
	}

	void SetState(bool active)
	{
		if (mOnOff != active) {
			mOnOff = active;
			NotifyUpdateState(OnOff::Id, OnOff::Attributes::OnOff::Id,
					  &mOnOff, sizeof(mOnOff));
		}
		if (active) {
			(void)k_work_reschedule(&mPulseResetWork,
						K_MSEC(kScenePulseDurationMs));
		} else {
			(void)k_work_cancel_delayable(&mPulseResetWork);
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

	bool OwnsPulseResetWork(const struct k_work_delayable *work) const
	{
		return &mPulseResetWork == work;
	}

	void HandlePulseReset()
	{
		plejd_matter_update_scene(mSceneIndex, false);
	}

private:
	PlejdBridge::CommandSink &mCommands;
	uint8_t mSceneIndex;
	bool mOnOff{ false };
	bool mReachable{ true };
	struct k_work_delayable mPulseResetWork;
};

} // namespace PlejdMatter
