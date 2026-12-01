#include <errno.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "discovery.h"
#include "protocol.h"
#include "uuids.h"

LOG_MODULE_REGISTER(plejd_discovery, LOG_LEVEL_INF);

PlejdBridge::Discovery *PlejdBridge::Discovery::sActive;

namespace PlejdBridge {
struct DiscoveryConnectionCallbacks {
	static constexpr bt_conn_cb Create()
	{
		bt_conn_cb callbacks{};
		callbacks.connected = Discovery::Connected;
		callbacks.disconnected = Discovery::Disconnected;
		return callbacks;
	}
};
} // namespace PlejdBridge

BT_CONN_CB_DEFINE(conn_callbacks) = PlejdBridge::DiscoveryConnectionCallbacks::Create();

void PlejdBridge::Discovery::Connected(struct bt_conn *conn, uint8_t err)
{
	if (sActive != nullptr) {
		sActive->OnConnected(conn, err);
	}
}

void PlejdBridge::Discovery::Disconnected(struct bt_conn *conn, uint8_t reason)
{
	if (sActive != nullptr) {
		sActive->OnDisconnected(conn, reason);
	}
}

void PlejdBridge::Discovery::DeviceFound(const bt_addr_le_t *addr, int8_t rssi,
				    uint8_t adv_type, struct net_buf_simple *ad)
{
	if (sActive != nullptr) {
		sActive->OnDeviceFound(addr, rssi, adv_type, ad);
	}
}

uint8_t PlejdBridge::Discovery::GattDiscovered(struct bt_conn *conn,
					 const struct bt_gatt_attr *attr,
					 struct bt_gatt_discover_params *params)
{
	return sActive != nullptr ? sActive->OnGattDiscovered(conn, attr, params) :
		BT_GATT_ITER_STOP;
}

PlejdBridge::Discovery::Device *PlejdBridge::Discovery::GetDevice(const bt_addr_le_t *addr)
{
	for (size_t i = 0; i < mDeviceCount; i++) {
		if (bt_addr_le_cmp(addr, &mDevices[i].addr) == 0) {
			return &mDevices[i];
		}
	}

	if (mDeviceCount == mDevices.size()) {
		if (!mLimitLogged) {
			LOG_WRN("BLE discovery list full; ignoring further devices");
			mLimitLogged = true;
		}
		return nullptr;
	}

	Device *device = &mDevices[mDeviceCount++];

	bt_addr_le_copy(&device->addr, addr);
	return device;
}

bool PlejdBridge::Discovery::AdvertisementName(struct bt_data *data, void *user_data)
{
	char *name = static_cast<char *>(user_data);
	size_t len;

	if (data->type != BT_DATA_NAME_SHORTENED &&
	    data->type != BT_DATA_NAME_COMPLETE) {
		return true;
	}

	len = MIN(data->data_len, kDeviceNameLength - 1);
	memcpy(name, data->data, len);
	name[len] = '\0';
	return false;
}

void PlejdBridge::Discovery::OnConnected(struct bt_conn *conn, uint8_t conn_err)
{
	if (conn_err) {
		LOG_ERR("Connection to P mesh failed: %u", conn_err);
		if (mConn != nullptr) {
			bt_conn_unref(mConn);
			mConn = nullptr;
		}
		StartScan();
		return;
	}

	if (conn != mConn) {
		return;
	}

	mGattHandles = {};
	LOG_INF("Connected to P mesh; discovering Plejd GATT service");

	mDiscoverParams = {
		.uuid = &PlejdBridge::Uuids::kService.uuid,
		.func = GattDiscovered,
		.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE,
		.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE,
		.type = BT_GATT_DISCOVER_PRIMARY,
	};

	int err = bt_gatt_discover(conn, &mDiscoverParams);
	if (err) {
		LOG_ERR("Plejd GATT service discovery failed: %d", err);
		DisconnectCurrent();
	}
}

void PlejdBridge::Discovery::OnDisconnected(struct bt_conn *conn, uint8_t reason)
{
	if (conn != mConn) {
		return;
	}

	LOG_INF("Disconnected from P mesh (reason 0x%02x)", reason);
	if (mDisconnectedCallback != nullptr) {
		mDisconnectedCallback(mCallbackContext, conn, reason);
	}
	bt_conn_unref(mConn);
	mConn = nullptr;
	StartScan();
}

void PlejdBridge::Discovery::OnDeviceFound(const bt_addr_le_t *addr, int8_t rssi,
				      uint8_t adv_type, struct net_buf_simple *ad)
{
	char name[kDeviceNameLength] = { 0 };
	Device *device;

	bt_data_parse(ad, AdvertisementName, name);
	if (strcmp(name, PlejdBridge::Protocol::kAdvertisedName) != 0) {
		return;
	}

	device = GetDevice(addr);
	if (device == nullptr) {
		return;
	}

	if (device->name[0] == '\0') {
		memcpy(device->name, name, sizeof(device->name));
		LOG_INF("BLE advertiser %s name=\"%s\" RSSI=%d dBm type=%u",
			bt_addr_le_str(addr), device->name, rssi, adv_type);
	}

	if (mConn != nullptr || device->connection_attempted ||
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

	const bt_conn_le_create_param create_params{
		BT_CONN_LE_OPT_NONE, BT_GAP_SCAN_FAST_INTERVAL, BT_GAP_SCAN_FAST_INTERVAL,
		0, 0, 0
	};
	const bt_le_conn_param conn_params{
		BT_GAP_INIT_CONN_INT_MIN, BT_GAP_INIT_CONN_INT_MAX, 0,
		BT_GAP_MS_TO_CONN_TIMEOUT(4000)
	};
	err = bt_conn_le_create(addr, &create_params, &conn_params, &mConn);
	if (err) {
		LOG_ERR("Connection attempt failed: %d", err);
		mConn = nullptr;
		StartScan();
	}
}

uint8_t PlejdBridge::Discovery::OnGattDiscovered(struct bt_conn *conn,
					    const struct bt_gatt_attr *attr,
					    struct bt_gatt_discover_params *params)
{
	if (attr == nullptr) {
		switch (params->type) {
		case BT_GATT_DISCOVER_PRIMARY:
			LOG_WRN("Plejd GATT service not found");
			DisconnectCurrent();
			break;
		case BT_GATT_DISCOVER_CHARACTERISTIC:
			if (mGattHandles.auth == 0U || mGattHandles.ping == 0U ||
			    mGattHandles.lightlevel == 0U ||
			    mGattHandles.data == 0U ||
			    mGattHandles.lastdata == 0U) {
				LOG_ERR("Required Plejd characteristics are missing");
				DisconnectCurrent();
				break;
			}
			LOG_INF("Plejd auth, ping, state, and LastData characteristics found");
			mReadyCallback(mCallbackContext, conn, &mGattHandles);
			break;
		default:
			LOG_ERR("Unexpected Plejd GATT discovery completion");
			DisconnectCurrent();
			break;
		}
		return BT_GATT_ITER_STOP;
	}

	if (params->type == BT_GATT_DISCOVER_PRIMARY) {
		const auto *service = static_cast<const struct bt_gatt_service_val *>(attr->user_data);

		mGattHandles.service_end = service->end_handle;
		LOG_INF("Plejd GATT service found");
		params->uuid = nullptr;
		params->start_handle = attr->handle + 1U;
		params->end_handle = service->end_handle;
		params->type = BT_GATT_DISCOVER_CHARACTERISTIC;

		int err = bt_gatt_discover(conn, params);
		if (err) {
			LOG_ERR("Characteristic discovery failed: %d", err);
			DisconnectCurrent();
		}
		return BT_GATT_ITER_STOP;
	}

	if (params->type == BT_GATT_DISCOVER_CHARACTERISTIC) {
		const auto *characteristic = static_cast<const struct bt_gatt_chrc *>(attr->user_data);

		if (bt_uuid_cmp(characteristic->uuid,
				&PlejdBridge::Uuids::kLightlevel.uuid) == 0) {
			mGattHandles.lightlevel = characteristic->value_handle;
		} else if (bt_uuid_cmp(characteristic->uuid,
				       &PlejdBridge::Uuids::kData.uuid) == 0) {
			mGattHandles.data = characteristic->value_handle;
		} else if (bt_uuid_cmp(characteristic->uuid,
				       &PlejdBridge::Uuids::kLastdata.uuid) == 0) {
			mGattHandles.lastdata = characteristic->value_handle;
		} else if (bt_uuid_cmp(characteristic->uuid,
				       &PlejdBridge::Uuids::kAuth.uuid) == 0) {
			mGattHandles.auth = characteristic->value_handle;
		} else if (bt_uuid_cmp(characteristic->uuid,
				       &PlejdBridge::Uuids::kPing.uuid) == 0) {
			mGattHandles.ping = characteristic->value_handle;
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

void PlejdBridge::Discovery::DisconnectCurrent(void)
{
	if (mConn == nullptr) {
		return;
	}

	int err = bt_conn_disconnect(mConn,
				     BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	if (err && err != -EALREADY && err != -ENOTCONN) {
		LOG_ERR("Disconnecting from P mesh failed: %d", err);
	}
}

void PlejdBridge::Discovery::StartScan(void)
{
	const bt_le_scan_param params{
		BT_LE_SCAN_TYPE_ACTIVE, BT_LE_SCAN_OPT_FILTER_DUPLICATE,
		BT_GAP_SCAN_FAST_INTERVAL, BT_GAP_SCAN_FAST_WINDOW, 0, 0, 0
	};
	int err = bt_le_scan_start(&params, DeviceFound);

	if (err) {
		LOG_ERR("Bluetooth scanning failed to start: %d", err);
		return;
	}

	LOG_INF("Active BLE scan started");
}

int PlejdBridge::Discovery::Init(ReadyCallback ready,
			   DisconnectedCallback disconnect_cb, void *context)
{
	if (ready == nullptr || disconnect_cb == nullptr) {
		return -EINVAL;
	}
	if (sActive != nullptr && sActive != this) {
		return -EALREADY;
	}

	mReadyCallback = ready;
	mDisconnectedCallback = disconnect_cb;
	mCallbackContext = context;
	sActive = this;
	return 0;
}

int PlejdBridge::Discovery::Start(void)
{
	if (mReadyCallback == nullptr || mDisconnectedCallback == nullptr) {
		return -EINVAL;
	}

	StartScan();
	return 0;
}

void PlejdBridge::Discovery::Disconnect(struct bt_conn *conn)
{
	if (conn != nullptr && conn == mConn) {
		DisconnectCurrent();
	}
}
