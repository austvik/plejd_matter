#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(plejd_gateway, LOG_LEVEL_INF);

int main(void)
{
	while (1) {
		LOG_INF("Plejd Matter gateway heartbeat");
		k_sleep(K_SECONDS(2));
	}
}
