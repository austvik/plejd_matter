/*
 * Builds discovery.c and exposes its
 * file-local state and Bluetooth callbacks to the C++ tests.
 */
#include "discovery.c"

void test_discovery_reset(void)
{
	memset(discovered_devices, 0, sizeof(discovered_devices));
	discovered_device_count = 0;
	discovery_limit_logged = false;
	default_conn = NULL;
	memset(&discover_params, 0, sizeof(discover_params));
	memset(&gatt_handles, 0, sizeof(gatt_handles));
	ready_callback = NULL;
	disconnected_callback = NULL;
}

void test_conn_connected(struct bt_conn *conn, uint8_t err)
{
	bt_conn_cb_conn_callbacks.connected(conn, err);
}

void test_conn_disconnected(struct bt_conn *conn, uint8_t reason)
{
	bt_conn_cb_conn_callbacks.disconnected(conn, reason);
}
