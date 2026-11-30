#include <zephyr/device.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/task_wdt/task_wdt.h>

#include "matter_bridge.h"
#include "watchdog.h"

LOG_MODULE_REGISTER(plejd_watchdog, LOG_LEVEL_INF);

#define WATCHDOG_TIMEOUT_MS 30000
#define HEARTBEAT_PERIOD_MS 5000

static const struct device *const hw_wdt = DEVICE_DT_GET(DT_ALIAS(watchdog0));
static struct k_work_delayable heartbeat_work;
static int workqueue_channel = -1;
static int matter_channel = -1;

static void heartbeat(struct k_work *work)
{
	(void)work;

	/* Both channels starve if the system work queue stops running; the Matter
	 * channel also starves if the Matter thread stops processing scheduled work.
	 */
	task_wdt_feed(workqueue_channel);
	plejd_matter_heartbeat();
	k_work_schedule(&heartbeat_work, K_MSEC(HEARTBEAT_PERIOD_MS));
}

void plejd_watchdog_matter_alive(void)
{
	if (matter_channel >= 0) {
		task_wdt_feed(matter_channel);
	}
}

int plejd_watchdog_start(void)
{
	if (!device_is_ready(hw_wdt)) {
		LOG_ERR("Hardware watchdog is not ready");
		return -ENODEV;
	}

	int err = task_wdt_init(hw_wdt);
	if (err) {
		LOG_ERR("Task watchdog initialization failed: %d", err);
		return err;
	}

	/* A NULL callback resets the SoC when a channel expires. */
	workqueue_channel = task_wdt_add(WATCHDOG_TIMEOUT_MS, NULL, NULL);
	matter_channel = task_wdt_add(WATCHDOG_TIMEOUT_MS, NULL, NULL);
	if (workqueue_channel < 0 || matter_channel < 0) {
		LOG_ERR("Task watchdog channel setup failed: %d %d",
			workqueue_channel, matter_channel);
		return -ENOMEM;
	}

	k_work_init_delayable(&heartbeat_work, heartbeat);
	k_work_schedule(&heartbeat_work, K_NO_WAIT);
	LOG_INF("Watchdog started, timeout %d ms", WATCHDOG_TIMEOUT_MS);
	return 0;
}
