#include <errno.h>

#include <psa/crypto.h>
#include <zephyr/app_version.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "matter/matter_bridge.h"
#include "plejd/auth.h"
#include "plejd/crypto.h"
#include "plejd/monitor.h"
#include "watchdog.h"

LOG_MODULE_REGISTER(plejd_gateway, LOG_LEVEL_INF);

int main(void)
{
	LOG_INF("Plejd Matter gateway starting, version %s (%s)",
		APP_VERSION_STRING, STRINGIFY(APP_BUILD_VERSION));

	psa_status_t psa_err = psa_crypto_init();
	if (psa_err != PSA_SUCCESS) {
		LOG_ERR("PSA Crypto initialization failed: %d", psa_err);
		return -EIO;
	}
	static PlejdBridge::Crypto crypto;
	static PlejdBridge::Auth auth;
	static PlejdBridge::Discovery discovery;
	static PlejdBridge::Monitor monitor(crypto, auth, discovery);
	static PlejdBridge::Watchdog watchdog;
	if (crypto.Init()) {
		return -EIO;
	}

	int err = watchdog.Start();
	if (err) {
		LOG_ERR("Watchdog start failed: %d", err);
		return err;
	}

	err = plejd_matter_start(monitor, discovery);
	if (err) {
		LOG_ERR("Matter gateway stopped: %d", err);
		return err;
	}

	return 0;
}
