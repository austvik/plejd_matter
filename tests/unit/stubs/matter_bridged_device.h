#pragma once

/* Test stand-in for the nRF Connect SDK MatterBridgedDevice. It keeps the
 * interface the Plejd device classes rely on and records the calls that the
 * real implementation would forward to the Matter stack.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <lib/core/CHIPError.h>
#include <lib/support/CHIPMem.h>

#include <app/util/af-types.h>

namespace Nrf {

class MatterBridgedDevice {
public:
	enum DeviceType : uint16_t {
		BridgedNode = 0x0013,
		OnOffLight = 0x0100,
	};
	static constexpr uint8_t kDefaultDynamicEndpointVersion = 3;
	static constexpr uint8_t kNodeLabelSize = 32;
	static constexpr uint8_t kUniqueIDSize = 32;
	static constexpr uint8_t kProductNameSize = 33;

	MatterBridgedDevice(const char *uniqueID, const char *nodeLabel, const char *productName)
	{
		if (uniqueID) {
			strncpy(mUniqueID, uniqueID, sizeof(mUniqueID) - 1U);
		}
		if (nodeLabel) {
			strncpy(mNodeLabel, nodeLabel, sizeof(mNodeLabel) - 1U);
		}
		if (productName) {
			strncpy(mProductName, productName, sizeof(mProductName) - 1U);
		}
	}
	virtual ~MatterBridgedDevice() { chip::Platform::MemoryFree(mDataVersion); }

	virtual uint16_t GetDeviceType() const = 0;
	virtual CHIP_ERROR HandleRead(chip::ClusterId clusterId, chip::AttributeId attributeId, uint8_t *buffer,
				      uint16_t maxReadLength) = 0;
	virtual CHIP_ERROR HandleWrite(chip::ClusterId clusterId, chip::AttributeId attributeId, uint8_t *buffer,
				       size_t size) = 0;
	virtual CHIP_ERROR HandleAttributeChange(chip::ClusterId clusterId, chip::AttributeId attributeId, void *data,
						 size_t dataSize) = 0;

	CHIP_ERROR CopyAttribute(const void *attribute, size_t attributeSize, void *buffer, uint16_t maxBufferSize)
	{
		if (maxBufferSize < attributeSize) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
		memcpy(buffer, attribute, attributeSize);
		return CHIP_NO_ERROR;
	}

	CHIP_ERROR HandleWriteDeviceBasicInformation(chip::ClusterId, chip::AttributeId attributeId, void *, size_t)
	{
		basicInfoWrites++;
		lastBasicInfoAttribute = attributeId;
		return CHIP_NO_ERROR;
	}

	CHIP_ERROR HandleWriteIdentify(chip::AttributeId attributeId, void *, size_t)
	{
		identifyWrites++;
		lastIdentifyAttribute = attributeId;
		return CHIP_NO_ERROR;
	}

	const char *GetUniqueID() const { return mUniqueID; }
	const char *GetNodeLabel() const { return mNodeLabel; }
	const char *GetProductName() const { return mProductName; }

	EmberAfEndpointType *mEp = nullptr;
	const EmberAfDeviceType *mDeviceTypeList = nullptr;
	size_t mDeviceTypeListSize = 0;
	chip::DataVersion *mDataVersion = nullptr;
	size_t mDataVersionSize = 0;

	int basicInfoWrites = 0;
	int identifyWrites = 0;
	chip::AttributeId lastBasicInfoAttribute = 0;
	chip::AttributeId lastIdentifyAttribute = 0;

private:
	char mUniqueID[kUniqueIDSize] = "";
	char mNodeLabel[kNodeLabelSize] = "";
	char mProductName[kProductNameSize] = "";
};

} // namespace Nrf
