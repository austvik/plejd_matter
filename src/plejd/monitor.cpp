#include <errno.h>
#include <string.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "auth.h"
#include "device_map.h"
#include "discovery.h"
#include "matter/matter_bridge.h"
#include "monitor.h"
#include "plejd.h"
#include "uuids.h"
#include "plejd_color_temperature.h"
#include "crypto.h"
#include "plejd_state.h"

LOG_MODULE_REGISTER(plejd_monitor, LOG_LEVEL_INF);

#define PLEJD_CONTROL_ADDRESS_COUNT 256

struct plejd_control_request {
	uint8_t address;
	uint8_t level;
	uint8_t scene_index;
	uint16_t color_temperature_mireds;
	bool on;
	bool set_scene;
	bool set_level;
	bool set_color_temperature;
	bool set_thermostat_setpoint;
	bool set_thermostat_mode;
	int16_t thermostat_setpoint_deci;
	uint8_t thermostat_mode;
};

struct plejd_pending_control {
	uint8_t level;
	uint16_t color_temperature_mireds;
	bool on;
	bool set_level;
	bool set_color_temperature;
	bool set_thermostat_setpoint;
	bool set_thermostat_mode;
	int16_t thermostat_setpoint_deci;
	uint8_t thermostat_mode;
	bool valid;
};

namespace {

class Monitor {
public:
	static Monitor &Get() { return instance; }
	int WriteOutput(uint8_t address, bool on, bool set_level,
				       uint8_t level);
	int WriteColorTemperature(uint8_t address, uint16_t mireds);
	int WriteThermostatSetpoint(uint8_t address, int16_t setpoint_centi);
	int WriteThermostatMode(uint8_t address, uint8_t mode);
	int ActivateScene(uint8_t scene_index);
	void Connected(struct bt_conn *conn, const Plejd::GattHandles *handles);
	void Disconnected(struct bt_conn *conn, uint8_t reason);
	int Init();

private:
	friend struct MonitorTestAccess;
	bool take_pending_control_request(struct plejd_control_request *request);
	bool take_pending_scene_request(struct plejd_control_request *request);
	void clear_pending_control_requests();
	void disconnect_current();
	uint8_t lightlevel_notified(struct bt_conn *conn, struct bt_gatt_subscribe_params *params,
				    const void *data, uint16_t length);
	uint8_t lastdata_notified(struct bt_conn *conn, struct bt_gatt_subscribe_params *params,
				  const void *data, uint16_t length);
	void write_complete(struct bt_conn *conn, uint8_t err,
			    struct bt_gatt_write_params *params);
	int start_lightlevel_poll();
	void poll_lightlevels(struct k_work *work);
	void button_poll_complete(struct bt_conn *conn, uint8_t err,
				  struct bt_gatt_write_params *params);
	int start_button_poll();
	void temperature_read_write_complete(struct bt_conn *conn, uint8_t err,
					     struct bt_gatt_write_params *params);
	void start_next_temperature_read();
	void control_write_complete(struct bt_conn *conn, uint8_t err,
				    struct bt_gatt_write_params *params);
	void process_control_write(struct k_work *work);
	void subscribe_lightlevel(uint16_t ccc_handle);
	void lastdata_subscribed(struct bt_conn *conn, uint8_t err,
				 struct bt_gatt_subscribe_params *params);
	void subscribe_lastdata(uint16_t ccc_handle);
	uint8_t ccc_discovered(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			       struct bt_gatt_discover_params *params);
	void start_lightlevel_subscription();
	void start_lastdata_subscription();
	void lightlevel_subscribed(struct bt_conn *conn, uint8_t err,
				   struct bt_gatt_subscribe_params *params);
	void authentication_complete(struct bt_conn *conn, int status);

	static uint8_t lightlevel_notified_cb(struct bt_conn *conn,
		struct bt_gatt_subscribe_params *params, const void *data, uint16_t length)
	{ return Get().lightlevel_notified(conn, params, data, length); }
	static uint8_t lastdata_notified_cb(struct bt_conn *conn,
		struct bt_gatt_subscribe_params *params, const void *data, uint16_t length)
	{ return Get().lastdata_notified(conn, params, data, length); }
	static void write_complete_cb(struct bt_conn *conn, uint8_t err,
				      struct bt_gatt_write_params *params)
	{ Get().write_complete(conn, err, params); }
	static void poll_lightlevels_cb(struct k_work *work)
	{ Get().poll_lightlevels(work); }
	static void button_poll_complete_cb(struct bt_conn *conn, uint8_t err,
					    struct bt_gatt_write_params *params)
	{ Get().button_poll_complete(conn, err, params); }
	static void temperature_read_write_complete_cb(struct bt_conn *conn, uint8_t err,
						      struct bt_gatt_write_params *params)
	{ Get().temperature_read_write_complete(conn, err, params); }
	static void control_write_complete_cb(struct bt_conn *conn, uint8_t err,
					      struct bt_gatt_write_params *params)
	{ Get().control_write_complete(conn, err, params); }
	static void process_control_write_cb(struct k_work *work)
	{ Get().process_control_write(work); }
	static void lastdata_subscribed_cb(struct bt_conn *conn, uint8_t err,
					   struct bt_gatt_subscribe_params *params)
	{ Get().lastdata_subscribed(conn, err, params); }
	static uint8_t ccc_discovered_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
					 struct bt_gatt_discover_params *params)
	{ return Get().ccc_discovered(conn, attr, params); }
	static void lightlevel_subscribed_cb(struct bt_conn *conn, uint8_t err,
					     struct bt_gatt_subscribe_params *params)
	{ Get().lightlevel_subscribed(conn, err, params); }
	static void authentication_complete_cb(struct bt_conn *conn, int status)
	{ Get().authentication_complete(conn, status); }

	static Monitor instance;
	struct bt_conn *plejd_conn{};
	Plejd::GattHandles gatt_handles{};
	bool monitor_active{};
	struct k_work_delayable lightlevel_poll_work{};
	bool lastdata_subscription_started{};
	bool discovering_lastdata_ccc{};
	bool button_poll_pending{};
	bool button_poll_again{};
	struct bt_gatt_discover_params discover_params{};
	struct bt_gatt_write_params write_params{};
	struct bt_gatt_write_params button_write_params{};
	struct bt_gatt_write_params control_write_params{};
	struct bt_gatt_write_params temperature_read_write_params{};
	struct bt_gatt_subscribe_params lightlevel_subscribe_params{};
	struct bt_gatt_subscribe_params lastdata_subscribe_params{};
	uint8_t lightlevel_poll_value = 0x01;
	static constexpr uint8_t button_poll_payload[] = {
		0x00, 0x01, 0x10, 0x00, PLEJD_CMD_EVENT_PREPARE,
	};
	uint8_t encrypted_button_poll_payload[sizeof(button_poll_payload)]{};
	struct plejd_control_request active_control_request{};
	uint8_t control_write_payload[10]{};
	uint8_t encrypted_control_write_payload[sizeof(control_write_payload)]{};
	bool control_write_pending{};
	uint8_t temperature_read_payload[5]{};
	uint8_t encrypted_temperature_read_payload[sizeof(temperature_read_payload)]{};
	size_t temperature_read_next_index{};
	struct k_work control_write_work{};
	struct plejd_pending_control pending_control_requests[PLEJD_CONTROL_ADDRESS_COUNT]{};
	bool pending_scene_requests[PLEJD_CONTROL_ADDRESS_COUNT]{};
	struct k_mutex pending_control_mutex{};
	uint8_t next_control_address{};
	uint8_t next_scene_index{};
	Plejd::State state;
};

Monitor Monitor::instance;

} // namespace

int plejd_monitor_write_output(uint8_t address, bool on, bool set_level, uint8_t level)
{
	return Monitor::Get().WriteOutput(address, on, set_level, level);
}

int plejd_monitor_write_color_temperature(uint8_t address, uint16_t mireds)
{
	return Monitor::Get().WriteColorTemperature(address, mireds);
}

int plejd_monitor_write_thermostat_setpoint(uint8_t address, int16_t setpoint_centi)
{
	return Monitor::Get().WriteThermostatSetpoint(address, setpoint_centi);
}

int plejd_monitor_write_thermostat_mode(uint8_t address, uint8_t mode)
{
	return Monitor::Get().WriteThermostatMode(address, mode);
}

int plejd_monitor_activate_scene(uint8_t scene_index)
{
	return Monitor::Get().ActivateScene(scene_index);
}

void plejd_monitor_connected(struct bt_conn *conn, const Plejd::GattHandles *handles)
{
	Monitor::Get().Connected(conn, handles);
}

void plejd_monitor_disconnected(struct bt_conn *conn, uint8_t reason)
{
	Monitor::Get().Disconnected(conn, reason);
}

int plejd_monitor_init(void)
{
	return Monitor::Get().Init();
}

bool Monitor::take_pending_control_request(struct plejd_control_request *request)
{
	bool found = false;

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	for (uint16_t offset = 0; offset < PLEJD_CONTROL_ADDRESS_COUNT;
	     offset++) {
		uint8_t address = (uint8_t)(next_control_address + offset);
		struct plejd_pending_control *pending =
			&pending_control_requests[address];

		if (!pending->valid) {
			continue;
		}

		request->address = address;
		request->set_scene = false;
		request->on = pending->on;
		request->set_level = pending->set_level;
		request->set_color_temperature =
			!pending->set_level && pending->set_color_temperature;
		request->set_thermostat_setpoint =
			!pending->set_level && !request->set_color_temperature &&
			pending->set_thermostat_setpoint;
		request->set_thermostat_mode =
			!pending->set_level && !request->set_color_temperature &&
			!request->set_thermostat_setpoint &&
			pending->set_thermostat_mode;
		request->level = pending->level;
		request->color_temperature_mireds =
			pending->color_temperature_mireds;
		request->thermostat_setpoint_deci =
			pending->thermostat_setpoint_deci;
		request->thermostat_mode = pending->thermostat_mode;
		if (request->set_level) {
			pending->set_level = false;
		} else if (request->set_color_temperature) {
			pending->set_color_temperature = false;
		} else if (request->set_thermostat_setpoint) {
			pending->set_thermostat_setpoint = false;
		} else if (request->set_thermostat_mode) {
			pending->set_thermostat_mode = false;
		}
		pending->valid = pending->set_level ||
				 pending->set_color_temperature ||
				 pending->set_thermostat_setpoint ||
				 pending->set_thermostat_mode;
		next_control_address = (uint8_t)(address + 1U);
		found = true;
		break;
	}
	k_mutex_unlock(&pending_control_mutex);

	return found;
}

bool Monitor::take_pending_scene_request(struct plejd_control_request *request)
{
	bool found = false;

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	for (uint16_t offset = 0; offset < PLEJD_CONTROL_ADDRESS_COUNT;
	     offset++) {
		uint8_t scene_index = (uint8_t)(next_scene_index + offset);
		if (!pending_scene_requests[scene_index]) {
			continue;
		}

		pending_scene_requests[scene_index] = false;
		request->address = 0;
		request->scene_index = scene_index;
		request->set_scene = true;
		next_scene_index = (uint8_t)(scene_index + 1U);
		found = true;
		break;
	}
	k_mutex_unlock(&pending_control_mutex);

	return found;
}

void Monitor::clear_pending_control_requests(void)
{
	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	memset(pending_control_requests, 0, sizeof(pending_control_requests));
	memset(pending_scene_requests, 0, sizeof(pending_scene_requests));
	k_mutex_unlock(&pending_control_mutex);
}

void Monitor::disconnect_current(void)
{
	Plejd::Discovery::Instance().Disconnect(plejd_conn);
}

static const Plejd::DeviceMap::Device *find_device_by_address(uint8_t address)
{
	return Plejd::DeviceMap::FindDevice(address);
}

uint8_t Monitor::lightlevel_notified(struct bt_conn *conn,
				   struct bt_gatt_subscribe_params *params,
				   const void *data, uint16_t length)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (data == NULL) {
		LOG_WRN("Plejd light-level notification subscription ended");
		return BT_GATT_ITER_STOP;
	}

	(void)state.HandleLightlevel(static_cast<const uint8_t *>(data), length);
	return BT_GATT_ITER_CONTINUE;
}

uint8_t Monitor::lastdata_notified(struct bt_conn *conn,
				 struct bt_gatt_subscribe_params *params,
				 const void *data, uint16_t length)
{
	uint8_t decoded[PLEJD_LASTDATA_MAX_LEN];
	bool button_event;

	ARG_UNUSED(params);

	if (data == NULL) {
		LOG_WRN("Plejd LastData notification subscription ended");
		return BT_GATT_ITER_STOP;
	}

	if (length < 5U || length > sizeof(decoded)) {
		LOG_WRN("Unexpected Plejd LastData notification length: %u", length);
		return BT_GATT_ITER_CONTINUE;
	}

	if (Plejd::Crypto::Instance().CryptLastdata(
		    bt_conn_get_dst(conn), static_cast<const uint8_t *>(data), length, decoded)) {
		return BT_GATT_ITER_CONTINUE;
	}

	(void)state.HandleLastdata(decoded, length, button_event);
	if (button_event && start_button_poll()) {
		LOG_ERR("Could not request the next Plejd button event");
	}

	return BT_GATT_ITER_CONTINUE;
}

void Monitor::write_complete(struct bt_conn *conn, uint8_t err,
			   struct bt_gatt_write_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (err) {
		LOG_ERR("Plejd light-level poll write failed: %u", err);
		disconnect_current();
		return;
	}

	LOG_DBG("Plejd light-level poll requested");
	if (!lastdata_subscription_started) {
		lastdata_subscription_started = true;
		start_lastdata_subscription();
	}
}

int Monitor::start_lightlevel_poll(void)
{
	memset(&write_params, 0, sizeof(write_params));
	write_params.func = write_complete_cb;
	write_params.handle = gatt_handles.lightlevel;
	write_params.data = &lightlevel_poll_value;
	write_params.length = sizeof(lightlevel_poll_value);

	int err = bt_gatt_write(plejd_conn, &write_params);
	if (err) {
		LOG_ERR("Queuing Plejd light-level poll failed: %d", err);
	}
	return err;
}

void Monitor::poll_lightlevels(struct k_work *work)
{
	ARG_UNUSED(work);

	if (!monitor_active || plejd_conn == NULL) {
		return;
	}

	if (start_lightlevel_poll()) {
		disconnect_current();
		return;
	}

	k_work_schedule(&lightlevel_poll_work,
			K_MSEC(PLEJD_STATE_POLL_INTERVAL_MS));
}

void Monitor::button_poll_complete(struct bt_conn *conn, uint8_t err,
				 struct bt_gatt_write_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	button_poll_pending = false;
	if (err) {
		LOG_ERR("Plejd button event poll failed: %u", err);
	} else {
		LOG_DBG("Plejd button event poll requested");
	}

	if (button_poll_again) {
		button_poll_again = false;
		if (start_button_poll()) {
			LOG_ERR("Could not request the next Plejd button event");
		}
	}
}

int Monitor::start_button_poll(void)
{
	if (plejd_conn == NULL || gatt_handles.data == 0U) {
		return -ENOTCONN;
	}

	if (button_poll_pending) {
		button_poll_again = true;
		return 0;
	}

	if (Plejd::Crypto::Instance().CryptLastdata(
		    bt_conn_get_dst(plejd_conn), button_poll_payload,
		    sizeof(button_poll_payload), encrypted_button_poll_payload)) {
		return -EIO;
	}

	memset(&button_write_params, 0, sizeof(button_write_params));
	button_write_params.func = button_poll_complete_cb;
	button_write_params.handle = gatt_handles.data;
	button_write_params.data = encrypted_button_poll_payload;
	button_write_params.length = sizeof(encrypted_button_poll_payload);
	button_poll_pending = true;

	int err = bt_gatt_write(plejd_conn, &button_write_params);
	if (err) {
		button_poll_pending = false;
		LOG_ERR("Queuing Plejd button event poll failed: %d", err);
	}

	return err;
}

void Monitor::temperature_read_write_complete(
	struct bt_conn *conn, uint8_t err,
	struct bt_gatt_write_params *params)
{
	ARG_UNUSED(params);

	if (conn != plejd_conn || !monitor_active) {
		return;
	}

	if (err) {
		LOG_WRN("Plejd initial temperature query write failed for address %u: %u",
			temperature_read_payload[0], err);
	} else {
		LOG_INF("Plejd initial temperature query sent for address %u",
			temperature_read_payload[0]);
	}
	start_next_temperature_read();
}

void Monitor::start_next_temperature_read(void)
{
	while (monitor_active && plejd_conn != NULL &&
	       temperature_read_next_index < Plejd::DeviceMap::DeviceCount()) {
		const Plejd::DeviceMap::Device *device =
			Plejd::DeviceMap::DeviceAt(temperature_read_next_index++);

		if (device == NULL || device->tunable_white == 0U) {
			continue;
		}

		temperature_read_payload[0] = device->address;
		temperature_read_payload[1] = 0x01U;
		temperature_read_payload[2] = PLEJD_CMD_TYPE_READ;
		temperature_read_payload[3] =
			(uint8_t)(PLEJD_CMD_TUNABLE_WHITE_TEMPERATURE >> 8);
		temperature_read_payload[4] =
			(uint8_t)PLEJD_CMD_TUNABLE_WHITE_TEMPERATURE;

		if (Plejd::Crypto::Instance().CryptLastdata(
			    bt_conn_get_dst(plejd_conn), temperature_read_payload,
			    sizeof(temperature_read_payload), encrypted_temperature_read_payload)) {
			LOG_ERR("Could not encrypt initial Plejd temperature query for address %u",
				device->address);
			continue;
		}

		memset(&temperature_read_write_params, 0,
		       sizeof(temperature_read_write_params));
		temperature_read_write_params.func =
			temperature_read_write_complete_cb;
		temperature_read_write_params.handle = gatt_handles.data;
		temperature_read_write_params.data =
			encrypted_temperature_read_payload;
		temperature_read_write_params.length =
			sizeof(encrypted_temperature_read_payload);

		int err = bt_gatt_write(plejd_conn,
					&temperature_read_write_params);
		if (err) {
			LOG_WRN("Queuing initial Plejd temperature query failed for address %u: %d",
				device->address, err);
			continue;
		}

		LOG_INF("Requesting initial Plejd color temperature for address %u",
			device->address);
		return;
	}

	if (monitor_active && plejd_conn != NULL && start_button_poll()) {
		LOG_ERR("Could not request Plejd button events");
	}
}

void Monitor::control_write_complete(struct bt_conn *conn, uint8_t err,
				   struct bt_gatt_write_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	control_write_pending = false;
	if (err) {
		if (active_control_request.set_scene) {
			LOG_ERR("Plejd scene trigger write failed: index=%u error=%u",
				active_control_request.scene_index, err);
		} else {
			LOG_ERR("Plejd output control write failed for address %u: %u",
				active_control_request.address, err);
		}
	} else if (active_control_request.set_scene) {
		LOG_INF("Plejd scene trigger write completed: index=%u",
			active_control_request.scene_index);
	} else if (active_control_request.set_color_temperature) {
		LOG_INF("Plejd color temperature write completed: address %u "
			"mireds %u (%u K)",
			active_control_request.address,
			active_control_request.color_temperature_mireds,
			plejd_mireds_to_kelvin(
				active_control_request.color_temperature_mireds));
	} else if (active_control_request.set_thermostat_setpoint) {
		LOG_INF("Plejd thermostat setpoint write completed: address %u "
			"setpoint_deci=%d",
			active_control_request.address,
			active_control_request.thermostat_setpoint_deci);
	} else if (active_control_request.set_thermostat_mode) {
		LOG_INF("Plejd thermostat mode write completed: address %u mode=%u",
			active_control_request.address,
			active_control_request.thermostat_mode);
	} else {
		LOG_INF("Plejd output control write completed: address %u on %u "
			"level %u (set_level %u)",
			active_control_request.address, active_control_request.on,
			active_control_request.level,
			active_control_request.set_level);
	}

	(void)k_work_submit(&control_write_work);
}

void Monitor::process_control_write(struct k_work *work)
{
	struct plejd_control_request request = { 0 };
	size_t length;

	ARG_UNUSED(work);

	if (control_write_pending ||
	    (!take_pending_scene_request(&request) &&
	     !take_pending_control_request(&request))) {
		return;
	}

	if (!monitor_active || plejd_conn == NULL || gatt_handles.data == 0U) {
		if (request.set_scene) {
			LOG_ERR("Dropping Plejd scene trigger while disconnected: index=%u",
				request.scene_index);
		} else {
			LOG_ERR("Dropping Plejd output control request while disconnected");
		}
		return;
	}

	active_control_request = request;
	if (request.set_scene) {
		control_write_payload[0] = 0x00;
		control_write_payload[1] = 0x01;
		control_write_payload[2] = 0x10;
		control_write_payload[3] = 0x00;
		control_write_payload[4] = (uint8_t)PLEJD_CMD_SCENE;
		control_write_payload[5] = request.scene_index;
		length = 6U;
	} else if (request.set_color_temperature) {
		uint16_t kelvin =
			plejd_mireds_to_kelvin(request.color_temperature_mireds);

		control_write_payload[0] = request.address;
		control_write_payload[1] = 0x01;
		control_write_payload[2] = 0x10;
		control_write_payload[3] = (uint8_t)(PLEJD_CMD_OUTPUT_SET >> 8);
		control_write_payload[4] = (uint8_t)PLEJD_CMD_OUTPUT_SET;
		control_write_payload[5] = PLEJD_MINIPKG_SOURCE;
		control_write_payload[6] = PLEJD_MINIPKG_SOURCE_MANUAL;
		control_write_payload[7] =
			(uint8_t)(0x10U | PLEJD_MINIPKG_WHITEBALANCE);
		control_write_payload[8] =
			(uint8_t)(kelvin >> 8);
		control_write_payload[9] =
			(uint8_t)kelvin;
		length = 10U;
	} else if (request.set_thermostat_setpoint ||
		   request.set_thermostat_mode) {
		uint16_t command = request.set_thermostat_setpoint ?
			PLEJD_CMD_THERMOSTAT_SETPOINT :
			PLEJD_CMD_THERMOSTAT_MODE;

		control_write_payload[0] = request.address;
		control_write_payload[1] = 0x01U;
		control_write_payload[2] = PLEJD_CMD_TYPE_WRITE;
		control_write_payload[3] = (uint8_t)(command >> 8);
		control_write_payload[4] = (uint8_t)command;
		if (request.set_thermostat_setpoint) {
			uint16_t setpoint =
				(uint16_t)request.thermostat_setpoint_deci;
			control_write_payload[5] = (uint8_t)setpoint;
			control_write_payload[6] = (uint8_t)(setpoint >> 8);
			length = 7U;
		} else {
			control_write_payload[5] = request.thermostat_mode;
			length = 6U;
		}
	} else {
		control_write_payload[0] = request.address;
		control_write_payload[1] = 0x01;
		control_write_payload[2] = 0x10;
		control_write_payload[3] = 0x00;
		control_write_payload[4] = request.set_level ?
			(uint8_t)PLEJD_CMD_GROUP_OUTPUT_STATE_AND_LEVEL :
			(uint8_t)PLEJD_CMD_GROUP_OUTPUT_STATE;
		control_write_payload[5] = request.on ? 0x01 : 0x00;
		length = 6U;
	}
	if (request.set_level && !request.set_color_temperature) {
		control_write_payload[6] = request.level;
		control_write_payload[7] = request.level;
		length = 8U;
	}

	if (Plejd::Crypto::Instance().CryptLastdata(
		    bt_conn_get_dst(plejd_conn), control_write_payload, length,
		    encrypted_control_write_payload)) {
		if (request.set_scene) {
			LOG_ERR("Could not encrypt Plejd scene trigger: index=%u",
				request.scene_index);
		} else {
			LOG_ERR("Could not encrypt Plejd output control for address %u",
				request.address);
		}
		(void)k_work_submit(&control_write_work);
		return;
	}

	memset(&control_write_params, 0, sizeof(control_write_params));
	control_write_params.func = control_write_complete_cb;
	control_write_params.handle = gatt_handles.data;
	control_write_params.data = encrypted_control_write_payload;
	control_write_params.length = (uint16_t)length;
	control_write_pending = true;

	int err = bt_gatt_write(plejd_conn, &control_write_params);
	if (err) {
		control_write_pending = false;
		if (request.set_scene) {
			LOG_ERR("Queuing Plejd scene trigger failed: index=%u error=%d",
				request.scene_index, err);
		} else {
			LOG_ERR("Queuing Plejd output control failed for address %u: %d",
				request.address, err);
		}
		(void)k_work_submit(&control_write_work);
	}
}

int Monitor::WriteOutput(uint8_t address, bool on, bool set_level,
			       uint8_t level)
{
	const Plejd::DeviceMap::Device *device =
		find_device_by_address(address);
	if (device == NULL) {
		return -ENOENT;
	}
	if (set_level && device->dimmable == 0U) {
		return -ENOTSUP;
	}
	if (!monitor_active || plejd_conn == NULL || gatt_handles.data == 0U) {
		return -ENOTCONN;
	}

	plejd_control_request request{};
	request.address = address;
	request.level = level;
	request.on = on;
	request.set_level = set_level;

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	struct plejd_pending_control *pending =
		&pending_control_requests[address];
	pending->valid = true;
	pending->on = request.on;
	if (request.set_level) {
		pending->level = request.level;
		pending->set_level = true;
	}
	k_mutex_unlock(&pending_control_mutex);

	(void)k_work_submit(&control_write_work);
	return 0;
}

int Monitor::WriteColorTemperature(uint8_t address, uint16_t mireds)
{
	const Plejd::DeviceMap::Device *device =
		find_device_by_address(address);

	if (device == NULL) {
		return -ENOENT;
	}
	if (device->tunable_white == 0U) {
		return -ENOTSUP;
	}
	if (mireds < device->color_temp_min_mireds ||
	    mireds > device->color_temp_max_mireds) {
		return -EINVAL;
	}
	if (!monitor_active || plejd_conn == NULL || gatt_handles.data == 0U) {
		return -ENOTCONN;
	}

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	struct plejd_pending_control *pending =
		&pending_control_requests[address];
	pending->valid = true;
	pending->color_temperature_mireds = mireds;
	pending->set_color_temperature = true;
	k_mutex_unlock(&pending_control_mutex);

	(void)k_work_submit(&control_write_work);
	return 0;
}

int Monitor::WriteThermostatSetpoint(uint8_t address,
					    int16_t setpoint_centi)
{
	const Plejd::DeviceMap::Device *device =
		find_device_by_address(address);

	if (device == NULL) {
		return -ENOENT;
	}
	if (device->thermostat == 0U) {
		return -ENOTSUP;
	}
	if (setpoint_centi < device->min_heat_setpoint_centi ||
	    setpoint_centi > device->max_heat_setpoint_centi) {
		return -EINVAL;
	}
	if (!monitor_active || plejd_conn == NULL || gatt_handles.data == 0U) {
		return -ENOTCONN;
	}

	int16_t setpoint_deci = setpoint_centi >= 0 ?
		(int16_t)((setpoint_centi + 5) / 10) :
		(int16_t)((setpoint_centi - 5) / 10);
	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	struct plejd_pending_control *pending =
		&pending_control_requests[address];
	pending->valid = true;
	pending->thermostat_setpoint_deci = setpoint_deci;
	pending->set_thermostat_setpoint = true;
	k_mutex_unlock(&pending_control_mutex);

	(void)k_work_submit(&control_write_work);
	return 0;
}

int Monitor::WriteThermostatMode(uint8_t address, uint8_t mode)
{
	const Plejd::DeviceMap::Device *device =
		find_device_by_address(address);

	if (device == NULL) {
		return -ENOENT;
	}
	if (device->thermostat == 0U) {
		return -ENOTSUP;
	}
	if (mode != 0U && mode != 7U) {
		return -EINVAL;
	}
	if (!monitor_active || plejd_conn == NULL || gatt_handles.data == 0U) {
		return -ENOTCONN;
	}

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	struct plejd_pending_control *pending =
		&pending_control_requests[address];
	pending->valid = true;
	pending->thermostat_mode = mode;
	pending->set_thermostat_mode = true;
	k_mutex_unlock(&pending_control_mutex);

	(void)k_work_submit(&control_write_work);
	return 0;
}

int Monitor::ActivateScene(uint8_t scene_index)
{
	if (Plejd::DeviceMap::FindScene(scene_index) == NULL) {
		return -ENOENT;
	}
	if (!monitor_active || plejd_conn == NULL || gatt_handles.data == 0U) {
		return -ENOTCONN;
	}

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	pending_scene_requests[scene_index] = true;
	k_mutex_unlock(&pending_control_mutex);

	LOG_INF("Queuing Plejd scene trigger: index=%u", scene_index);
	(void)k_work_submit(&control_write_work);
	return 0;
}

void Monitor::subscribe_lightlevel(uint16_t ccc_handle)
{
	memset(&lightlevel_subscribe_params, 0,
	       sizeof(lightlevel_subscribe_params));
	lightlevel_subscribe_params.notify = lightlevel_notified_cb;
	lightlevel_subscribe_params.subscribe = lightlevel_subscribed_cb;
	lightlevel_subscribe_params.value_handle = gatt_handles.lightlevel;
	lightlevel_subscribe_params.ccc_handle = ccc_handle;
	lightlevel_subscribe_params.value = BT_GATT_CCC_NOTIFY;

	int err = bt_gatt_subscribe(plejd_conn, &lightlevel_subscribe_params);
	if (err) {
		LOG_ERR("Plejd light-level subscription request failed: %d", err);
		disconnect_current();
	}
}

void Monitor::lastdata_subscribed(struct bt_conn *conn, uint8_t err,
				struct bt_gatt_subscribe_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (err) {
		LOG_ERR("Plejd LastData subscription failed: %u", err);
		return;
	}

	LOG_INF("Subscribed to Plejd LastData notifications");
	temperature_read_next_index = 0U;
	start_next_temperature_read();
}

void Monitor::subscribe_lastdata(uint16_t ccc_handle)
{
	memset(&lastdata_subscribe_params, 0, sizeof(lastdata_subscribe_params));
	lastdata_subscribe_params.notify = lastdata_notified_cb;
	lastdata_subscribe_params.subscribe = lastdata_subscribed_cb;
	lastdata_subscribe_params.value_handle = gatt_handles.lastdata;
	lastdata_subscribe_params.ccc_handle = ccc_handle;
	lastdata_subscribe_params.value = BT_GATT_CCC_NOTIFY;

	int err = bt_gatt_subscribe(plejd_conn, &lastdata_subscribe_params);
	if (err) {
		LOG_ERR("Plejd LastData subscription request failed: %d", err);
	}
}

uint8_t Monitor::ccc_discovered(struct bt_conn *conn,
			      const struct bt_gatt_attr *attr,
			      struct bt_gatt_discover_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (attr == NULL) {
		if (discovering_lastdata_ccc) {
			discovering_lastdata_ccc = false;
			LOG_ERR("Plejd LastData CCC descriptor not found");
		} else {
			LOG_ERR("Plejd light-level CCC descriptor not found");
			disconnect_current();
		}
		return BT_GATT_ITER_STOP;
	}

	if (discovering_lastdata_ccc) {
		discovering_lastdata_ccc = false;
		LOG_INF("Plejd LastData CCC descriptor found");
		subscribe_lastdata(attr->handle);
	} else {
		LOG_INF("Plejd light-level CCC descriptor found");
		subscribe_lightlevel(attr->handle);
	}
	return BT_GATT_ITER_STOP;
}

void Monitor::start_lightlevel_subscription(void)
{
	memset(&discover_params, 0, sizeof(discover_params));
	discover_params.uuid = &Plejd::Uuids::kCcc.uuid;
	discover_params.func = ccc_discovered_cb;
	discover_params.start_handle = gatt_handles.lightlevel + 1U;
	discover_params.end_handle = gatt_handles.service_end;
	discover_params.type = BT_GATT_DISCOVER_DESCRIPTOR;

	int err = bt_gatt_discover(plejd_conn, &discover_params);
	if (err) {
		LOG_ERR("Plejd CCC descriptor discovery failed: %d", err);
		disconnect_current();
	}
}

void Monitor::start_lastdata_subscription(void)
{
	discovering_lastdata_ccc = true;
	memset(&discover_params, 0, sizeof(discover_params));
	discover_params.uuid = &Plejd::Uuids::kCcc.uuid;
	discover_params.func = ccc_discovered_cb;
	discover_params.start_handle = gatt_handles.lastdata + 1U;
	discover_params.end_handle = gatt_handles.service_end;
	discover_params.type = BT_GATT_DISCOVER_DESCRIPTOR;

	int err = bt_gatt_discover(plejd_conn, &discover_params);
	if (err) {
		discovering_lastdata_ccc = false;
		LOG_ERR("Plejd LastData CCC descriptor discovery failed: %d", err);
	}
}

void Monitor::lightlevel_subscribed(struct bt_conn *conn, uint8_t err,
				  struct bt_gatt_subscribe_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (err) {
		LOG_ERR("Plejd light-level subscription failed: %u", err);
		disconnect_current();
		return;
	}

	monitor_active = true;
	plejd_matter_set_reachable(true);
	LOG_INF("Subscribed to Plejd light-level notifications");
	if (start_lightlevel_poll()) {
		LOG_WRN("Keeping Plejd connection; light-level poll will retry");
	}
	k_work_schedule(&lightlevel_poll_work,
			K_MSEC(PLEJD_STATE_POLL_INTERVAL_MS));
}

void Monitor::authentication_complete(struct bt_conn *conn, int status)
{
	if (conn != plejd_conn) {
		return;
	}
	if (status) {
		LOG_ERR("Plejd GATT authentication failed: %d", status);
		disconnect_current();
		return;
	}

	start_lightlevel_subscription();
}

void Monitor::Connected(struct bt_conn *conn,
			const Plejd::GattHandles *handles)
{
	plejd_conn = conn;
	gatt_handles = *handles;
	lastdata_subscription_started = false;
	discovering_lastdata_ccc = false;
	button_poll_pending = false;
	button_poll_again = false;
	temperature_read_next_index = 0U;
	monitor_active = false;

	if (Plejd::Auth::Instance().Start(plejd_conn, gatt_handles.auth,
					 gatt_handles.ping, authentication_complete_cb)) {
		disconnect_current();
	}
}

void Monitor::Disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(reason);

	if (conn != plejd_conn) {
		return;
	}

	Plejd::Auth::Instance().Cancel(conn);
	monitor_active = false;
	clear_pending_control_requests();
	plejd_matter_set_reachable(false);
	k_work_cancel_delayable(&lightlevel_poll_work);
	button_poll_pending = false;
	button_poll_again = false;
	temperature_read_next_index = 0U;
	plejd_conn = NULL;
}

int Monitor::Init(void)
{
	k_mutex_init(&pending_control_mutex);
	k_work_init_delayable(&lightlevel_poll_work, poll_lightlevels_cb);
	k_work_init(&control_write_work, process_control_write_cb);
	return 0;
}
