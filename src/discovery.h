#pragma once

#include <stdint.h>

#include <zephyr/bluetooth/conn.h>

struct plejd_gatt_handles {
	uint16_t service_end;
	uint16_t lightlevel;
	uint16_t data;
	uint16_t lastdata;
	uint16_t auth;
	uint16_t ping;
};

typedef void (*plejd_discovery_ready_cb)(
	struct bt_conn *conn, const struct plejd_gatt_handles *handles);
typedef void (*plejd_discovery_disconnected_cb)(struct bt_conn *conn,
						 uint8_t reason);

#ifdef __cplusplus
extern "C" {
#endif

int plejd_discovery_init(plejd_discovery_ready_cb ready,
			 plejd_discovery_disconnected_cb disconnected);
int plejd_discovery_start(void);
void plejd_discovery_disconnect(struct bt_conn *conn);

#ifdef __cplusplus
}
#endif
