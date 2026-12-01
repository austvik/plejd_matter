#pragma once

#include "plejd_provider_common.h"

namespace PlejdMatter {

class PlejdOnOffProvider final : public Nrf::BridgedDeviceDataProvider {
public:
	PlejdOnOffProvider(PlejdBridge::CommandSink &commands, uint8_t address, bool dimmable, bool tunableWhite)
		: BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate),
		  mCommands(commands), mAddress(address), mDimmable(dimmable),
		  mTunableWhite(tunableWhite)
	{
	}

	void Init() override {}

	void NotifyUpdateState(ClusterId clusterId, AttributeId attributeId, void *data,
			       size_t dataSize) override
	{
		mUpdateAttributeCallback(*this, clusterId, attributeId, data, dataSize);
	}

	CHIP_ERROR UpdateState(ClusterId clusterId, AttributeId attributeId, uint8_t *buffer) override
	{
		if (buffer == nullptr) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		if (clusterId == OnOff::Id &&
		    attributeId == OnOff::Attributes::OnOff::Id) {
			const bool on = *buffer != 0U;
			LOG_INF("Matter->Plejd OnOff request: address=%u on=%u",
				mAddress, on);
			const int error = mCommands.WriteOutput(
				mAddress, on, false, 0);
			if (error == 0) {
				mOnOff = on;
			}
			return MapMonitorError(error);
		}
		if (clusterId == LevelControl::Id &&
		    attributeId == LevelControl::Attributes::CurrentLevel::Id) {
			if (!mDimmable) {
				return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
			}
			const uint8_t matterLevel = *buffer;
			const uint8_t plejdLevel = MatterLevelToPlejd(matterLevel);
			LOG_DBG("Matter->Plejd Level request: address=%u on=%u matter=%u plejd=%u",
				mAddress, mOnOff, matterLevel, plejdLevel);
			return MapMonitorError(mCommands.WriteOutput(
				mAddress, mOnOff, true, plejdLevel));
		}
		if (clusterId == ColorControl::Id &&
		    attributeId == ColorControl::Attributes::ColorTemperatureMireds::Id) {
			if (!mTunableWhite) {
				return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
			}
			uint16_t mireds;
			memcpy(&mireds, buffer, sizeof(mireds));
			LOG_INF("Matter->Plejd ColorTemperature request: address=%u mireds=%u",
				mAddress, mireds);
			return MapMonitorError(
				mCommands.WriteColorTemperature(mAddress, mireds));
		}
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	void SetState(bool on, bool updateLevel, uint8_t level)
	{
		if (mOnOff != on) {
			mOnOff = on;
			NotifyUpdateState(OnOff::Id, OnOff::Attributes::OnOff::Id,
					  &mOnOff, sizeof(mOnOff));
		}
		if (mDimmable && updateLevel && mLevel != level) {
			mLevel = level;
			NotifyUpdateState(LevelControl::Id,
					  LevelControl::Attributes::CurrentLevel::Id,
					  &mLevel, sizeof(mLevel));
		}
	}

	void SetReachable(bool reachable)
	{
		if (mReachable == reachable) {
			return;
		}
		mReachable = reachable;
		NotifyUpdateState(BridgedDeviceBasicInformation::Id,
				  BridgedDeviceBasicInformation::Attributes::Reachable::Id,
				  &mReachable, sizeof(mReachable));
	}

	void SetColorTemperature(uint16_t mireds)
	{
		if (!mTunableWhite) {
			return;
		}
		mColorTemperatureMireds = mireds;
		NotifyUpdateState(
			ColorControl::Id,
			ColorControl::Attributes::ColorTemperatureMireds::Id,
			&mColorTemperatureMireds, sizeof(mColorTemperatureMireds));
	}

private:
	static uint8_t MatterLevelToPlejd(uint8_t matterLevel)
	{
		return static_cast<uint8_t>((static_cast<uint16_t>(matterLevel) * 255U) / 254U);
	}

	PlejdBridge::CommandSink &mCommands;
	uint8_t mAddress;
	bool mDimmable;
	bool mTunableWhite;
	bool mOnOff{ false };
	uint8_t mLevel{ 254 };
	uint16_t mColorTemperatureMireds{ 250 };
	bool mReachable{ true };
};

} // namespace PlejdMatter
