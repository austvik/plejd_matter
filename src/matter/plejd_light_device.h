#pragma once

#include <errno.h>
#include <stdint.h>
#include <string.h>

#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app-common/zap-generated/cluster-enums.h>
#include <lib/support/BitMask.h>
#include <lib/support/CHIPMem.h>

#include "matter_bridged_device.h"
#include "plejd_bridge.h"
#include "plejd_matter_endpoints.h"

namespace PlejdMatter {

using chip::AttributeId;
using chip::ClusterId;
using namespace chip::app::Clusters;

class PlejdOnOffLight final : public Nrf::MatterBridgedDevice {
public:
	PlejdOnOffLight(const char *uniqueId, const char *nodeLabel, bool dimmable,
			bool tunableWhite, uint16_t colorTempMinMireds,
			uint16_t colorTempMaxMireds)
		: MatterBridgedDevice(uniqueId, nodeLabel,
				      tunableWhite ? "Plejd Tunable White Light" :
				      dimmable ? "Plejd Dimmable Light" :
						 "Plejd On/Off Light"),
		  mDimmable(dimmable),
		  mTunableWhite(tunableWhite),
		  mColorTempMinMireds(colorTempMinMireds),
		  mColorTempMaxMireds(colorTempMaxMireds),
		  mColorTemperatureMireds((colorTempMinMireds + colorTempMaxMireds) / 2U)
	{
		mDataVersionSize = mTunableWhite ? kTunableWhiteLightDataVersionSize :
				  mDimmable ? kDimmableLightDataVersionSize :
					      kLightDataVersionSize;
		mEp = mTunableWhite ? &bridgedTunableWhiteLightEndpoint :
		      mDimmable ? &bridgedDimmableLightEndpoint :
				  &bridgedLightEndpoint;
		mDeviceTypeList = mTunableWhite ? kBridgedColorTemperatureLightDeviceTypes :
				  mDimmable ? kBridgedDimmableLightDeviceTypes :
					      kBridgedOnOffDeviceTypes;
		mDeviceTypeListSize = mTunableWhite ?
					      ArraySize(kBridgedColorTemperatureLightDeviceTypes) :
				      mDimmable ?
					      ArraySize(kBridgedDimmableLightDeviceTypes) :
					      ArraySize(kBridgedOnOffDeviceTypes);
		mDataVersion = static_cast<chip::DataVersion *>(
			chip::Platform::MemoryAlloc(sizeof(chip::DataVersion) * mDataVersionSize));
		if (mDataVersion != nullptr) {
			memset(mDataVersion, 0, sizeof(chip::DataVersion) * mDataVersionSize);
		}
	}

	bool IsReady() const { return mDataVersion != nullptr; }

	uint16_t GetDeviceType() const override
	{
		return mTunableWhite ? kColorTemperatureLightDeviceType :
		       mDimmable ? kDimmableLightDeviceType :
				   Nrf::MatterBridgedDevice::DeviceType::OnOffLight;
	}

	CHIP_ERROR HandleRead(ClusterId clusterId, AttributeId attributeId, uint8_t *buffer,
			      uint16_t maxReadLength) override
	{
		if (clusterId == Groups::Id) {
			switch (attributeId) {
			case Groups::Attributes::NameSupport::Id: {
				const uint8_t nameSupport = 0;
				return CopyAttribute(&nameSupport, sizeof(nameSupport), buffer,
						     maxReadLength);
			}
			case Groups::Attributes::FeatureMap::Id: {
				const uint32_t featureMap = 0;
				return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
						     maxReadLength);
			}
			case Groups::Attributes::ClusterRevision::Id: {
				const uint16_t revision = 4;
				return CopyAttribute(&revision, sizeof(revision), buffer,
						     maxReadLength);
			}
			default:
				return CHIP_ERROR_INVALID_ARGUMENT;
			}
		}
		if (clusterId == LevelControl::Id && mDimmable) {
			return HandleReadLevelControl(attributeId, buffer, maxReadLength);
		}
		if (clusterId == ColorControl::Id && mTunableWhite) {
			return HandleReadColorControl(attributeId, buffer, maxReadLength);
		}
		if (clusterId == OnOff::Id) {
			switch (attributeId) {
			case OnOff::Attributes::OnOff::Id:
				return CopyAttribute(&mOnOff, sizeof(mOnOff), buffer,
						     maxReadLength);
			case OnOff::Attributes::GlobalSceneControl::Id: {
				const bool globalSceneControl = false;
				return CopyAttribute(&globalSceneControl,
						     sizeof(globalSceneControl), buffer,
						     maxReadLength);
			}
			case OnOff::Attributes::FeatureMap::Id: {
				const uint32_t featureMap = 0;
				return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
						     maxReadLength);
			}
			case OnOff::Attributes::ClusterRevision::Id: {
				const uint16_t revision = 6;
				return CopyAttribute(&revision, sizeof(revision), buffer,
						     maxReadLength);
			}
			default:
				return CHIP_ERROR_INVALID_ARGUMENT;
			}
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

	CHIP_ERROR HandleWrite(ClusterId clusterId, AttributeId attributeId, uint8_t *buffer,
			       size_t size) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id &&
		    attributeId == BridgedDeviceBasicInformation::Attributes::NodeLabel::Id) {
			return HandleWriteDeviceBasicInformation(clusterId, attributeId, buffer, size);
		}
		if (buffer == nullptr) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		if (clusterId == OnOff::Id &&
		    attributeId == OnOff::Attributes::OnOff::Id &&
		    size == sizeof(bool)) {
			mOnOff = *buffer != 0U;
			return CHIP_NO_ERROR;
		}
		if (mDimmable && clusterId == LevelControl::Id &&
		    attributeId == LevelControl::Attributes::CurrentLevel::Id &&
		    size == sizeof(uint8_t)) {
			mCurrentLevel = *buffer;
			return CHIP_NO_ERROR;
		}
		if (mTunableWhite && clusterId == ColorControl::Id) {
			switch (attributeId) {
			case ColorControl::Attributes::ColorTemperatureMireds::Id:
				if (size == sizeof(mColorTemperatureMireds)) {
					memcpy(&mColorTemperatureMireds, buffer,
						    size);
					return CHIP_NO_ERROR;
				}
				break;
			case ColorControl::Attributes::ColorMode::Id:
				if (size == sizeof(mColorMode)) {
					memcpy(&mColorMode, buffer, size);
					return CHIP_NO_ERROR;
				}
				break;
			case ColorControl::Attributes::EnhancedColorMode::Id:
				if (size == sizeof(mEnhancedColorMode)) {
					memcpy(&mEnhancedColorMode, buffer,
						    size);
					return CHIP_NO_ERROR;
				}
				break;
			case ColorControl::Attributes::RemainingTime::Id:
				if (size == sizeof(mColorRemainingTime)) {
					memcpy(&mColorRemainingTime, buffer,
						    size);
					return CHIP_NO_ERROR;
				}
				break;
			case ColorControl::Attributes::StartUpColorTemperatureMireds::Id:
				if (size == sizeof(mStartupColorTemperatureMireds)) {
					memcpy(&mStartupColorTemperatureMireds,
						    buffer, size);
					return CHIP_NO_ERROR;
				}
				break;
			}
		}
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	CHIP_ERROR HandleAttributeChange(ClusterId clusterId, AttributeId attributeId, void *data,
					 size_t dataSize) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id) {
			return HandleWriteDeviceBasicInformation(clusterId, attributeId, data, dataSize);
		}
		if (clusterId == chip::app::Clusters::Identify::Id) {
			return HandleWriteIdentify(attributeId, data, dataSize);
		}
		if (clusterId == OnOff::Id && attributeId == OnOff::Attributes::OnOff::Id &&
		    data != nullptr && dataSize == sizeof(mOnOff)) {
			mOnOff = *static_cast<bool *>(data);
			return CHIP_NO_ERROR;
		}
		if (mDimmable && clusterId == LevelControl::Id &&
		    attributeId == LevelControl::Attributes::CurrentLevel::Id &&
		    data != nullptr && dataSize == sizeof(mCurrentLevel)) {
			mCurrentLevel = *static_cast<uint8_t *>(data);
			return CHIP_NO_ERROR;
		}
		if (mTunableWhite && clusterId == ColorControl::Id &&
		    attributeId == ColorControl::Attributes::ColorTemperatureMireds::Id &&
		    data != nullptr && dataSize == sizeof(mColorTemperatureMireds)) {
			memcpy(&mColorTemperatureMireds, data, dataSize);
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

private:
	CHIP_ERROR HandleReadLevelControl(AttributeId attributeId, uint8_t *buffer,
					  uint16_t maxReadLength)
	{
		switch (attributeId) {
		case LevelControl::Attributes::CurrentLevel::Id:
			return CopyAttribute(&mCurrentLevel, sizeof(mCurrentLevel), buffer,
					     maxReadLength);
		case LevelControl::Attributes::RemainingTime::Id: {
			const uint16_t remainingTime = 0;
			return CopyAttribute(&remainingTime, sizeof(remainingTime), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::MinLevel::Id: {
			const uint8_t minLevel = 1;
			return CopyAttribute(&minLevel, sizeof(minLevel), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::MaxLevel::Id: {
			const uint8_t maxLevel = 254;
			return CopyAttribute(&maxLevel, sizeof(maxLevel), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::Options::Id: {
			const uint8_t options = 0;
			return CopyAttribute(&options, sizeof(options), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::OnOffTransitionTime::Id: {
			const uint16_t transitionTime = 0;
			return CopyAttribute(&transitionTime, sizeof(transitionTime), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::OnLevel::Id: {
			const uint8_t onLevel = 254;
			return CopyAttribute(&onLevel, sizeof(onLevel), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::OnTransitionTime::Id:
		case LevelControl::Attributes::OffTransitionTime::Id: {
			const uint16_t transitionTime = 0;
			return CopyAttribute(&transitionTime, sizeof(transitionTime), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::DefaultMoveRate::Id: {
			const uint8_t defaultMoveRate = 50;
			return CopyAttribute(&defaultMoveRate, sizeof(defaultMoveRate), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::FeatureMap::Id: {
			const uint32_t featureMap = 3;
			return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
					     maxReadLength);
		}
		case LevelControl::Attributes::ClusterRevision::Id: {
			const uint16_t revision = 6;
			return CopyAttribute(&revision, sizeof(revision), buffer,
					     maxReadLength);
		}
		default:
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
	}

	CHIP_ERROR HandleReadColorControl(AttributeId attributeId, uint8_t *buffer,
					  uint16_t maxReadLength)
	{
		switch (attributeId) {
		case ColorControl::Attributes::RemainingTime::Id:
			return CopyAttribute(&mColorRemainingTime,
					     sizeof(mColorRemainingTime), buffer,
					     maxReadLength);
		case ColorControl::Attributes::ColorTemperatureMireds::Id:
			return CopyAttribute(&mColorTemperatureMireds,
					     sizeof(mColorTemperatureMireds), buffer,
					     maxReadLength);
		case ColorControl::Attributes::ColorMode::Id:
			return CopyAttribute(&mColorMode, sizeof(mColorMode), buffer,
					     maxReadLength);
		case ColorControl::Attributes::Options::Id: {
			const uint8_t options = 0;
			return CopyAttribute(&options, sizeof(options), buffer,
					     maxReadLength);
		}
		case ColorControl::Attributes::EnhancedColorMode::Id:
			return CopyAttribute(&mEnhancedColorMode,
					     sizeof(mEnhancedColorMode), buffer,
					     maxReadLength);
		case ColorControl::Attributes::ColorCapabilities::Id: {
			const uint16_t capabilities = 0x0010;
			return CopyAttribute(&capabilities, sizeof(capabilities),
					     buffer, maxReadLength);
		}
		case ColorControl::Attributes::ColorTempPhysicalMinMireds::Id:
			return CopyAttribute(&mColorTempMinMireds,
					     sizeof(mColorTempMinMireds), buffer,
					     maxReadLength);
		case ColorControl::Attributes::ColorTempPhysicalMaxMireds::Id:
			return CopyAttribute(&mColorTempMaxMireds,
					     sizeof(mColorTempMaxMireds), buffer,
					     maxReadLength);
		case ColorControl::Attributes::CoupleColorTempToLevelMinMireds::Id: {
			const uint16_t minMireds = 0;
			return CopyAttribute(&minMireds, sizeof(minMireds), buffer,
					     maxReadLength);
		}
		case ColorControl::Attributes::StartUpColorTemperatureMireds::Id:
			return CopyAttribute(&mStartupColorTemperatureMireds,
					     sizeof(mStartupColorTemperatureMireds),
					     buffer, maxReadLength);
		case ColorControl::Attributes::FeatureMap::Id: {
			const uint32_t featureMap = 0x10;
			return CopyAttribute(&featureMap, sizeof(featureMap), buffer,
					     maxReadLength);
		}
		case ColorControl::Attributes::ClusterRevision::Id: {
			const uint16_t revision = 7;
			return CopyAttribute(&revision, sizeof(revision), buffer,
					     maxReadLength);
		}
		default:
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
	}

	bool mDimmable;
	bool mTunableWhite;
	bool mOnOff{ false };
	uint8_t mCurrentLevel{ 254 };
	uint16_t mColorTempMinMireds;
	uint16_t mColorTempMaxMireds;
	uint16_t mColorTemperatureMireds;
	uint16_t mStartupColorTemperatureMireds{ UINT16_MAX };
	uint16_t mColorRemainingTime{ 0 };
	ColorControl::ColorModeEnum mColorMode{
		ColorControl::ColorModeEnum::kColorTemperatureMireds
	};
	ColorControl::EnhancedColorModeEnum mEnhancedColorMode{
		ColorControl::EnhancedColorModeEnum::kColorTemperatureMireds
	};
};

} // namespace PlejdMatter
