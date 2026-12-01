/*
 * Builds monitor.cpp with its Bluetooth, discovery, auth and state dependencies
 * redirected to fakes that live in monitor_test.cpp, and exposes a reset for
 * its file-local state.
 */
#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>

#include "plejd/auth.h"
#include "device_map.h"
#include "plejd/discovery.h"
#include "matter/matter_bridge.h"
#include "monitor.h"
#include "plejd/protocol.h"
#include "plejd/color_temperature.h"
#include "plejd/crypto.h"
#include "plejd/plejd_state.h"

extern "C" {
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
			    Plejd::Auth::CompleteCallback complete);
void monitor_fake_auth_cancel(struct bt_conn *conn);
int monitor_fake_state_lightlevel(const uint8_t *data, uint16_t length);
int monitor_fake_state_lastdata(const uint8_t *decoded, uint16_t length,
				bool *button_event);
}

namespace Plejd {
class MonitorTestDiscovery {
public:
	void Disconnect(struct bt_conn *conn) { monitor_fake_discovery_disconnect(conn); }
};

class MonitorTestAuth {
public:
	int Start(struct bt_conn *conn, uint16_t auth_handle, uint16_t ping_handle,
		  Auth::CompleteCallback complete)
	{
		return monitor_fake_auth_start(conn, auth_handle, ping_handle, complete);
	}
	void Cancel(struct bt_conn *conn) { monitor_fake_auth_cancel(conn); }
};

class MonitorTestState {
public:
	int HandleLightlevel(const uint8_t *data, uint16_t length)
	{
		return monitor_fake_state_lightlevel(data, length);
	}
	int HandleLastdata(const uint8_t *data, uint16_t length, bool &button_event)
	{
		return monitor_fake_state_lastdata(data, length, &button_event);
	}
};
}

#define bt_gatt_write monitor_fake_gatt_write
#define bt_gatt_subscribe monitor_fake_gatt_subscribe
#define bt_gatt_discover monitor_fake_gatt_discover
#define bt_conn_get_dst monitor_fake_conn_get_dst
#define Discovery MonitorTestDiscovery
#define Auth MonitorTestAuth
#define State MonitorTestState

#include "plejd/monitor.cpp"

#undef Discovery
#undef Auth
#undef State

int test_monitor_init(Plejd::Crypto &crypto)
{
	static Plejd::MonitorTestAuth auth;
	static Plejd::MonitorTestDiscovery discovery;
	static Plejd::Monitor monitor(crypto, auth, discovery);
	return monitor.Init();
}

int test_monitor_init_another(Plejd::Crypto &crypto)
{
	static Plejd::MonitorTestAuth auth;
	static Plejd::MonitorTestDiscovery discovery;
	static Plejd::Monitor monitor(crypto, auth, discovery);
	return monitor.Init();
}

namespace Plejd {
struct MonitorTestAccess {
	static void Reset()
	{
		auto &monitor = Monitor::Get();
		k_work_cancel_delayable(&monitor.lightlevel_poll_work);
		k_work_cancel(&monitor.control_write_work);
		memset(monitor.pending_control_requests, 0, sizeof(monitor.pending_control_requests));
		memset(monitor.pending_scene_requests, 0, sizeof(monitor.pending_scene_requests));
		memset(&monitor.gatt_handles, 0, sizeof(monitor.gatt_handles));
		memset(&monitor.active_control_request, 0, sizeof(monitor.active_control_request));
		monitor.plejd_conn = nullptr;
		monitor.monitor_active = false;
		monitor.lastdata_subscription_started = false;
		monitor.discovering_lastdata_ccc = false;
		monitor.button_poll_pending = false;
		monitor.button_poll_again = false;
		monitor.control_write_pending = false;
		monitor.temperature_read_next_index = 0U;
		monitor.next_control_address = 0U;
		monitor.next_scene_index = 0U;
	}
};
} // namespace Plejd

extern "C" void test_monitor_reset(void)
{
	Plejd::MonitorTestAccess::Reset();
}
