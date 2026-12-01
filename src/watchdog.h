#pragma once

#include <zephyr/device.h>
#include <zephyr/kernel.h>

namespace Plejd {

class Watchdog {
public:
	static Watchdog &Instance();
	int Start();
	void MatterAlive();

private:
	friend struct WatchdogTestAccess;

	Watchdog() = default;
	Watchdog(const Watchdog &) = delete;
	Watchdog &operator=(const Watchdog &) = delete;

	static void HeartbeatCallback(struct k_work *work);
	void Heartbeat();

	static Watchdog sInstance;
	static const struct device *const sHardwareWatchdog;
	struct k_work_delayable mHeartbeatWork{};
	int mWorkqueueChannel{ -1 };
	int mMatterChannel{ -1 };
};

} // namespace Plejd
