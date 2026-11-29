#include "matter_bridge.h"

#include <cstdio>
#include <cstring>

#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <app-common/zap-generated/ids/Clusters.h>
#include <app/server/Server.h>
#include <app/util/attribute-storage.h>
#include <platform/PlatformManager.h>

#include "app/matter_init.h"
#include "app/task_executor.h"
#include "bridge_manager.h"
#include "clusters/identify.h"
#include "device_map.h"
#include "discovery.h"
#include "monitor.h"
#include "matter_bridged_device.h"

LOG_MODULE_REGISTER(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace {

using chip::ClusterId;
using chip::AttributeId;
using namespace chip::app::Clusters;

DESCRIPTOR_CLUSTER_ATTRIBUTES(descriptorAttrs);
BRIDGED_DEVICE_BASIC_INFORMATION_CLUSTER_ATTRIBUTES(bridgedDeviceBasicAttrs);

DECLARE_DYNAMIC_ATTRIBUTE_LIST_BEGIN(onOffAttrs)
DECLARE_DYNAMIC_ATTRIBUTE(OnOff::Attributes::OnOff::Id, BOOLEAN, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(OnOff::Attributes::GlobalSceneControl::Id, BOOLEAN, 1, 0),
	DECLARE_DYNAMIC_ATTRIBUTE(OnOff::Attributes::FeatureMap::Id, BITMAP32, 4, 0),
	DECLARE_DYNAMIC_ATTRIBUTE_LIST_END();

DECLARE_DYNAMIC_CLUSTER_LIST_BEGIN(bridgedLightClusters)
DECLARE_DYNAMIC_CLUSTER(OnOff::Id, onOffAttrs, ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(Descriptor::Id, descriptorAttrs, ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER(BridgedDeviceBasicInformation::Id, bridgedDeviceBasicAttrs,
				ZAP_CLUSTER_MASK(SERVER), nullptr, nullptr),
	DECLARE_DYNAMIC_CLUSTER_LIST_END;

DECLARE_DYNAMIC_ENDPOINT(bridgedLightEndpoint, bridgedLightClusters);

constexpr uint8_t kBridgedOnOffEndpointVersion = 3;
constexpr chip::EndpointId kAggregatorEndpointId = 1;
constexpr size_t kAddressCount = 256;

constexpr EmberAfDeviceType kBridgedOnOffDeviceTypes[] = {
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::OnOffLight),
	  kBridgedOnOffEndpointVersion },
	{ static_cast<chip::DeviceTypeId>(Nrf::MatterBridgedDevice::DeviceType::BridgedNode),
	  Nrf::MatterBridgedDevice::kDefaultDynamicEndpointVersion },
};

constexpr size_t kLightDataVersionSize = MATTER_ARRAY_SIZE(bridgedLightClusters);

class PlejdOnOffLight final : public Nrf::MatterBridgedDevice {
public:
	PlejdOnOffLight(const char *uniqueId, const char *nodeLabel)
		: MatterBridgedDevice(uniqueId, nodeLabel)
	{
		mDataVersionSize = kLightDataVersionSize;
		mEp = &bridgedLightEndpoint;
		mDeviceTypeList = kBridgedOnOffDeviceTypes;
		mDeviceTypeListSize = MATTER_ARRAY_SIZE(kBridgedOnOffDeviceTypes);
		mDataVersion = static_cast<chip::DataVersion *>(
			chip::Platform::MemoryAlloc(sizeof(chip::DataVersion) * mDataVersionSize));
		if (mDataVersion != nullptr) {
			std::memset(mDataVersion, 0, sizeof(chip::DataVersion) * mDataVersionSize);
		}
	}

	bool IsReady() const { return mDataVersion != nullptr; }

	uint16_t GetDeviceType() const override
	{
		return Nrf::MatterBridgedDevice::DeviceType::OnOffLight;
	}

	CHIP_ERROR HandleRead(ClusterId clusterId, AttributeId attributeId, uint8_t *buffer,
			      uint16_t maxReadLength) override
	{
		if (clusterId != OnOff::Id) {
			return CHIP_ERROR_INVALID_ARGUMENT;
		}

		switch (attributeId) {
		case OnOff::Attributes::OnOff::Id:
			return CopyAttribute(&mOnOff, sizeof(mOnOff), buffer, maxReadLength);
		case OnOff::Attributes::GlobalSceneControl::Id: {
			const bool globalSceneControl = false;
			return CopyAttribute(&globalSceneControl, sizeof(globalSceneControl), buffer,
					     maxReadLength);
		}
		case OnOff::Attributes::FeatureMap::Id: {
			const uint32_t featureMap = 0;
			return CopyAttribute(&featureMap, sizeof(featureMap), buffer, maxReadLength);
		}
		case OnOff::Attributes::ClusterRevision::Id: {
			const uint16_t revision = 6;
			return CopyAttribute(&revision, sizeof(revision), buffer, maxReadLength);
		}
		default:
			return CHIP_ERROR_INVALID_ARGUMENT;
		}
	}

	CHIP_ERROR HandleWrite(ClusterId clusterId, AttributeId attributeId, uint8_t *buffer,
			       size_t size) override
	{
		if (clusterId == BridgedDeviceBasicInformation::Id &&
		    attributeId == BridgedDeviceBasicInformation::Attributes::NodeLabel::Id) {
			return HandleWriteDeviceBasicInformation(clusterId, attributeId, buffer, size);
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
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

private:
	bool mOnOff{ false };
};

class PlejdOnOffProvider final : public Nrf::BridgedDeviceDataProvider {
public:
	PlejdOnOffProvider()
		: BridgedDeviceDataProvider(Nrf::BridgeManager::HandleUpdate)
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
		ARG_UNUSED(clusterId);
		ARG_UNUSED(attributeId);
		ARG_UNUSED(buffer);
		return CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE;
	}

	void SetOnOff(bool on)
	{
		if (mOnOff == on) {
			return;
		}
		mOnOff = on;
		NotifyUpdateState(OnOff::Id, OnOff::Attributes::OnOff::Id, &mOnOff,
				  sizeof(mOnOff));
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

private:
	bool mOnOff{ false };
	bool mReachable{ true };
};

PlejdOnOffProvider *sProviders[kAddressCount]{};
Nrf::Matter::IdentifyCluster sIdentifyCluster(kAggregatorEndpointId, true);
bool sPlejdDiscoveryInitialized = false;
bool sMatterBleAdvertisingStarted = false;
bool sPlejdDiscoveryStarted = false;

struct OutputUpdate {
	uint8_t address;
	bool on;
	bool updateReachability;
	bool reachable;
};

void ApplyUpdate(intptr_t context)
{
	auto *update = reinterpret_cast<OutputUpdate *>(context);
	if (update->updateReachability) {
		for (auto *provider : sProviders) {
			if (provider != nullptr) {
				provider->SetReachable(update->reachable);
			}
		}
	} else if (sProviders[update->address] != nullptr) {
		sProviders[update->address]->SetOnOff(update->on);
	}

	chip::Platform::Delete(update);
}

int ScheduleUpdate(const OutputUpdate &update)
{
	auto *context = chip::Platform::New<OutputUpdate>(update);
	if (context == nullptr) {
		LOG_ERR("Matter state update allocation failed");
		return -ENOMEM;
	}

	CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
		ApplyUpdate, reinterpret_cast<intptr_t>(context));
	if (err != CHIP_NO_ERROR) {
		chip::Platform::Delete(context);
		LOG_ERR("Matter state update scheduling failed: %" CHIP_ERROR_FORMAT, err.Format());
		return -EIO;
	}
	return 0;
}

CHIP_ERROR AddMappedLights()
{
	const size_t deviceCount = plejd_device_map_count();
	if (deviceCount == 0 || deviceCount > Nrf::BridgeManager::kMaxBridgedDevices) {
		LOG_ERR("Mapped Plejd light count is invalid: %u", static_cast<unsigned int>(deviceCount));
		return CHIP_ERROR_INVALID_ARGUMENT;
	}

	for (size_t i = 0; i < deviceCount; ++i) {
		const auto *entry = plejd_device_map_at(i);
		if (entry == nullptr || entry->address == 0U || entry->name == nullptr ||
		    entry->name[0] == '\0' ||
		    sProviders[entry->address] != nullptr) {
			LOG_ERR("Invalid or duplicate Plejd output address at map index %u",
				static_cast<unsigned int>(i));
			return CHIP_ERROR_INVALID_ARGUMENT;
		}

		char uniqueId[Nrf::MatterBridgedDevice::kUniqueIDSize]{};
		char nodeLabel[Nrf::MatterBridgedDevice::kNodeLabelSize]{};
		std::snprintf(uniqueId, sizeof(uniqueId), "plejd-%02X", entry->address);
		std::snprintf(nodeLabel, sizeof(nodeLabel), "%s", entry->name);

		auto *device = chip::Platform::New<PlejdOnOffLight>(uniqueId, nodeLabel);
		auto *provider = chip::Platform::New<PlejdOnOffProvider>();
		if (device == nullptr || provider == nullptr || !device->IsReady()) {
			chip::Platform::Delete(device);
			chip::Platform::Delete(provider);
			return CHIP_ERROR_NO_MEMORY;
		}

		Nrf::MatterBridgedDevice *devices[] = { device };
		uint8_t pairIndexes[1]{};
		CHIP_ERROR err = Nrf::BridgeManager::Instance().AddBridgedDevices(
			devices, provider, 1, pairIndexes);
		if (err != CHIP_NO_ERROR) {
			LOG_ERR("Could not add Matter endpoint for Plejd address %u: %" CHIP_ERROR_FORMAT,
				entry->address, err.Format());
			return err;
		}

		sProviders[entry->address] = provider;
		provider->SetReachable(false);
		LOG_INF("Added read-only Matter light endpoint for %s (Plejd address %u)",
			nodeLabel, entry->address);
	}

	return CHIP_NO_ERROR;
}

int StartPlejdDiscoveryWhenReady()
{
	if (!sPlejdDiscoveryInitialized || sPlejdDiscoveryStarted) {
		return 0;
	}

	const bool commissioned =
		chip::Server::GetInstance().GetFabricTable().FabricCount() != 0;
	if (!commissioned && !sMatterBleAdvertisingStarted) {
		return 0;
	}

	const int err = plejd_discovery_start();
	if (err != 0) {
		LOG_ERR("Plejd discovery could not start after Matter BLE advertising: %d", err);
		return err;
	}

	sPlejdDiscoveryStarted = true;
	LOG_INF("Plejd discovery started after Matter BLE advertising");
	return 0;
}

void HandleMatterEvent(const chip::DeviceLayer::ChipDeviceEvent *event)
{
	if (event->Type == chip::DeviceLayer::DeviceEventType::kCHIPoBLEAdvertisingChange &&
	    event->CHIPoBLEAdvertisingChange.Result == chip::DeviceLayer::kActivity_Started) {
		sMatterBleAdvertisingStarted = true;
		(void)StartPlejdDiscoveryWhenReady();
	}
}

void MatterEventHandler(const chip::DeviceLayer::ChipDeviceEvent *event, intptr_t arg)
{
	Nrf::Matter::DefaultEventHandler(event, arg);
	HandleMatterEvent(event);
}

CHIP_ERROR PostServerInit()
{
	CHIP_ERROR err = Nrf::BridgeManager::Instance().Init(AddMappedLights);
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Matter bridge initialization failed: %" CHIP_ERROR_FORMAT, err.Format());
		return err;
	}

	int plejdErr = plejd_monitor_init();
	if (plejdErr != 0) {
		LOG_ERR("Plejd monitor initialization failed: %d", plejdErr);
		return CHIP_ERROR_INTERNAL;
	}

	plejdErr = plejd_discovery_init(plejd_monitor_connected, plejd_monitor_disconnected);
	if (plejdErr != 0) {
		LOG_ERR("Plejd discovery initialization failed: %d", plejdErr);
		return CHIP_ERROR_INTERNAL;
	}

	sPlejdDiscoveryInitialized = true;
	if (StartPlejdDiscoveryWhenReady() != 0) {
		return CHIP_ERROR_INTERNAL;
	}

	return CHIP_NO_ERROR;
}

} // namespace

extern "C" int plejd_matter_start(void)
{
	CHIP_ERROR err = Nrf::Matter::PrepareServer(
		Nrf::Matter::InitData{ .mEventHandler = MatterEventHandler,
				       .mPostServerInitClbk = PostServerInit });
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Matter server preparation failed: %" CHIP_ERROR_FORMAT, err.Format());
		return -EIO;
	}

	err = sIdentifyCluster.Init();
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Matter Identify cluster initialization failed: %" CHIP_ERROR_FORMAT,
			err.Format());
		return -EIO;
	}

	err = Nrf::Matter::StartServer();
	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Matter server start failed: %" CHIP_ERROR_FORMAT, err.Format());
		return -EIO;
	}

	while (true) {
		Nrf::DispatchNextTask();
	}
}

extern "C" void plejd_matter_update_output(uint8_t address, bool on)
{
	(void)ScheduleUpdate(OutputUpdate{ address, on, false, false });
}

extern "C" void plejd_matter_set_reachable(bool reachable)
{
	(void)ScheduleUpdate(OutputUpdate{ 0, false, true, reachable });
}
