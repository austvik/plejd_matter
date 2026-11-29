#include <errno.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "device_map.h"
#include "discovery.h"
#include "plejd.h"

LOG_MODULE_REGISTER(plejd_discovery, LOG_LEVEL_INF);

#define MAX_DISCOVERED_DEVICES 64
#define DEVICE_NAME_MAX_LEN 32

struct discovered_device {
	bt_addr_le_t addr;
	char name[DEVICE_NAME_MAX_LEN];
	bool connection_attempted;
};

static struct discovered_device discovered_devices[MAX_DISCOVERED_DEVICES];
static size_t discovered_device_count;
static bool discovery_limit_logged;
static struct bt_conn *default_conn;
static struct bt_gatt_discover_params discover_params;
static struct plejd_gatt_handles gatt_handles;
static plejd_discovery_ready_cb ready_callback;
static plejd_discovery_disconnected_cb disconnected_callback;

static void start_scan(void);
static void disconnect_current(void);
static uint8_t gatt_discovered(struct bt_conn *conn,
			       const struct bt_gatt_attr *attr,
			       struct bt_gatt_discover_params *params);

static struct discovered_device *get_device(const bt_addr_le_t *addr)
{
	for (size_t i = 0; i < discovered_device_count; i++) {
		if (bt_addr_le_cmp(addr, &discovered_devices[i].addr) == 0) {
			return &discovered_devices[i];
		}
	}

	if (discovered_device_count == ARRAY_SIZE(discovered_devices)) {
		if (!discovery_limit_logged) {
			LOG_WRN("BLE discovery list full; ignoring further devices");
			discovery_limit_logged = true;
		}
		return NULL;
	}

	struct discovered_device *device =
		&discovered_devices[discovered_device_count++];

	bt_addr_le_copy(&device->addr, addr);
	return device;
}

static bool advertisement_name(struct bt_data *data, void *user_data)
{
	char *name = user_data;
	size_t len;

	if (data->type != BT_DATA_NAME_SHORTENED &&
	    data->type != BT_DATA_NAME_COMPLETE) {
		return true;
	}

	len = MIN(data->data_len, DEVICE_NAME_MAX_LEN - 1);
	memcpy(name, data->data, len);
	name[len] = '\0';
	return false;
}

static void connected(struct bt_conn *conn, uint8_t conn_err)
{
	if (conn_err) {
		LOG_ERR("Connection to P mesh failed: %u", conn_err);
		if (default_conn != NULL) {
			bt_conn_unref(default_conn);
			default_conn = NULL;
		}
		start_scan();
		return;
	}

	if (conn != default_conn) {
		return;
	}

	memset(&gatt_handles, 0, sizeof(gatt_handles));
	LOG_INF("Connected to P mesh; discovering Plejd GATT service");

	memset(&discover_params, 0, sizeof(discover_params));
	discover_params.uuid = &plejd_service_uuid.uuid;
	discover_params.func = gatt_discovered;
	discover_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
	discover_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
	discover_params.type = BT_GATT_DISCOVER_PRIMARY;

	int err = bt_gatt_discover(conn, &discover_params);
	if (err) {
		LOG_ERR("Plejd GATT service discovery failed: %d", err);
		disconnect_current();
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	if (conn != default_conn) {
		return;
	}

	LOG_INF("Disconnected from P mesh (reason 0x%02x)", reason);
	if (disconnected_callback != NULL) {
		disconnected_callback(conn, reason);
	}
	bt_conn_unref(default_conn);
	default_conn = NULL;
	start_scan();
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
};

static void device_found(const bt_addr_le_t *addr, int8_t rssi,
			 uint8_t adv_type, struct net_buf_simple *ad)
{
	char name[DEVICE_NAME_MAX_LEN] = { 0 };
	struct discovered_device *device;

	bt_data_parse(ad, advertisement_name, name);
	if (strcmp(name, PLEJD_ADVERTISED_NAME) != 0) {
		return;
	}

	device = get_device(addr);
	if (device == NULL) {
		return;
	}

	if (device->name[0] == '\0') {
		memcpy(device->name, name, sizeof(device->name));
		LOG_INF("BLE advertiser %s name=\"%s\" RSSI=%d dBm type=%u",
			bt_addr_le_str(addr), device->name, rssi, adv_type);
	}

	if (default_conn != NULL || device->connection_attempted ||
	    (adv_type != BT_GAP_ADV_TYPE_ADV_IND &&
	     adv_type != BT_GAP_ADV_TYPE_ADV_DIRECT_IND &&
	     adv_type != BT_GAP_ADV_TYPE_SCAN_RSP)) {
		return;
	}

	device->connection_attempted = true;
	LOG_INF("Probing Plejd GATT service at %s", bt_addr_le_str(addr));

	int err = bt_le_scan_stop();
	if (err) {
		LOG_ERR("Stopping scan before connection failed: %d", err);
		return;
	}

	err = bt_conn_le_create(addr, BT_CONN_LE_CREATE_CONN,
				BT_LE_CONN_PARAM_DEFAULT, &default_conn);
	if (err) {
		LOG_ERR("Connection attempt failed: %d", err);
		default_conn = NULL;
		start_scan();
	}
}

static uint8_t gatt_discovered(struct bt_conn *conn,
			       const struct bt_gatt_attr *attr,
			       struct bt_gatt_discover_params *params)
{
	if (attr == NULL) {
		switch (params->type) {
		case BT_GATT_DISCOVER_PRIMARY:
			LOG_WRN("Plejd GATT service not found");
			disconnect_current();
			break;
		case BT_GATT_DISCOVER_CHARACTERISTIC:
			if (gatt_handles.auth == 0U || gatt_handles.ping == 0U ||
			    gatt_handles.lightlevel == 0U ||
			    gatt_handles.data == 0U ||
			    gatt_handles.lastdata == 0U) {
				LOG_ERR("Required Plejd characteristics are missing");
				disconnect_current();
				break;
			}
			LOG_INF("Plejd auth, ping, state, and LastData characteristics found");
			ready_callback(conn, &gatt_handles);
			break;
		default:
			LOG_ERR("Unexpected Plejd GATT discovery completion");
			disconnect_current();
			break;
		}
		return BT_GATT_ITER_STOP;
	}

	if (params->type == BT_GATT_DISCOVER_PRIMARY) {
		const struct bt_gatt_service_val *service = attr->user_data;

		gatt_handles.service_end = service->end_handle;
		LOG_INF("Plejd GATT service found");
		params->uuid = NULL;
		params->start_handle = attr->handle + 1U;
		params->end_handle = service->end_handle;
		params->type = BT_GATT_DISCOVER_CHARACTERISTIC;

		int err = bt_gatt_discover(conn, params);
		if (err) {
			LOG_ERR("Characteristic discovery failed: %d", err);
			disconnect_current();
		}
		return BT_GATT_ITER_STOP;
	}

	if (params->type == BT_GATT_DISCOVER_CHARACTERISTIC) {
		const struct bt_gatt_chrc *characteristic = attr->user_data;

		if (bt_uuid_cmp(characteristic->uuid,
				&plejd_lightlevel_uuid.uuid) == 0) {
			gatt_handles.lightlevel = characteristic->value_handle;
		} else if (bt_uuid_cmp(characteristic->uuid,
				       &plejd_data_uuid.uuid) == 0) {
			gatt_handles.data = characteristic->value_handle;
		} else if (bt_uuid_cmp(characteristic->uuid,
				       &plejd_lastdata_uuid.uuid) == 0) {
			gatt_handles.lastdata = characteristic->value_handle;
		} else if (bt_uuid_cmp(characteristic->uuid,
				       &plejd_auth_uuid.uuid) == 0) {
			gatt_handles.auth = characteristic->value_handle;
		} else if (bt_uuid_cmp(characteristic->uuid,
				       &plejd_ping_uuid.uuid) == 0) {
			gatt_handles.ping = characteristic->value_handle;
		}

		char uuid_str[BT_UUID_STR_LEN];
		bt_uuid_to_str(characteristic->uuid, uuid_str, sizeof(uuid_str));
		LOG_INF("GATT characteristic %s handle=%u properties=0x%02x",
			uuid_str, characteristic->value_handle,
			characteristic->properties);
		return BT_GATT_ITER_CONTINUE;
	}

	return BT_GATT_ITER_STOP;
}

static void disconnect_current(void)
{
	if (default_conn == NULL) {
		return;
	}

	int err = bt_conn_disconnect(default_conn,
				     BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	if (err && err != -EALREADY && err != -ENOTCONN) {
		LOG_ERR("Disconnecting from P mesh failed: %d", err);
	}
}

static void start_scan(void)
{
	int err = bt_le_scan_start(BT_LE_SCAN_ACTIVE, device_found);

	if (err) {
		LOG_ERR("Bluetooth scanning failed to start: %d", err);
		return;
	}

	LOG_INF("Active BLE scan started");
}

int plejd_discovery_init(plejd_discovery_ready_cb ready,
			 plejd_discovery_disconnected_cb disconnect_cb)
{
	if (ready == NULL || disconnect_cb == NULL) {
		return -EINVAL;
	}

	ready_callback = ready;
	disconnected_callback = disconnect_cb;
	return 0;
}

int plejd_discovery_start(void)
{
	if (ready_callback == NULL || disconnected_callback == NULL) {
		return -EINVAL;
	}

	start_scan();
	return 0;
}

void plejd_discovery_disconnect(struct bt_conn *conn)
{
	if (conn != NULL && conn == default_conn) {
		disconnect_current();
	}
}
