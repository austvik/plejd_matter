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

class PlejdSceneDevice final : public Nrf::MatterBridgedDevice {
public:
	PlejdSceneDevice(const char *uniqueId, const char *nodeLabel)
		: MatterBridgedDevice(uniqueId, nodeLabel, "Plejd Scene")
	{
		mDataVersionSize = kSceneDataVersionSize;
		mEp = &bridgedSceneEndpoint;
		mDeviceTypeList = kBridgedSceneDeviceTypes;
		mDeviceTypeListSize = ArraySize(kBridgedSceneDeviceTypes);
		mDataVersion = static_cast<chip::DataVersion *>(
			chip::Platform::MemoryAlloc(sizeof(chip::DataVersion) *
						    mDataVersionSize));
		if (mDataVersion != nullptr) {
			memset(mDataVersion, 0,
				    sizeof(chip::DataVersion) * mDataVersionSize);
		}
	}

	bool IsReady() const { return mDataVersion != nullptr; }

	uint16_t GetDeviceType() const override
	{
		return kOnOffLightDeviceType;
	}

	CHIP_ERROR HandleRead(ClusterId clusterId, AttributeId attributeId,
			      uint8_t *buffer, uint16_t maxReadLength) override
	{
		if (clusterId != OnOff::Id) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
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

	CHIP_ERROR HandleWrite(ClusterId clusterId, AttributeId attributeId,
			       uint8_t *buffer, size_t size) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id &&
		    attributeId ==
			    BridgedDeviceBasicInformation::Attributes::NodeLabel::Id) {
			return HandleWriteDeviceBasicInformation(clusterId,
								 attributeId, buffer,
								 size);
		}
		if (buffer != nullptr && clusterId == OnOff::Id &&
		    attributeId == OnOff::Attributes::OnOff::Id &&
		    size == sizeof(mOnOff)) {
			mOnOff = *buffer != 0U;
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	CHIP_ERROR HandleAttributeChange(ClusterId clusterId,
					 AttributeId attributeId, void *data,
					 size_t dataSize) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id) {
			return HandleWriteDeviceBasicInformation(clusterId,
								 attributeId, data,
								 dataSize);
		}
		if (clusterId == Identify::Id) {
			return HandleWriteIdentify(attributeId, data, dataSize);
		}
		if (clusterId == OnOff::Id &&
		    attributeId == OnOff::Attributes::OnOff::Id && data != nullptr &&
		    dataSize == sizeof(mOnOff)) {
			mOnOff = *static_cast<bool *>(data);
			return CHIP_NO_ERROR;
		}
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

private:
	bool mOnOff{ false };
};

} // namespace PlejdMatter
