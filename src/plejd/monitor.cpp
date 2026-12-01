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
#include "../monitor.h"
#include "protocol.h"
#include "uuids.h"
#include "color_temperature.h"
#include "crypto.h"
#include "plejd_state.h"

LOG_MODULE_REGISTER(plejd_monitor, LOG_LEVEL_INF);

Plejd::Monitor *Plejd::Monitor::instance;

int plejd_monitor_write_output(uint8_t address, bool on, bool set_level, uint8_t level)
{
	return Plejd::Monitor::Get().WriteOutput(address, on, set_level, level);
}

int plejd_monitor_write_color_temperature(uint8_t address, uint16_t mireds)
{
	return Plejd::Monitor::Get().WriteColorTemperature(address, mireds);
}

int plejd_monitor_write_thermostat_setpoint(uint8_t address, int16_t setpoint_centi)
{
	return Plejd::Monitor::Get().WriteThermostatSetpoint(address, setpoint_centi);
}

int plejd_monitor_write_thermostat_mode(uint8_t address, uint8_t mode)
{
	return Plejd::Monitor::Get().WriteThermostatMode(address, mode);
}

int plejd_monitor_activate_scene(uint8_t scene_index)
{
	return Plejd::Monitor::Get().ActivateScene(scene_index);
}

void plejd_monitor_connected(struct bt_conn *conn, const Plejd::GattHandles *handles)
{
	Plejd::Monitor::Get().Connected(conn, handles);
}

void plejd_monitor_disconnected(struct bt_conn *conn, uint8_t reason)
{
	Plejd::Monitor::Get().Disconnected(conn, reason);
}

bool Plejd::Monitor::take_pending_control_request(ControlRequest *request)
{
	bool found = false;

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	for (uint16_t offset = 0; offset < kControlAddressCount;
	     offset++) {
		uint8_t address = (uint8_t)(next_control_address + offset);
		struct plejd_pending_control *pending =
			&pending_control_requests[address];

		if (!pending->valid) {
			continue;
		}

		request->address = address;
		request->on = pending->on;
		request->level = pending->level;
		request->color_temperature_mireds =
			pending->color_temperature_mireds;
		request->thermostat_setpoint_deci =
			pending->thermostat_setpoint_deci;
		request->thermostat_mode = pending->thermostat_mode;
		if (pending->set_level) {
			request->kind = ControlKind::kOutputWithLevel;
			pending->set_level = false;
		} else if (pending->set_color_temperature) {
			request->kind = ControlKind::kColorTemperature;
			pending->set_color_temperature = false;
		} else if (pending->set_thermostat_setpoint) {
			request->kind = ControlKind::kThermostatSetpoint;
			pending->set_thermostat_setpoint = false;
		} else if (pending->set_thermostat_mode) {
			request->kind = ControlKind::kThermostatMode;
			pending->set_thermostat_mode = false;
		} else {
			request->kind = ControlKind::kOutput;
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

bool Plejd::Monitor::take_pending_scene_request(ControlRequest *request)
{
	bool found = false;

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	for (uint16_t offset = 0; offset < kControlAddressCount;
	     offset++) {
		uint8_t scene_index = (uint8_t)(next_scene_index + offset);
		if (!pending_scene_requests[scene_index]) {
			continue;
		}

		pending_scene_requests[scene_index] = false;
		request->address = 0;
		request->scene_index = scene_index;
		request->kind = ControlKind::kScene;
		next_scene_index = (uint8_t)(scene_index + 1U);
		found = true;
		break;
	}
	k_mutex_unlock(&pending_control_mutex);

	return found;
}

void Plejd::Monitor::clear_pending_control_requests(void)
{
	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	for (auto &request : pending_control_requests) {
		request = {};
	}
	for (auto &request : pending_scene_requests) {
		request = false;
	}
	k_mutex_unlock(&pending_control_mutex);
}

void Plejd::Monitor::disconnect_current(void)
{
	mDiscovery.Disconnect(plejd_conn);
}

static const Plejd::DeviceMap::Device *find_device_by_address(uint8_t address)
{
	return Plejd::DeviceMap::FindDevice(address);
}

uint8_t Plejd::Monitor::lightlevel_notified(struct bt_conn *conn,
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

uint8_t Plejd::Monitor::lastdata_notified(struct bt_conn *conn,
				 struct bt_gatt_subscribe_params *params,
				 const void *data, uint16_t length)
{
	uint8_t decoded[Plejd::Protocol::kLastdataMaxLength];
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

	if (mCrypto.CryptLastdata(
		    bt_conn_get_dst(conn), static_cast<const uint8_t *>(data), length, decoded)) {
		return BT_GATT_ITER_CONTINUE;
	}

	(void)state.HandleLastdata(decoded, length, button_event);
	if (button_event && start_button_poll()) {
		LOG_ERR("Could not request the next Plejd button event");
	}

	return BT_GATT_ITER_CONTINUE;
}

void Plejd::Monitor::write_complete(struct bt_conn *conn, uint8_t err,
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

int Plejd::Monitor::start_lightlevel_poll(void)
{
	write_params = {
		.func = write_complete_cb,
		.handle = gatt_handles.lightlevel,
		.data = &lightlevel_poll_value,
		.length = sizeof(lightlevel_poll_value),
	};

	int err = bt_gatt_write(plejd_conn, &write_params);
	if (err) {
		LOG_ERR("Queuing Plejd light-level poll failed: %d", err);
	}
	return err;
}

void Plejd::Monitor::poll_lightlevels(struct k_work *work)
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
			K_MSEC(Plejd::Protocol::kStatePollIntervalMs));
}

void Plejd::Monitor::button_poll_complete(struct bt_conn *conn, uint8_t err,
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

int Plejd::Monitor::start_button_poll(void)
{
	if (plejd_conn == NULL || gatt_handles.data == 0U) {
		return -ENOTCONN;
	}

	if (button_poll_pending) {
		button_poll_again = true;
		return 0;
	}

	if (mCrypto.CryptLastdata(
		    bt_conn_get_dst(plejd_conn), button_poll_payload,
		    sizeof(button_poll_payload), encrypted_button_poll_payload)) {
		return -EIO;
	}

	button_write_params = {
		.func = button_poll_complete_cb,
		.handle = gatt_handles.data,
		.data = encrypted_button_poll_payload,
		.length = sizeof(encrypted_button_poll_payload),
	};
	button_poll_pending = true;

	int err = bt_gatt_write(plejd_conn, &button_write_params);
	if (err) {
		button_poll_pending = false;
		LOG_ERR("Queuing Plejd button event poll failed: %d", err);
	}

	return err;
}

void Plejd::Monitor::temperature_read_write_complete(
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

void Plejd::Monitor::start_next_temperature_read(void)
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
		temperature_read_payload[2] = Plejd::Protocol::kCmdTypeRead;
		const auto command =
			static_cast<uint16_t>(Plejd::Protocol::Command::kTunableWhiteTemperature);
		temperature_read_payload[3] =
			static_cast<uint8_t>(command >> 8);
		temperature_read_payload[4] =
			static_cast<uint8_t>(command);

		if (mCrypto.CryptLastdata(
			    bt_conn_get_dst(plejd_conn), temperature_read_payload,
			    sizeof(temperature_read_payload), encrypted_temperature_read_payload)) {
			LOG_ERR("Could not encrypt initial Plejd temperature query for address %u",
				device->address);
			continue;
		}

		temperature_read_write_params = {
			.func = temperature_read_write_complete_cb,
			.handle = gatt_handles.data,
			.data = encrypted_temperature_read_payload,
			.length = sizeof(encrypted_temperature_read_payload),
		};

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

void Plejd::Monitor::control_write_complete(struct bt_conn *conn, uint8_t err,
				   struct bt_gatt_write_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	control_write_pending = false;
	if (err) {
		if (active_control_request.kind == ControlKind::kScene) {
			LOG_ERR("Plejd scene trigger write failed: index=%u error=%u",
				active_control_request.scene_index, err);
		} else {
			LOG_ERR("Plejd output control write failed for address %u: %u",
				active_control_request.address, err);
		}
	} else if (active_control_request.kind == ControlKind::kScene) {
		LOG_INF("Plejd scene trigger write completed: index=%u",
			active_control_request.scene_index);
	} else if (active_control_request.kind == ControlKind::kColorTemperature) {
		LOG_INF("Plejd color temperature write completed: address %u "
			"mireds %u (%u K)",
			active_control_request.address,
			active_control_request.color_temperature_mireds,
			active_control_request.color_temperature_kelvin);
	} else if (active_control_request.kind == ControlKind::kThermostatSetpoint) {
		LOG_INF("Plejd thermostat setpoint write completed: address %u "
			"setpoint_deci=%d",
			active_control_request.address,
			active_control_request.thermostat_setpoint_deci);
	} else if (active_control_request.kind == ControlKind::kThermostatMode) {
		LOG_INF("Plejd thermostat mode write completed: address %u mode=%u",
			active_control_request.address,
			active_control_request.thermostat_mode);
	} else if (active_control_request.kind == ControlKind::kOutputWithLevel) {
		LOG_DBG("Plejd output control write completed: address %u on %u "
			"level %u (set_level 1)",
			active_control_request.address, active_control_request.on,
			active_control_request.level);
	} else {
		LOG_INF("Plejd output control write completed: address %u on %u "
			"level %u (set_level %u)",
			active_control_request.address, active_control_request.on,
			active_control_request.level,
			active_control_request.kind == ControlKind::kOutputWithLevel);
	}

	(void)k_work_submit(&control_write_work);
}

void Plejd::Monitor::process_control_write(struct k_work *work)
{
	ControlRequest request{};
	size_t length;

	ARG_UNUSED(work);

	if (control_write_pending ||
	    (!take_pending_scene_request(&request) &&
	     !take_pending_control_request(&request))) {
		return;
	}

	if (!monitor_active || plejd_conn == NULL || gatt_handles.data == 0U) {
		if (request.kind == ControlKind::kScene) {
			LOG_ERR("Dropping Plejd scene trigger while disconnected: index=%u",
				request.scene_index);
		} else {
			LOG_ERR("Dropping Plejd output control request while disconnected");
		}
		return;
	}

	active_control_request = request;
	if (request.kind == ControlKind::kScene) {
		control_write_payload[0] = 0x00;
		control_write_payload[1] = 0x01;
		control_write_payload[2] = 0x10;
		control_write_payload[3] = 0x00;
		control_write_payload[4] = static_cast<uint8_t>(Plejd::Protocol::Command::kScene);
		control_write_payload[5] = request.scene_index;
		length = 6U;
	} else if (request.kind == ControlKind::kColorTemperature) {
		const auto temperature = Plejd::ColorTemperature::FromMireds(
			request.color_temperature_mireds);
		if (!temperature) {
			LOG_ERR("Dropping unrepresentable Plejd color temperature: address %u mireds %u",
				request.address, request.color_temperature_mireds);
			(void)k_work_submit(&control_write_work);
			return;
		}
		uint16_t kelvin = temperature->ToKelvin();
		active_control_request.color_temperature_kelvin = kelvin;
		const auto command = static_cast<uint16_t>(Plejd::Protocol::Command::kOutputSet);

		control_write_payload[0] = request.address;
		control_write_payload[1] = 0x01;
		control_write_payload[2] = 0x10;
		control_write_payload[3] = static_cast<uint8_t>(command >> 8);
		control_write_payload[4] = static_cast<uint8_t>(command);
		control_write_payload[5] = Plejd::Protocol::kMinipkgSource;
		control_write_payload[6] = Plejd::Protocol::kMinipkgSourceManual;
		control_write_payload[7] =
			(uint8_t)(0x10U | Plejd::Protocol::kMinipkgWhitebalance);
		control_write_payload[8] =
			(uint8_t)(kelvin >> 8);
		control_write_payload[9] =
			(uint8_t)kelvin;
		length = 10U;
	} else if (request.kind == ControlKind::kThermostatSetpoint ||
		   request.kind == ControlKind::kThermostatMode) {
		const auto command = static_cast<uint16_t>(request.kind == ControlKind::kThermostatSetpoint ?
			Plejd::Protocol::Command::kThermostatSetpoint :
			Plejd::Protocol::Command::kThermostatMode);

		control_write_payload[0] = request.address;
		control_write_payload[1] = 0x01U;
		control_write_payload[2] = Plejd::Protocol::kCmdTypeWrite;
		control_write_payload[3] = (uint8_t)(command >> 8);
		control_write_payload[4] = (uint8_t)command;
		if (request.kind == ControlKind::kThermostatSetpoint) {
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
		control_write_payload[4] = request.kind == ControlKind::kOutputWithLevel ?
			static_cast<uint8_t>(Plejd::Protocol::Command::kGroupOutputStateAndLevel) :
			static_cast<uint8_t>(Plejd::Protocol::Command::kGroupOutputState);
		control_write_payload[5] = request.on ? 0x01 : 0x00;
		length = 6U;
	}
	if (request.kind == ControlKind::kOutputWithLevel) {
		control_write_payload[6] = request.level;
		control_write_payload[7] = request.level;
		length = 8U;
	}

	if (mCrypto.CryptLastdata(
		    bt_conn_get_dst(plejd_conn), control_write_payload, length,
		    encrypted_control_write_payload)) {
		if (request.kind == ControlKind::kScene) {
			LOG_ERR("Could not encrypt Plejd scene trigger: index=%u",
				request.scene_index);
		} else {
			LOG_ERR("Could not encrypt Plejd output control for address %u",
				request.address);
		}
		(void)k_work_submit(&control_write_work);
		return;
	}

	control_write_params = {
		.func = control_write_complete_cb,
		.handle = gatt_handles.data,
		.data = encrypted_control_write_payload,
		.length = static_cast<uint16_t>(length),
	};
	control_write_pending = true;

	int err = bt_gatt_write(plejd_conn, &control_write_params);
	if (err) {
		control_write_pending = false;
		if (request.kind == ControlKind::kScene) {
			LOG_ERR("Queuing Plejd scene trigger failed: index=%u error=%d",
				request.scene_index, err);
		} else {
			LOG_ERR("Queuing Plejd output control failed for address %u: %d",
				request.address, err);
		}
		(void)k_work_submit(&control_write_work);
	}
}

int Plejd::Monitor::WriteOutput(uint8_t address, bool on, bool set_level,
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

	k_mutex_lock(&pending_control_mutex, K_FOREVER);
	struct plejd_pending_control *pending =
		&pending_control_requests[address];
	pending->valid = true;
	pending->on = on;
	if (set_level) {
		pending->level = level;
		pending->set_level = true;
	}
	k_mutex_unlock(&pending_control_mutex);

	(void)k_work_submit(&control_write_work);
	return 0;
}

int Plejd::Monitor::WriteColorTemperature(uint8_t address, uint16_t mireds)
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
	if (!Plejd::ColorTemperature::FromMireds(mireds)) {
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

int Plejd::Monitor::WriteThermostatSetpoint(uint8_t address,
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

int Plejd::Monitor::WriteThermostatMode(uint8_t address, uint8_t mode)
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

int Plejd::Monitor::ActivateScene(uint8_t scene_index)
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

void Plejd::Monitor::subscribe_lightlevel(uint16_t ccc_handle)
{
	lightlevel_subscribe_params = {
		.notify = lightlevel_notified_cb,
		.subscribe = lightlevel_subscribed_cb,
		.value_handle = gatt_handles.lightlevel,
		.ccc_handle = ccc_handle,
		.value = BT_GATT_CCC_NOTIFY,
	};

	int err = bt_gatt_subscribe(plejd_conn, &lightlevel_subscribe_params);
	if (err) {
		LOG_ERR("Plejd light-level subscription request failed: %d", err);
		disconnect_current();
	}
}

void Plejd::Monitor::lastdata_subscribed(struct bt_conn *conn, uint8_t err,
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

void Plejd::Monitor::subscribe_lastdata(uint16_t ccc_handle)
{
	lastdata_subscribe_params = {
		.notify = lastdata_notified_cb,
		.subscribe = lastdata_subscribed_cb,
		.value_handle = gatt_handles.lastdata,
		.ccc_handle = ccc_handle,
		.value = BT_GATT_CCC_NOTIFY,
	};

	int err = bt_gatt_subscribe(plejd_conn, &lastdata_subscribe_params);
	if (err) {
		LOG_ERR("Plejd LastData subscription request failed: %d", err);
	}
}

uint8_t Plejd::Monitor::ccc_discovered(struct bt_conn *conn,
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

void Plejd::Monitor::start_lightlevel_subscription(void)
{
	discover_params = {
		.uuid = &Plejd::Uuids::kCcc.uuid,
		.func = ccc_discovered_cb,
		.start_handle = static_cast<uint16_t>(gatt_handles.lightlevel + 1U),
		.end_handle = gatt_handles.service_end,
		.type = BT_GATT_DISCOVER_DESCRIPTOR,
	};

	int err = bt_gatt_discover(plejd_conn, &discover_params);
	if (err) {
		LOG_ERR("Plejd CCC descriptor discovery failed: %d", err);
		disconnect_current();
	}
}

void Plejd::Monitor::start_lastdata_subscription(void)
{
	discovering_lastdata_ccc = true;
	discover_params = {
		.uuid = &Plejd::Uuids::kCcc.uuid,
		.func = ccc_discovered_cb,
		.start_handle = static_cast<uint16_t>(gatt_handles.lastdata + 1U),
		.end_handle = gatt_handles.service_end,
		.type = BT_GATT_DISCOVER_DESCRIPTOR,
	};

	int err = bt_gatt_discover(plejd_conn, &discover_params);
	if (err) {
		discovering_lastdata_ccc = false;
		LOG_ERR("Plejd LastData CCC descriptor discovery failed: %d", err);
	}
}

void Plejd::Monitor::lightlevel_subscribed(struct bt_conn *conn, uint8_t err,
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
			K_MSEC(Plejd::Protocol::kStatePollIntervalMs));
}

void Plejd::Monitor::authentication_complete(struct bt_conn *conn, int status)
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

void Plejd::Monitor::Connected(struct bt_conn *conn,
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

	if (mAuth.Start(plejd_conn, gatt_handles.auth,
					 gatt_handles.ping, authentication_complete_cb)) {
		disconnect_current();
	}
}

void Plejd::Monitor::Disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(reason);

	if (conn != plejd_conn) {
		return;
	}

	mAuth.Cancel(conn);
	monitor_active = false;
	clear_pending_control_requests();
	plejd_matter_set_reachable(false);
	k_work_cancel_delayable(&lightlevel_poll_work);
	button_poll_pending = false;
	button_poll_again = false;
	temperature_read_next_index = 0U;
	plejd_conn = NULL;
}

int Plejd::Monitor::Init(void)
{
	if (instance != nullptr) {
		return -EALREADY;
	}
	k_mutex_init(&pending_control_mutex);
	k_work_init_delayable(&lightlevel_poll_work, poll_lightlevels_cb);
	k_work_init(&control_write_work, process_control_write_cb);
	instance = this;
	return 0;
}
