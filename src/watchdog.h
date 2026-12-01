#pragma once

#include <zephyr/device.h>
#include <zephyr/kernel.h>

namespace PlejdBridge {

class Watchdog {
public:
	Watchdog() = default;
	Watchdog(const Watchdog &) = delete;
	Watchdog &operator=(const Watchdog &) = delete;
	[[nodiscard]] int Start();
	void MatterAlive();

private:
	friend struct WatchdogTestAccess;

	static void HeartbeatCallback(struct k_work *work);
	void Heartbeat();

	static constexpr uint32_t kTimeoutMs = 30'000;
	static constexpr uint32_t kHeartbeatPeriodMs = 5000;
	static const struct device *const sHardwareWatchdog;
	struct k_work_delayable mHeartbeatWork{};
	int mWorkqueueChannel{ -1 };
	int mMatterChannel{ -1 };
};

} // namespace PlejdBridge
