#pragma once

#include <stdint.h>

#include <zephyr/bluetooth/conn.h>

#include "discovery.h"

int plejd_monitor_init(void);
void plejd_monitor_connected(struct bt_conn *conn,
			     const struct plejd_gatt_handles *handles);
void plejd_monitor_disconnected(struct bt_conn *conn, uint8_t reason);
