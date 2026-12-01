#pragma once

#include <lib/core/CHIPError.h>
#include <zephyr/logging/log.h>

#include "monitor.h"
#include "plejd/discovery.h"

namespace PlejdMatter {

template <typename Monitor, typename Discovery>
class Startup {
public:
	using BridgeInit = CHIP_ERROR (*)();
	using IsCommissioned = bool (*)();

	Startup(Monitor &monitor, Discovery &discovery, BridgeInit bridgeInit,
		IsCommissioned isCommissioned)
		: mMonitor(monitor), mDiscovery(discovery), mBridgeInit(bridgeInit),
		  mIsCommissioned(isCommissioned) {}

	CHIP_ERROR Init()
	{
		CHIP_ERROR err = mBridgeInit();
		if (err != CHIP_NO_ERROR) {
			LOG_ERR("Matter bridge initialization failed: %" CHIP_ERROR_FORMAT, err.Format());
			return err;
		}

		int plejdErr = mMonitor.Init();
		if (plejdErr != 0) {
			LOG_ERR("Plejd monitor initialization failed: %d", plejdErr);
			return CHIP_ERROR_INTERNAL;
		}
		plejdErr = mDiscovery.Init(
			[](void *context, bt_conn *conn, const PlejdBridge::GattHandles *handles) {
				static_cast<Monitor *>(context)->Connected(conn, handles);
			},
			[](void *context, bt_conn *conn, uint8_t reason) {
				static_cast<Monitor *>(context)->Disconnected(conn, reason);
			},
			&mMonitor);
		if (plejdErr != 0) {
			LOG_ERR("Plejd discovery initialization failed: %d", plejdErr);
			return CHIP_ERROR_INTERNAL;
		}

		mDiscoveryInitialized = true;
		return StartDiscoveryWhenReady() == 0 ? CHIP_NO_ERROR : CHIP_ERROR_INTERNAL;
	}

	void AdvertisingStarted()
	{
		mBleAdvertisingStarted = true;
		(void)StartDiscoveryWhenReady();
	}

	Monitor &GetMonitor() const { return mMonitor; }

private:
	int StartDiscoveryWhenReady()
	{
		if (!mDiscoveryInitialized || mDiscoveryStarted) {
			return 0;
		}
		if (!mIsCommissioned() && !mBleAdvertisingStarted) {
			return 0;
		}

		const int err = mDiscovery.Start();
		if (err != 0) {
			LOG_ERR("Plejd discovery could not start after Matter BLE advertising: %d", err);
			return err;
		}
		mDiscoveryStarted = true;
		LOG_INF("Plejd discovery started after Matter BLE advertising");
		return 0;
	}

	Monitor &mMonitor;
	Discovery &mDiscovery;
	BridgeInit mBridgeInit;
	IsCommissioned mIsCommissioned;
	bool mDiscoveryInitialized{};
	bool mBleAdvertisingStarted{};
	bool mDiscoveryStarted{};
};

} // namespace PlejdMatter
