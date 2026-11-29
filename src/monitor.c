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
#include "matter_bridge.h"
#include "monitor.h"
#include "plejd.h"

LOG_MODULE_REGISTER(plejd_monitor, LOG_LEVEL_INF);

#define MAX_TRACKED_BUTTONS 32
#define PLEJD_CONTROL_QUEUE_DEPTH 8

struct plejd_control_request {
	uint8_t address;
	uint8_t level;
	bool on;
	bool set_level;
};

static struct bt_conn *plejd_conn;
static struct plejd_gatt_handles gatt_handles;
static bool monitor_active;
static struct k_work_delayable lightlevel_poll_work;
static bool lightlevel_state_known[256];
static bool lightlevel_state_on[256];
static bool lightlevel_dim_known[256];
static uint16_t lightlevel_state_dim[256];

struct tracked_button {
	uint8_t address;
	uint8_t button;
	int64_t last_press_ms;
	bool in_use;
};

static struct tracked_button tracked_buttons[MAX_TRACKED_BUTTONS];
static bool lastdata_subscription_started;
static bool discovering_lastdata_ccc;
static bool button_poll_pending;
static bool button_poll_again;
static struct bt_gatt_discover_params discover_params;
static struct bt_gatt_write_params write_params;
static struct bt_gatt_write_params button_write_params;
static struct bt_gatt_write_params control_write_params;
static struct bt_gatt_subscribe_params lightlevel_subscribe_params;
static struct bt_gatt_subscribe_params lastdata_subscribe_params;
static uint8_t lightlevel_poll_value = 0x01;
static const uint8_t button_poll_payload[] = {
	0x00, 0x01, 0x10, 0x00, PLEJD_CMD_EVENT_PREPARE,
};
static uint8_t encrypted_button_poll_payload[sizeof(button_poll_payload)];
static struct plejd_control_request active_control_request;
static uint8_t control_write_payload[8];
static uint8_t encrypted_control_write_payload[sizeof(control_write_payload)];
static bool control_write_pending;
static struct k_work control_write_work;
K_MSGQ_DEFINE(control_write_queue, sizeof(struct plejd_control_request),
	      PLEJD_CONTROL_QUEUE_DEPTH, 4);

static void disconnect_current(void);
static void start_lightlevel_subscription(void);
static void start_lastdata_subscription(void);
static void poll_lightlevels(struct k_work *work);
static int start_button_poll(void);
static void process_control_write(struct k_work *work);
static void lightlevel_subscribed(struct bt_conn *conn, uint8_t err,
				  struct bt_gatt_subscribe_params *params);

static void disconnect_current(void)
{
	plejd_discovery_disconnect(plejd_conn);
}

static const struct plejd_device_map_entry *find_device_by_address(uint8_t address)
{
	return plejd_device_map_find(address);
}

static void log_plejd_state(uint8_t address, bool on, bool dim_available,
			    uint16_t dim, const char *source, const char *change)
{
	const struct plejd_device_map_entry *device =
		find_device_by_address(address);

	if (device != NULL && dim_available) {
		LOG_INF("Plejd state %s source=%s room=\"%s\" device=\"%s\" address=%u state=%s dim_raw=%u",
			change, source, device->room, device->name, address,
			on ? "on" : "off", dim);
	} else if (device != NULL) {
		LOG_INF("Plejd state %s source=%s room=\"%s\" device=\"%s\" address=%u state=%s",
			change, source, device->room, device->name, address,
			on ? "on" : "off");
	} else if (dim_available) {
		LOG_INF("Plejd state %s source=%s address=%u state=%s dim_raw=%u (unmapped)",
			change, source, address, on ? "on" : "off", dim);
	} else {
		LOG_INF("Plejd state %s source=%s address=%u state=%s (unmapped)",
			change, source, address, on ? "on" : "off");
	}
}

static uint8_t plejd_dim_to_matter_level(uint16_t dim)
{
	uint8_t level = (uint8_t)(dim >> 8);

	return level > 254U ? 254U : level;
}

static void report_output_state(uint8_t address, bool on, bool dim_available,
				uint16_t dim, const char *source)
{
	bool known = lightlevel_state_known[address];
	bool changed = !known || lightlevel_state_on[address] != on;
	const struct plejd_device_map_entry *device =
		find_device_by_address(address);
	bool level_changed = dim_available &&
		(!lightlevel_dim_known[address] ||
		 lightlevel_state_dim[address] != dim);

	if (!changed && !level_changed) {
		return;
	}

	lightlevel_state_known[address] = true;
	lightlevel_state_on[address] = on;
	if (dim_available) {
		lightlevel_dim_known[address] = true;
		lightlevel_state_dim[address] = dim;
	}
	plejd_matter_update_output(address, on,
				   plejd_dim_to_matter_level(dim),
				   dim_available && device != NULL &&
					   device->dimmable != 0U);
	log_plejd_state(address, on, lightlevel_dim_known[address],
			lightlevel_state_dim[address], source,
			known ? "changed" : "initial");
}

static bool button_was_double_clicked(uint8_t address, uint8_t button)
{
	int64_t now = k_uptime_get();
	struct tracked_button *empty_slot = NULL;

	for (size_t i = 0; i < ARRAY_SIZE(tracked_buttons); i++) {
		struct tracked_button *tracked = &tracked_buttons[i];

		if (!tracked->in_use) {
			if (empty_slot == NULL) {
				empty_slot = tracked;
			}
			continue;
		}

		if (tracked->address == address && tracked->button == button) {
			bool double_click =
				now - tracked->last_press_ms <=
				PLEJD_DOUBLE_CLICK_WINDOW_MS;

			tracked->last_press_ms = now;
			return double_click;
		}
	}

	if (empty_slot != NULL) {
		empty_slot->in_use = true;
		empty_slot->address = address;
		empty_slot->button = button;
		empty_slot->last_press_ms = now;
	}

	return false;
}

static uint8_t lightlevel_notified(struct bt_conn *conn,
				   struct bt_gatt_subscribe_params *params,
				   const void *data, uint16_t length)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (data == NULL) {
		LOG_WRN("Plejd light-level notification subscription ended");
		return BT_GATT_ITER_STOP;
	}

	if (length == 0U || length % PLEJD_LIGHTLEVEL_RECORD_SIZE != 0U) {
		LOG_WRN("Unexpected light-level notification length: %u", length);
		return BT_GATT_ITER_CONTINUE;
	}

	const uint8_t *bytes = data;
	for (size_t offset = 0; offset < length;
	     offset += PLEJD_LIGHTLEVEL_RECORD_SIZE) {
		uint8_t address = bytes[offset];
		bool on = bytes[offset + 1U] != 0U;
		uint16_t dim = (uint16_t)bytes[offset + 5U] |
			       ((uint16_t)bytes[offset + 6U] << 8);
		bool known = lightlevel_state_known[address];
		bool changed = known &&
			       (lightlevel_state_on[address] != on ||
				!lightlevel_dim_known[address] ||
				lightlevel_state_dim[address] != dim);
		const struct plejd_device_map_entry *device =
			find_device_by_address(address);

		if (known && !changed) {
			continue;
		}

		lightlevel_state_known[address] = true;
		lightlevel_state_on[address] = on;
		lightlevel_dim_known[address] = true;
		lightlevel_state_dim[address] = dim;
		plejd_matter_update_output(
			address, on, plejd_dim_to_matter_level(dim),
			device != NULL && device->dimmable != 0U);
		log_plejd_state(address, on, true, dim, "lightlevel",
				changed ? "changed" : "initial");
	}

	return BT_GATT_ITER_CONTINUE;
}

static uint8_t lastdata_notified(struct bt_conn *conn,
				 struct bt_gatt_subscribe_params *params,
				 const void *data, uint16_t length)
{
	uint8_t decoded[PLEJD_LASTDATA_MAX_LEN];

	ARG_UNUSED(params);

	if (data == NULL) {
		LOG_WRN("Plejd LastData notification subscription ended");
		return BT_GATT_ITER_STOP;
	}

	if (length < 5U || length > sizeof(decoded)) {
		LOG_WRN("Unexpected Plejd LastData notification length: %u", length);
		return BT_GATT_ITER_CONTINUE;
	}

	if (plejd_crypt_lastdata(bt_conn_get_dst(conn), data, length, decoded)) {
		return BT_GATT_ITER_CONTINUE;
	}

	if (decoded[1] != 0x01U) {
		LOG_WRN("Unexpected Plejd LastData protocol version: %u",
			decoded[1]);
		return BT_GATT_ITER_CONTINUE;
	}

	uint16_t command = ((uint16_t)decoded[3] << 8) | decoded[4];
	LOG_DBG("Plejd LastData address=%u command=0x%04x",
		decoded[0], command);
	if (command == PLEJD_CMD_EVENT_FIRED) {
		if (length < 7U) {
			LOG_WRN("Short Plejd button event: %u bytes", length);
			return BT_GATT_ITER_CONTINUE;
		}

		uint8_t address = decoded[5];
		uint8_t button = decoded[6];
		bool released = length >= 8U && decoded[length - 1U] == 0U;

		LOG_INF("Plejd button event address=%u button=%u action=%s",
			address, button, released ? "release" : "press");
		if (!released && button_was_double_clicked(address, button)) {
			LOG_INF("Plejd button event address=%u button=%u action=double_click",
				address, button);
		}

		if (start_button_poll()) {
			LOG_ERR("Could not request the next Plejd button event");
		}
		return BT_GATT_ITER_CONTINUE;
	}

	if (command == PLEJD_CMD_GROUP_OUTPUT_STATE ||
	    command == PLEJD_CMD_GROUP_OUTPUT_STATE_AND_LEVEL ||
	    command == PLEJD_CMD_OUTPUT_STATE_AND_LEVEL) {
		if (length < 6U) {
			LOG_WRN("Short Plejd output-state event: %u bytes", length);
			return BT_GATT_ITER_CONTINUE;
		}

		uint8_t address = decoded[0];
		bool on = decoded[5] != 0U;
		bool dim_available =
			command != PLEJD_CMD_GROUP_OUTPUT_STATE && length >= 8U;
		uint16_t dim = dim_available ?
			(uint16_t)decoded[7] << 8 : 0U;

		if (address == 0U) {
			for (size_t i = 0; i < plejd_device_map_count(); i++) {
				const struct plejd_device_map_entry *device =
					plejd_device_map_at(i);

				report_output_state(device->address, on,
						    dim_available, dim,
						    "lastdata");
			}
		} else {
			report_output_state(address, on, dim_available, dim,
					    "lastdata");
		}
	}

	return BT_GATT_ITER_CONTINUE;
}

static void write_complete(struct bt_conn *conn, uint8_t err,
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

static int start_lightlevel_poll(void)
{
	memset(&write_params, 0, sizeof(write_params));
	write_params.func = write_complete;
	write_params.handle = gatt_handles.lightlevel;
	write_params.data = &lightlevel_poll_value;
	write_params.length = sizeof(lightlevel_poll_value);

	int err = bt_gatt_write(plejd_conn, &write_params);
	if (err) {
		LOG_ERR("Queuing Plejd light-level poll failed: %d", err);
	}
	return err;
}

static void poll_lightlevels(struct k_work *work)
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

static void button_poll_complete(struct bt_conn *conn, uint8_t err,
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

static int start_button_poll(void)
{
	if (plejd_conn == NULL || gatt_handles.data == 0U) {
		return -ENOTCONN;
	}

	if (button_poll_pending) {
		button_poll_again = true;
		return 0;
	}

	if (plejd_crypt_lastdata(bt_conn_get_dst(plejd_conn),
				 button_poll_payload,
				 sizeof(button_poll_payload),
				 encrypted_button_poll_payload)) {
		return -EIO;
	}

	memset(&button_write_params, 0, sizeof(button_write_params));
	button_write_params.func = button_poll_complete;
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

static void control_write_complete(struct bt_conn *conn, uint8_t err,
				   struct bt_gatt_write_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	control_write_pending = false;
	if (err) {
		LOG_ERR("Plejd output control write failed for address %u: %u",
			active_control_request.address, err);
	} else {
		LOG_INF("Plejd output control write completed: address %u on %u "
			"level %u (set_level %u)",
			active_control_request.address, active_control_request.on,
			active_control_request.level,
			active_control_request.set_level);
	}

	(void)k_work_submit(&control_write_work);
}

static void process_control_write(struct k_work *work)
{
	struct plejd_control_request request;
	size_t length;

	ARG_UNUSED(work);

	if (control_write_pending ||
	    k_msgq_get(&control_write_queue, &request, K_NO_WAIT) != 0) {
		return;
	}

	if (!monitor_active || plejd_conn == NULL || gatt_handles.data == 0U) {
		LOG_ERR("Dropping Plejd output control request while disconnected");
		return;
	}

	active_control_request = request;
	control_write_payload[0] = request.address;
	control_write_payload[1] = 0x01;
	control_write_payload[2] = 0x10;
	control_write_payload[3] = 0x00;
	control_write_payload[4] = request.set_level ?
		(uint8_t)PLEJD_CMD_GROUP_OUTPUT_STATE_AND_LEVEL :
		(uint8_t)PLEJD_CMD_GROUP_OUTPUT_STATE;
	control_write_payload[5] = request.on ? 0x01 : 0x00;
	length = 6U;
	if (request.set_level) {
		control_write_payload[6] = request.level;
		control_write_payload[7] = request.level;
		length = 8U;
	}

	if (plejd_crypt_lastdata(bt_conn_get_dst(plejd_conn),
				 control_write_payload, length,
				 encrypted_control_write_payload)) {
		LOG_ERR("Could not encrypt Plejd output control for address %u",
			request.address);
		(void)k_work_submit(&control_write_work);
		return;
	}

	memset(&control_write_params, 0, sizeof(control_write_params));
	control_write_params.func = control_write_complete;
	control_write_params.handle = gatt_handles.data;
	control_write_params.data = encrypted_control_write_payload;
	control_write_params.length = (uint16_t)length;
	control_write_pending = true;

	int err = bt_gatt_write(plejd_conn, &control_write_params);
	if (err) {
		control_write_pending = false;
		LOG_ERR("Queuing Plejd output control failed for address %u: %d",
			request.address, err);
		(void)k_work_submit(&control_write_work);
	}
}

int plejd_monitor_write_output(uint8_t address, bool on, bool set_level,
			       uint8_t level)
{
	const struct plejd_device_map_entry *device =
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

	struct plejd_control_request request = {
		.address = address,
		.level = level,
		.on = on,
		.set_level = set_level,
	};
	int err = k_msgq_put(&control_write_queue, &request, K_NO_WAIT);
	if (err != 0) {
		LOG_ERR("Plejd output control queue is full");
		return -ENOBUFS;
	}

	(void)k_work_submit(&control_write_work);
	return 0;
}

static void subscribe_lightlevel(uint16_t ccc_handle)
{
	memset(&lightlevel_subscribe_params, 0,
	       sizeof(lightlevel_subscribe_params));
	lightlevel_subscribe_params.notify = lightlevel_notified;
	lightlevel_subscribe_params.subscribe = lightlevel_subscribed;
	lightlevel_subscribe_params.value_handle = gatt_handles.lightlevel;
	lightlevel_subscribe_params.ccc_handle = ccc_handle;
	lightlevel_subscribe_params.value = BT_GATT_CCC_NOTIFY;

	int err = bt_gatt_subscribe(plejd_conn, &lightlevel_subscribe_params);
	if (err) {
		LOG_ERR("Plejd light-level subscription request failed: %d", err);
		disconnect_current();
	}
}

static void lastdata_subscribed(struct bt_conn *conn, uint8_t err,
				struct bt_gatt_subscribe_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (err) {
		LOG_ERR("Plejd LastData subscription failed: %u", err);
		return;
	}

	LOG_INF("Subscribed to Plejd LastData notifications");
	if (start_button_poll()) {
		LOG_ERR("Could not request Plejd button events");
	}
}

static void subscribe_lastdata(uint16_t ccc_handle)
{
	memset(&lastdata_subscribe_params, 0, sizeof(lastdata_subscribe_params));
	lastdata_subscribe_params.notify = lastdata_notified;
	lastdata_subscribe_params.subscribe = lastdata_subscribed;
	lastdata_subscribe_params.value_handle = gatt_handles.lastdata;
	lastdata_subscribe_params.ccc_handle = ccc_handle;
	lastdata_subscribe_params.value = BT_GATT_CCC_NOTIFY;

	int err = bt_gatt_subscribe(plejd_conn, &lastdata_subscribe_params);
	if (err) {
		LOG_ERR("Plejd LastData subscription request failed: %d", err);
	}
}

static uint8_t ccc_discovered(struct bt_conn *conn,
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

static void start_lightlevel_subscription(void)
{
	memset(&discover_params, 0, sizeof(discover_params));
	discover_params.uuid = &plejd_ccc_uuid.uuid;
	discover_params.func = ccc_discovered;
	discover_params.start_handle = gatt_handles.lightlevel + 1U;
	discover_params.end_handle = gatt_handles.service_end;
	discover_params.type = BT_GATT_DISCOVER_DESCRIPTOR;

	int err = bt_gatt_discover(plejd_conn, &discover_params);
	if (err) {
		LOG_ERR("Plejd CCC descriptor discovery failed: %d", err);
		disconnect_current();
	}
}

static void start_lastdata_subscription(void)
{
	discovering_lastdata_ccc = true;
	memset(&discover_params, 0, sizeof(discover_params));
	discover_params.uuid = &plejd_ccc_uuid.uuid;
	discover_params.func = ccc_discovered;
	discover_params.start_handle = gatt_handles.lastdata + 1U;
	discover_params.end_handle = gatt_handles.service_end;
	discover_params.type = BT_GATT_DISCOVER_DESCRIPTOR;

	int err = bt_gatt_discover(plejd_conn, &discover_params);
	if (err) {
		discovering_lastdata_ccc = false;
		LOG_ERR("Plejd LastData CCC descriptor discovery failed: %d", err);
	}
}

static void lightlevel_subscribed(struct bt_conn *conn, uint8_t err,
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

static void authentication_complete(struct bt_conn *conn, int status)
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

void plejd_monitor_connected(struct bt_conn *conn,
			     const struct plejd_gatt_handles *handles)
{
	plejd_conn = conn;
	gatt_handles = *handles;
	lastdata_subscription_started = false;
	discovering_lastdata_ccc = false;
	button_poll_pending = false;
	button_poll_again = false;
	monitor_active = false;

	if (plejd_auth_start(plejd_conn, gatt_handles.auth,
			     gatt_handles.ping, authentication_complete)) {
		disconnect_current();
	}
}

void plejd_monitor_disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(reason);

	if (conn != plejd_conn) {
		return;
	}

	plejd_auth_cancel(conn);
	monitor_active = false;
	k_msgq_purge(&control_write_queue);
	plejd_matter_set_reachable(false);
	k_work_cancel_delayable(&lightlevel_poll_work);
	button_poll_pending = false;
	button_poll_again = false;
	plejd_conn = NULL;
}

int plejd_monitor_init(void)
{
	k_work_init_delayable(&lightlevel_poll_work, poll_lightlevels);
	k_work_init(&control_write_work, process_control_write);
	return 0;
}
