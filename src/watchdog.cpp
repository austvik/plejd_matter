#include <zephyr/device.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/task_wdt/task_wdt.h>

#include "matter/matter_bridge.h"
#include "watchdog.h"

LOG_MODULE_REGISTER(plejd_watchdog, LOG_LEVEL_INF);

#define WATCHDOG_TIMEOUT_MS 30000
#define HEARTBEAT_PERIOD_MS 5000

Plejd::Watchdog Plejd::Watchdog::sInstance;
const struct device *const Plejd::Watchdog::sHardwareWatchdog =
	DEVICE_DT_GET(DT_ALIAS(watchdog0));

Plejd::Watchdog &Plejd::Watchdog::Instance()
{
	return sInstance;
}

void Plejd::Watchdog::HeartbeatCallback(struct k_work *work)
{
	(void)work;
	Instance().Heartbeat();
}

void Plejd::Watchdog::Heartbeat()
{
	/* Both channels starve if the system work queue stops running; the Matter
	 * channel also starves if the Matter thread stops processing scheduled work.
	 */
	task_wdt_feed(mWorkqueueChannel);
	plejd_matter_heartbeat();
	k_work_schedule(&mHeartbeatWork, K_MSEC(HEARTBEAT_PERIOD_MS));
}

void Plejd::Watchdog::MatterAlive()
{
	if (mMatterChannel >= 0) {
		task_wdt_feed(mMatterChannel);
	}
}

int Plejd::Watchdog::Start()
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
	mWorkqueueChannel = task_wdt_add(WATCHDOG_TIMEOUT_MS, nullptr, nullptr);
	mMatterChannel = task_wdt_add(WATCHDOG_TIMEOUT_MS, nullptr, nullptr);
	if (mWorkqueueChannel < 0 || mMatterChannel < 0) {
		LOG_ERR("Task watchdog channel setup failed: %d %d",
			mWorkqueueChannel, mMatterChannel);
		return -ENOMEM;
	}

	k_work_init_delayable(&mHeartbeatWork, HeartbeatCallback);
	k_work_schedule(&mHeartbeatWork, K_NO_WAIT);
	LOG_INF("Watchdog started, timeout %d ms", WATCHDOG_TIMEOUT_MS);
	return 0;
}
