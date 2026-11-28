#include <zephyr/kernel.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(plejd_gateway, LOG_LEVEL_INF);

#define MAX_DISCOVERED_DEVICES 32
#define DEVICE_NAME_MAX_LEN 32

struct discovered_device {
	bt_addr_le_t addr;
	char name[DEVICE_NAME_MAX_LEN];
	bool reported;
};

static struct discovered_device discovered_devices[MAX_DISCOVERED_DEVICES];
static size_t discovered_device_count;
static bool discovery_limit_logged;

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

	struct discovered_device *device = &discovered_devices[discovered_device_count++];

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

static void device_found(const bt_addr_le_t *addr, int8_t rssi, uint8_t adv_type,
			 struct net_buf_simple *ad)
{
	char name[DEVICE_NAME_MAX_LEN] = { 0 };
	struct discovered_device *device;

	bt_data_parse(ad, advertisement_name, name);

	device = get_device(addr);
	if (device == NULL) {
		return;
	}

	if (name[0] != '\0' && device->name[0] == '\0') {
		memcpy(device->name, name, sizeof(device->name));
		device->reported = true;
		LOG_INF("BLE advertiser %s name=\"%s\" RSSI=%d dBm type=%u",
			bt_addr_le_str(addr), device->name, rssi, adv_type);
		return;
	}

	if (!device->reported) {
		device->reported = true;
		LOG_INF("BLE advertiser %s name=\"unnamed\" RSSI=%d dBm type=%u",
			bt_addr_le_str(addr), rssi, adv_type);
	}
}

int main(void)
{
	int err;

	LOG_INF("Plejd Matter gateway BLE discovery starting");

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth initialization failed: %d", err);
		return err;
	}

	err = bt_le_scan_start(BT_LE_SCAN_ACTIVE, device_found);
	if (err) {
		LOG_ERR("Bluetooth scanning failed to start: %d", err);
		return err;
	}

	LOG_INF("Active BLE scan started");
	return 0;
}
