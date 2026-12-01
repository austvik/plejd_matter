#include <zephyr/device.h>

static int fake_wdt_init(const struct device *dev)
{
	(void)dev;
	return 0;
}

DEVICE_DT_DEFINE(DT_NODELABEL(fake_wdt), fake_wdt_init, NULL, NULL, NULL,
		 POST_KERNEL, 99, NULL);
