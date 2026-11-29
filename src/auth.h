#pragma once

#include <stdint.h>

#include <zephyr/bluetooth/conn.h>

typedef void (*plejd_auth_complete_cb)(struct bt_conn *conn, int status);

int plejd_auth_start(struct bt_conn *conn, uint16_t auth_handle,
		     uint16_t ping_handle, plejd_auth_complete_cb complete);
void plejd_auth_cancel(struct bt_conn *conn);
