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
			    PlejdBridge::Auth::CompleteCallback complete, void *context);
void monitor_fake_auth_cancel(struct bt_conn *conn);
int monitor_fake_state_lightlevel(const uint8_t *data, uint16_t length);
int monitor_fake_state_lastdata(const uint8_t *decoded, uint16_t length,
				bool *button_event);
}

namespace PlejdBridge {
class MonitorTestDiscovery {
public:
	void Disconnect(struct bt_conn *conn) { monitor_fake_discovery_disconnect(conn); }
};

class MonitorTestAuth {
public:
	int Start(struct bt_conn *conn, uint16_t auth_handle, uint16_t ping_handle,
		  Auth::CompleteCallback complete, void *context)
	{
		return monitor_fake_auth_start(conn, auth_handle, ping_handle, complete, context);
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

static PlejdBridge::Monitor *testMonitor;
static PlejdBridge::Monitor *anotherMonitor;

int test_monitor_init(PlejdBridge::Crypto &crypto)
{
	static PlejdBridge::MonitorTestAuth auth;
	static PlejdBridge::MonitorTestDiscovery discovery;
	static PlejdBridge::Monitor monitor(crypto, auth, discovery);
	testMonitor = &monitor;
	return monitor.Init();
}

int test_monitor_init_another(PlejdBridge::Crypto &crypto)
{
	static PlejdBridge::MonitorTestAuth auth;
	static PlejdBridge::MonitorTestDiscovery discovery;
	static PlejdBridge::Monitor monitor(crypto, auth, discovery);
	anotherMonitor = &monitor;
	return monitor.Init();
}

namespace PlejdBridge {
struct MonitorTestAccess {
	static void Reset(Monitor &monitor)
	{
		k_work_cancel_delayable(&monitor.lightlevel_poll_work.value);
		k_work_cancel(&monitor.control_write_work.value);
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
} // namespace PlejdBridge

extern "C" void test_monitor_reset(void)
{
	PlejdBridge::MonitorTestAccess::Reset(*testMonitor);
}

void test_monitor_connect_another(bt_conn *conn, const PlejdBridge::GattHandles *handles)
{ anotherMonitor->Connected(conn, handles); }
void test_monitor_reset_another()
{ PlejdBridge::MonitorTestAccess::Reset(*anotherMonitor); }

void plejd_monitor_connected(bt_conn *conn, const PlejdBridge::GattHandles *handles)
{ testMonitor->Connected(conn, handles); }
void plejd_monitor_disconnected(bt_conn *conn, uint8_t reason)
{ testMonitor->Disconnected(conn, reason); }
int plejd_monitor_write_output(uint8_t address, bool on, bool setLevel, uint8_t level)
{ return testMonitor->WriteOutput(address, on, setLevel, level); }
int plejd_monitor_write_color_temperature(uint8_t address, uint16_t mireds)
{ return testMonitor->WriteColorTemperature(address, mireds); }
int plejd_monitor_write_thermostat_setpoint(uint8_t address, int16_t setpoint)
{ return testMonitor->WriteThermostatSetpoint(address, setpoint); }
int plejd_monitor_write_thermostat_mode(uint8_t address, uint8_t mode)
{ return testMonitor->WriteThermostatMode(address, mode); }
int plejd_monitor_activate_scene(uint8_t scene)
{ return testMonitor->ActivateScene(scene); }
