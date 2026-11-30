#pragma once

#include <stddef.h>
#include <stdint.h>

#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <lib/core/CHIPError.h>

namespace Nrf {

class BridgedDeviceDataProvider {
public:
	using UpdateAttributeCallback = void (*)(BridgedDeviceDataProvider &, chip::ClusterId,
						 chip::AttributeId, void *, size_t);
	explicit BridgedDeviceDataProvider(UpdateAttributeCallback callback)
		: mUpdateAttributeCallback(callback) {}
	virtual ~BridgedDeviceDataProvider() = default;
	virtual void Init() = 0;
	virtual void NotifyUpdateState(chip::ClusterId, chip::AttributeId, void *, size_t) = 0;
	virtual CHIP_ERROR UpdateState(chip::ClusterId, chip::AttributeId, uint8_t *) = 0;

protected:
	UpdateAttributeCallback mUpdateAttributeCallback;
};

class BridgeManager {
public:
	static void HandleUpdate(BridgedDeviceDataProvider &, chip::ClusterId,
				 chip::AttributeId, void *, size_t);
};

} // namespace Nrf
