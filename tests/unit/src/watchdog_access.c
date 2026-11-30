/*
 * Builds watchdog.c with a placeholder watchdog device, and lets the tests
 * reset its file-local state between cases.
 */
#include "watchdog.c"

static int fake_wdt_init(const struct device *dev)
{
	(void)dev;
	return 0;
}

DEVICE_DT_DEFINE(DT_NODELABEL(fake_wdt), fake_wdt_init, NULL, NULL, NULL,
		 POST_KERNEL, 99, NULL);

void test_watchdog_reset(void)
{
	struct k_work_sync sync;

	k_work_cancel_delayable_sync(&heartbeat_work, &sync);
	workqueue_channel = -1;
	matter_channel = -1;
}

void test_watchdog_set_device_ready(bool ready)
{
	hw_wdt->state->init_res = ready ? 0 : 1;
	hw_wdt->state->initialized = ready;
}
