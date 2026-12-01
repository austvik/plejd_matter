#pragma once

#include <stddef.h>
#include <stdint.h>
#include <type_traits>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>

#include "auth.h"
#include "crypto.h"
#include "discovery.h"
#include "../monitor.h"
#include "protocol.h"
#include "plejd_state.h"

namespace PlejdBridge {

enum class ControlKind {
	kOutput,
	kOutputWithLevel,
	kScene,
	kColorTemperature,
	kThermostatSetpoint,
	kThermostatMode,
};

struct ControlRequest {
	ControlKind kind;
	uint8_t address;
	uint8_t level;
	uint8_t scene_index;
	uint16_t color_temperature_mireds;
	uint16_t color_temperature_kelvin;
	bool on;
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

class Monitor final : public CommandSink {
public:
	Monitor(Crypto &crypto, Auth &auth, Discovery &discovery) :
		mCrypto(crypto), mAuth(auth), mDiscovery(discovery) {}
	Monitor(const Monitor &) = delete;
	Monitor &operator=(const Monitor &) = delete;
	[[nodiscard]] int WriteOutput(uint8_t address, bool on, bool set_level, uint8_t level) override;
	[[nodiscard]] int WriteColorTemperature(uint8_t address, uint16_t mireds) override;
	[[nodiscard]] int WriteThermostatSetpoint(uint8_t address, int16_t setpoint_centi) override;
	[[nodiscard]] int WriteThermostatMode(uint8_t address, uint8_t mode) override;
	[[nodiscard]] int ActivateScene(uint8_t scene_index) override;
	void Connected(struct bt_conn *conn, const PlejdBridge::GattHandles *handles);
	void Disconnected(struct bt_conn *conn, uint8_t reason);
	[[nodiscard]] int Init();

private:
	friend struct MonitorTestAccess;

	template <typename T>
	struct CallbackSlot {
		T value{};
		Monitor *owner;
	};

	template <typename T>
	static Monitor &Owner(T *value)
	{
		// The Zephyr callback receives the slot's first member.
		static_assert(std::is_standard_layout_v<CallbackSlot<T>>);
		return *reinterpret_cast<CallbackSlot<T> *>(value)->owner;
	}

	bool take_pending_control_request(ControlRequest *request);
	bool take_pending_scene_request(ControlRequest *request);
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
	{ return Owner(params).lightlevel_notified(conn, params, data, length); }
	static uint8_t lastdata_notified_cb(struct bt_conn *conn,
		struct bt_gatt_subscribe_params *params, const void *data, uint16_t length)
	{ return Owner(params).lastdata_notified(conn, params, data, length); }
	static void write_complete_cb(struct bt_conn *conn, uint8_t err,
				      struct bt_gatt_write_params *params)
	{ Owner(params).write_complete(conn, err, params); }
	static void poll_lightlevels_cb(struct k_work *work)
	{ Owner(k_work_delayable_from_work(work)).poll_lightlevels(work); }
	static void button_poll_complete_cb(struct bt_conn *conn, uint8_t err,
					    struct bt_gatt_write_params *params)
	{ Owner(params).button_poll_complete(conn, err, params); }
	static void temperature_read_write_complete_cb(struct bt_conn *conn, uint8_t err,
						      struct bt_gatt_write_params *params)
	{ Owner(params).temperature_read_write_complete(conn, err, params); }
	static void control_write_complete_cb(struct bt_conn *conn, uint8_t err,
					      struct bt_gatt_write_params *params)
	{ Owner(params).control_write_complete(conn, err, params); }
	static void process_control_write_cb(struct k_work *work)
	{ Owner(work).process_control_write(work); }
	static void lastdata_subscribed_cb(struct bt_conn *conn, uint8_t err,
					   struct bt_gatt_subscribe_params *params)
	{ Owner(params).lastdata_subscribed(conn, err, params); }
	static uint8_t ccc_discovered_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
					 struct bt_gatt_discover_params *params)
	{ return Owner(params).ccc_discovered(conn, attr, params); }
	static void lightlevel_subscribed_cb(struct bt_conn *conn, uint8_t err,
					     struct bt_gatt_subscribe_params *params)
	{ Owner(params).lightlevel_subscribed(conn, err, params); }
	static void authentication_complete_cb(void *context, struct bt_conn *conn, int status)
	{ static_cast<Monitor *>(context)->authentication_complete(conn, status); }

	static constexpr size_t kControlAddressCount = 256;
	PlejdBridge::Crypto &mCrypto;
	PlejdBridge::Auth &mAuth;
	PlejdBridge::Discovery &mDiscovery;
	struct bt_conn *plejd_conn{};
	PlejdBridge::GattHandles gatt_handles{};
	bool monitor_active{};
	CallbackSlot<k_work_delayable> lightlevel_poll_work{ {}, this };
	bool lastdata_subscription_started{};
	bool discovering_lastdata_ccc{};
	bool button_poll_pending{};
	bool button_poll_again{};
	CallbackSlot<bt_gatt_discover_params> discover_params{ {}, this };
	CallbackSlot<bt_gatt_write_params> write_params{ {}, this };
	CallbackSlot<bt_gatt_write_params> button_write_params{ {}, this };
	CallbackSlot<bt_gatt_write_params> control_write_params{ {}, this };
	CallbackSlot<bt_gatt_write_params> temperature_read_write_params{ {}, this };
	CallbackSlot<bt_gatt_subscribe_params> lightlevel_subscribe_params{ {}, this };
	CallbackSlot<bt_gatt_subscribe_params> lastdata_subscribe_params{ {}, this };
	uint8_t lightlevel_poll_value = 0x01;
	static constexpr uint8_t button_poll_payload[] = {
		0x00, 0x01, 0x10, 0x00,
		static_cast<uint8_t>(PlejdBridge::Protocol::Command::kEventPrepare),
	};
	uint8_t encrypted_button_poll_payload[sizeof(button_poll_payload)]{};
	ControlRequest active_control_request{};
	uint8_t control_write_payload[10]{};
	uint8_t encrypted_control_write_payload[sizeof(control_write_payload)]{};
	bool control_write_pending{};
	uint8_t temperature_read_payload[5]{};
	uint8_t encrypted_temperature_read_payload[sizeof(temperature_read_payload)]{};
	size_t temperature_read_next_index{};
	CallbackSlot<k_work> control_write_work{ {}, this };
	struct plejd_pending_control pending_control_requests[kControlAddressCount]{};
	bool pending_scene_requests[kControlAddressCount]{};
	struct k_mutex pending_control_mutex{};
	uint8_t next_control_address{};
	uint8_t next_scene_index{};
	bool initialized{};
	PlejdBridge::State state;
};

} // namespace PlejdBridge
