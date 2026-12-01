#pragma once

#include <array>
#include <stddef.h>
#include <stdint.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>

namespace PlejdBridge {

struct GattHandles {
	uint16_t service_end;
	uint16_t lightlevel;
	uint16_t data;
	uint16_t lastdata;
	uint16_t auth;
	uint16_t ping;
};

class Discovery {
public:
	using ReadyCallback = void (*)(void *context, struct bt_conn *conn, const GattHandles *handles);
	using DisconnectedCallback = void (*)(void *context, struct bt_conn *conn, uint8_t reason);

	Discovery() = default;
	Discovery(const Discovery &) = delete;
	Discovery &operator=(const Discovery &) = delete;
	[[nodiscard]] int Init(ReadyCallback ready, DisconnectedCallback disconnected,
			       void *context = nullptr);
	[[nodiscard]] int Start();
	void Disconnect(struct bt_conn *conn);

private:
	friend struct DiscoveryConnectionCallbacks;
	friend struct DiscoveryTestAccess;

	static constexpr size_t kMaxDevices = 64;
	static constexpr size_t kDeviceNameLength = 32;

	struct Device {
		bt_addr_le_t addr;
		char name[kDeviceNameLength];
		bool connection_attempted;
	};

	Device *GetDevice(const bt_addr_le_t *addr);
	void StartScan();
	void DisconnectCurrent();
	void OnConnected(struct bt_conn *conn, uint8_t err);
	void OnDisconnected(struct bt_conn *conn, uint8_t reason);
	void OnDeviceFound(const bt_addr_le_t *addr, int8_t rssi, uint8_t adv_type,
			   struct net_buf_simple *ad);
	uint8_t OnGattDiscovered(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				 struct bt_gatt_discover_params *params);

	static bool AdvertisementName(struct bt_data *data, void *user_data);
	static void Connected(struct bt_conn *conn, uint8_t err);
	static void Disconnected(struct bt_conn *conn, uint8_t reason);
	static void DeviceFound(const bt_addr_le_t *addr, int8_t rssi, uint8_t adv_type,
				struct net_buf_simple *ad);
	static uint8_t GattDiscovered(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				      struct bt_gatt_discover_params *params);

	// Zephyr's callbacks have no user context; the initialized instance must outlive them.
	static Discovery *sActive;
	std::array<Device, kMaxDevices> mDevices{};
	size_t mDeviceCount{};
	bool mLimitLogged{};
	struct bt_conn *mConn{};
	struct bt_gatt_discover_params mDiscoverParams{};
	GattHandles mGattHandles{};
	ReadyCallback mReadyCallback{};
	DisconnectedCallback mDisconnectedCallback{};
	void *mCallbackContext{};
};

} // namespace PlejdBridge
