#include <errno.h>

#include <psa/crypto.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/logging/log.h>

#include "discovery.h"
#include "monitor.h"
#include "plejd.h"

LOG_MODULE_REGISTER(plejd_gateway, LOG_LEVEL_INF);

int main(void)
{
	int err;

	LOG_INF("Plejd Matter gateway BLE state monitor starting");

	psa_status_t psa_err = psa_crypto_init();
	if (psa_err != PSA_SUCCESS) {
		LOG_ERR("PSA Crypto initialization failed: %d", psa_err);
		return -EIO;
	}
	if (plejd_crypto_init()) {
		return -EIO;
	}

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth initialization failed: %d", err);
		return err;
	}

	err = plejd_monitor_init();
	if (err) {
		LOG_ERR("Plejd monitor initialization failed: %d", err);
		return err;
	}

	err = plejd_discovery_init(plejd_monitor_connected,
				  plejd_monitor_disconnected);
	if (err) {
		LOG_ERR("Plejd discovery initialization failed: %d", err);
		return err;
	}

	err = plejd_discovery_start();
	if (err) {
		LOG_ERR("Plejd discovery could not start: %d", err);
		return err;
	}

	return 0;
}
