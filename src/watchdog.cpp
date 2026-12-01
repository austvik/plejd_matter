#include <zephyr/device.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/task_wdt/task_wdt.h>

#include "matter/matter_bridge.h"
#include "watchdog.h"

LOG_MODULE_REGISTER(plejd_watchdog, LOG_LEVEL_INF);

const struct device *const PlejdBridge::Watchdog::sHardwareWatchdog =
	DEVICE_DT_GET(DT_ALIAS(watchdog0));

void PlejdBridge::Watchdog::HeartbeatCallback(struct k_work *work)
{
	auto *delayable = k_work_delayable_from_work(work);
	CONTAINER_OF(delayable, Watchdog, mHeartbeatWork)->Heartbeat();
}

void PlejdBridge::Watchdog::Heartbeat()
{
	/* Both channels starve if the system work queue stops running; the Matter
	 * channel also starves if the Matter thread stops processing scheduled work.
	 */
	task_wdt_feed(mWorkqueueChannel);
	plejd_matter_heartbeat(*this);
	k_work_schedule(&mHeartbeatWork, K_MSEC(kHeartbeatPeriodMs));
}

void PlejdBridge::Watchdog::MatterAlive()
{
	if (mMatterChannel >= 0) {
		task_wdt_feed(mMatterChannel);
	}
}

int PlejdBridge::Watchdog::Start()
{
	if (!device_is_ready(sHardwareWatchdog)) {
		LOG_ERR("Hardware watchdog is not ready");
		return -ENODEV;
	}

	int err = task_wdt_init(sHardwareWatchdog);
	if (err) {
		LOG_ERR("Task watchdog initialization failed: %d", err);
		return err;
	}

	/* A null callback resets the SoC when a channel expires. */
	mWorkqueueChannel = task_wdt_add(kTimeoutMs, nullptr, nullptr);
	mMatterChannel = task_wdt_add(kTimeoutMs, nullptr, nullptr);
	if (mWorkqueueChannel < 0 || mMatterChannel < 0) {
		LOG_ERR("Task watchdog channel setup failed: %d %d",
			mWorkqueueChannel, mMatterChannel);
		return -ENOMEM;
	}

	k_work_init_delayable(&mHeartbeatWork, HeartbeatCallback);
	k_work_schedule(&mHeartbeatWork, K_NO_WAIT);
	LOG_INF("Watchdog started, timeout %u ms", kTimeoutMs);
	return 0;
}
