/*
 * Builds monitor.c with its Bluetooth, discovery, auth and state dependencies
 * redirected to fakes that live in monitor_test.cpp, and exposes a reset for
 * its file-local state.
 */
#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>

#include "auth.h"
#include "device_map.h"
#include "discovery.h"
#include "matter_bridge.h"
#include "monitor.h"
#include "plejd.h"
#include "plejd_color_temperature.h"
#include "plejd_crypto.h"
#include "plejd_state.h"
#include "plejd_thermostat.h"

int monitor_fake_gatt_write(struct bt_conn *conn,
			    struct bt_gatt_write_params *params);
int monitor_fake_gatt_subscribe(struct bt_conn *conn,
				struct bt_gatt_subscribe_params *params);
int monitor_fake_gatt_discover(struct bt_conn *conn,
			       struct bt_gatt_discover_params *params);
const bt_addr_le_t *monitor_fake_conn_get_dst(const struct bt_conn *conn);
void monitor_fake_discovery_disconnect(struct bt_conn *conn);
int monitor_fake_auth_start(struct bt_conn *conn, uint16_t auth_handle,
			    uint16_t ping_handle,
			    plejd_auth_complete_cb complete);
void monitor_fake_auth_cancel(struct bt_conn *conn);
int monitor_fake_state_lightlevel(const uint8_t *data, uint16_t length);
int monitor_fake_state_lastdata(const uint8_t *decoded, uint16_t length,
				bool *button_event);

#define bt_gatt_write monitor_fake_gatt_write
#define bt_gatt_subscribe monitor_fake_gatt_subscribe
#define bt_gatt_discover monitor_fake_gatt_discover
#define bt_conn_get_dst monitor_fake_conn_get_dst
#define plejd_discovery_disconnect monitor_fake_discovery_disconnect
#define plejd_auth_start monitor_fake_auth_start
#define plejd_auth_cancel monitor_fake_auth_cancel
#define plejd_state_handle_lightlevel monitor_fake_state_lightlevel
#define plejd_state_handle_lastdata monitor_fake_state_lastdata

#include "monitor.c"

void test_monitor_reset(void)
{
	k_work_cancel_delayable(&lightlevel_poll_work);
	k_work_cancel(&control_write_work);
	memset(pending_control_requests, 0, sizeof(pending_control_requests));
	memset(pending_scene_requests, 0, sizeof(pending_scene_requests));
	memset(&gatt_handles, 0, sizeof(gatt_handles));
	memset(&active_control_request, 0, sizeof(active_control_request));
	plejd_conn = NULL;
	monitor_active = false;
	lastdata_subscription_started = false;
	discovering_lastdata_ccc = false;
	button_poll_pending = false;
	button_poll_again = false;
	control_write_pending = false;
	temperature_read_next_index = 0U;
	next_control_address = 0U;
	next_scene_index = 0U;
}
