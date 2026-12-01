#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include <psa/crypto.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>
#include <zephyr/ztest.h>

#include "matter/matter_bridge.h"
#include "plejd/protocol.h"

extern "C" {
void test_monitor_reset(void);
}

#include "plejd/auth.h"
#include "plejd/crypto.h"
#include "plejd/discovery.h"
#include "monitor.h"

void test_crypto_forget_key(PlejdBridge::Crypto &crypto);
int test_monitor_init(PlejdBridge::Crypto &crypto);
int test_monitor_init_another(PlejdBridge::Crypto &crypto);
void test_monitor_connect_another(bt_conn *, const PlejdBridge::GattHandles *);
void test_monitor_reset_another();
void plejd_monitor_connected(bt_conn *, const PlejdBridge::GattHandles *);
void plejd_monitor_disconnected(bt_conn *, uint8_t);
int plejd_monitor_write_output(uint8_t, bool, bool, uint8_t);
int plejd_monitor_write_color_temperature(uint8_t, uint16_t);
int plejd_monitor_write_thermostat_setpoint(uint8_t, int16_t);
int plejd_monitor_write_thermostat_mode(uint8_t, uint8_t);
int plejd_monitor_activate_scene(uint8_t);

namespace {

PlejdBridge::Crypto crypto;
constexpr uint8_t kDimmable = 11;
constexpr uint8_t kTunable = 29;
constexpr uint8_t kThermostat = 36;

constexpr uint16_t kLightlevelHandle = 0x10;
constexpr uint16_t kDataHandle = 0x12;
constexpr uint16_t kLastdataHandle = 0x14;
constexpr uint16_t kAuthHandle = 0x16;
constexpr uint16_t kPingHandle = 0x18;
constexpr uint16_t kServiceEnd = 0x30;
constexpr uint16_t kLightlevelCcc = 0x11;
constexpr uint16_t kLastdataCcc = 0x15;

constexpr int kMaxRecords = 16;
constexpr size_t kMaxData = 16;

struct bt_conn *const conn = reinterpret_cast<struct bt_conn *>(0x1000);
struct bt_conn *const other_conn = reinterpret_cast<struct bt_conn *>(0x2000);

const bt_addr_le_t peer = { 0, { { 1, 2, 3, 4, 5, 6 } } };

struct WriteRecord {
	uint16_t handle;
	uint8_t data[kMaxData];
	uint16_t length;
	bt_gatt_write_func_t func;
	struct bt_gatt_write_params *params;
};

struct DiscoverRecord {
	uint16_t start_handle;
	uint16_t end_handle;
	uint8_t type;
	bt_gatt_discover_func_t func;
	struct bt_gatt_discover_params *params;
};

struct {
	WriteRecord writes[kMaxRecords];
	int write_count;
	int write_result;
	DiscoverRecord discovers[kMaxRecords];
	int discover_count;
	int discover_result;
	int subscribe_count;
	int lightlevel_subscribe_result;
	int lastdata_subscribe_result;
	struct bt_gatt_subscribe_params *lightlevel_params;
	struct bt_gatt_subscribe_params *lastdata_params;
	int disconnect_count;
	int auth_start_count;
	int auth_start_result;
	uint16_t auth_handle;
	uint16_t ping_handle;
	PlejdBridge::Auth::CompleteCallback auth_complete;
	void *auth_context;
	int auth_cancel_count;
	int reachable_calls;
	bool reachable;
	int lightlevel_calls;
	uint8_t lightlevel_data[PlejdBridge::Protocol::kLastdataMaxLength];
	uint16_t lightlevel_length;
	int lastdata_calls;
	uint8_t lastdata_data[PlejdBridge::Protocol::kLastdataMaxLength];
	uint16_t lastdata_length;
	bool lastdata_button_event;
} fake;

void *setup(void)
{
	zassert_equal(psa_crypto_init(), PSA_SUCCESS);
	zassert_equal(test_monitor_init(crypto), 0);
	return NULL;
}

void before(void *)
{
	memset(&fake, 0, sizeof(fake));
	test_monitor_reset();
	test_crypto_forget_key(crypto);
	zassert_equal(crypto.Init(), 0);
}

void run_work()
{
	k_msleep(10);
}

PlejdBridge::GattHandles handles()
{
	PlejdBridge::GattHandles h = {};

	h.service_end = kServiceEnd;
	h.lightlevel = kLightlevelHandle;
	h.data = kDataHandle;
	h.lastdata = kLastdataHandle;
	h.auth = kAuthHandle;
	h.ping = kPingHandle;
	return h;
}

/* XOR keystream: encrypting twice yields the original bytes. */
void crypt(const uint8_t *in, size_t length, uint8_t *out)
{
	zassert_equal(crypto.CryptLastdata(&peer, in, length, out), 0);
}

/* Decrypts the n-th write the monitor made to the data characteristic. */
size_t written_plaintext(int index, uint8_t *plain)
{
	zassert_true(index < fake.write_count);
	zassert_equal(fake.writes[index].handle, kDataHandle);
	crypt(fake.writes[index].data, fake.writes[index].length, plain);
	return fake.writes[index].length;
}

void expect_write(int index, const uint8_t *expected, size_t length)
{
	uint8_t plain[kMaxData];

	zassert_equal(written_plaintext(index, plain), length);
	zassert_mem_equal(plain, expected, length);
}

void complete_write(int index, uint8_t err = 0)
{
	WriteRecord &w = fake.writes[index];

	w.func(conn, err, w.params);
	run_work();
}

/* Walks through connect, auth and the light-level subscription. */
void bring_up_monitor()
{
	PlejdBridge::GattHandles h = handles();
	struct bt_gatt_attr attr = {};

	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, 0);
	attr.handle = kLightlevelCcc;
	fake.discovers[fake.discover_count - 1].func(
		conn, &attr, fake.discovers[fake.discover_count - 1].params);
	fake.lightlevel_params->subscribe(conn, 0, fake.lightlevel_params);
	fake.write_count = 0;
}

/* Continues through the LastData subscription up to the first query. */
void bring_up_lastdata()
{
	struct bt_gatt_attr attr = {};

	/* Completing the light-level poll write starts the LastData CCC lookup. */
	fake.writes[0].func(conn, 0, fake.writes[0].params);
	attr.handle = kLastdataCcc;
	fake.discovers[fake.discover_count - 1].func(
		conn, &attr, fake.discovers[fake.discover_count - 1].params);
}

void notify_lastdata(const uint8_t *plain, size_t length)
{
	uint8_t cipher[PlejdBridge::Protocol::kLastdataMaxLength];

	crypt(plain, length, cipher);
	fake.lastdata_params->notify(conn, fake.lastdata_params, cipher,
				     length);
}

} // namespace

extern "C" {
int monitor_fake_gatt_write(struct bt_conn *c,
			    struct bt_gatt_write_params *params)
{
	ARG_UNUSED(c);

	if (fake.write_count < kMaxRecords) {
		WriteRecord &w = fake.writes[fake.write_count];

		w.handle = params->handle;
		w.length = params->length;
		memcpy(w.data, params->data,
		       MIN((size_t)params->length, kMaxData));
		w.func = params->func;
		w.params = params;
		fake.write_count++;
	}
	return fake.write_result;
}

int monitor_fake_gatt_subscribe(struct bt_conn *c,
				struct bt_gatt_subscribe_params *params)
{
	ARG_UNUSED(c);

	fake.subscribe_count++;
	if (params->value_handle == kLightlevelHandle) {
		fake.lightlevel_params = params;
		return fake.lightlevel_subscribe_result;
	}
	fake.lastdata_params = params;
	return fake.lastdata_subscribe_result;
}

int monitor_fake_gatt_discover(struct bt_conn *c,
			       struct bt_gatt_discover_params *params)
{
	ARG_UNUSED(c);

	if (fake.discover_count < kMaxRecords) {
		DiscoverRecord &d = fake.discovers[fake.discover_count];

		d.start_handle = params->start_handle;
		d.end_handle = params->end_handle;
		d.type = params->type;
		d.func = params->func;
		d.params = params;
		fake.discover_count++;
	}
	return fake.discover_result;
}

const bt_addr_le_t *monitor_fake_conn_get_dst(const struct bt_conn *c)
{
	ARG_UNUSED(c);
	return &peer;
}

void monitor_fake_discovery_disconnect(struct bt_conn *c)
{
	ARG_UNUSED(c);
	fake.disconnect_count++;
}

int monitor_fake_auth_start(struct bt_conn *c, uint16_t auth_handle,
			    uint16_t ping_handle,
			    PlejdBridge::Auth::CompleteCallback complete, void *context)
{
	ARG_UNUSED(c);

	fake.auth_start_count++;
	fake.auth_handle = auth_handle;
	fake.ping_handle = ping_handle;
	fake.auth_complete = complete;
	fake.auth_context = context;
	return fake.auth_start_result;
}

void monitor_fake_auth_cancel(struct bt_conn *c)
{
	ARG_UNUSED(c);
	fake.auth_cancel_count++;
}

int monitor_fake_state_lightlevel(const uint8_t *data, uint16_t length)
{
	fake.lightlevel_calls++;
	fake.lightlevel_length = length;
	memcpy(fake.lightlevel_data, data, length);
	return 0;
}

int monitor_fake_state_lastdata(const uint8_t *decoded, uint16_t length,
				bool *button_event)
{
	fake.lastdata_calls++;
	fake.lastdata_length = length;
	memcpy(fake.lastdata_data, decoded, length);
	*button_event = fake.lastdata_button_event;
	return 0;
}

}

void plejd_matter_set_reachable(bool reachable)
{
	fake.reachable_calls++;
	fake.reachable = reachable;
}

ZTEST_SUITE(monitor, NULL, setup, before, NULL, NULL);

ZTEST(monitor, test_callbacks_route_to_independent_monitors)
{
	zassert_equal(test_monitor_init_another(crypto), 0);
	const auto h = handles();
	plejd_monitor_connected(conn, &h);
	const auto first_callback = fake.auth_complete;
	void *first_context = fake.auth_context;
	test_monitor_connect_another(other_conn, &h);
	const auto second_callback = fake.auth_complete;
	void *second_context = fake.auth_context;
	zassert_not_equal(first_context, second_context);
	first_callback(first_context, conn, 0);
	second_callback(second_context, other_conn, 0);
	zassert_equal(fake.discover_count, 2);
	bt_gatt_attr attr{};
	attr.handle = kLightlevelCcc;
	fake.discovers[0].func(conn, &attr, fake.discovers[0].params);
	auto *first_subscription = fake.lightlevel_params;
	fake.discovers[1].func(other_conn, &attr, fake.discovers[1].params);
	auto *second_subscription = fake.lightlevel_params;
	zassert_not_equal(first_subscription, second_subscription);
	first_subscription->subscribe(conn, 0, first_subscription);
	second_subscription->subscribe(other_conn, 0, second_subscription);
	zassert_equal(fake.write_count, 2);
	zassert_not_equal(fake.writes[0].params, fake.writes[1].params);
	test_monitor_reset_another();
}

/* Connection and startup */

ZTEST(monitor, test_connect_starts_authentication)
{
	PlejdBridge::GattHandles h = handles();

	plejd_monitor_connected(conn, &h);
	zassert_equal(fake.auth_start_count, 1);
	zassert_equal(fake.auth_handle, kAuthHandle);
	zassert_equal(fake.ping_handle, kPingHandle);
	zassert_equal(fake.disconnect_count, 0);
}

ZTEST(monitor, test_connect_disconnects_when_auth_cannot_start)
{
	PlejdBridge::GattHandles h = handles();

	fake.auth_start_result = -EIO;
	plejd_monitor_connected(conn, &h);
	zassert_equal(fake.disconnect_count, 1);
}

ZTEST(monitor, test_auth_success_looks_up_lightlevel_ccc)
{
	PlejdBridge::GattHandles h = handles();

	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, 0);
	zassert_equal(fake.discover_count, 1);
	zassert_equal(fake.discovers[0].start_handle, kLightlevelHandle + 1);
	zassert_equal(fake.discovers[0].end_handle, kServiceEnd);
	zassert_equal(fake.discovers[0].type, BT_GATT_DISCOVER_DESCRIPTOR);
}

ZTEST(monitor, test_auth_failure_disconnects)
{
	PlejdBridge::GattHandles h = handles();

	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, -EACCES);
	zassert_equal(fake.disconnect_count, 1);
	zassert_equal(fake.discover_count, 0);
}

ZTEST(monitor, test_auth_completion_for_other_connection_is_ignored)
{
	PlejdBridge::GattHandles h = handles();

	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, other_conn, 0);
	fake.auth_complete(fake.auth_context, other_conn, -EIO);
	zassert_equal(fake.discover_count, 0);
	zassert_equal(fake.disconnect_count, 0);
}

ZTEST(monitor, test_lightlevel_ccc_discovery_failure_disconnects)
{
	PlejdBridge::GattHandles h = handles();

	plejd_monitor_connected(conn, &h);
	fake.discover_result = -EIO;
	fake.auth_complete(fake.auth_context, conn, 0);
	zassert_equal(fake.disconnect_count, 1);
}

ZTEST(monitor, test_missing_lightlevel_ccc_disconnects)
{
	PlejdBridge::GattHandles h = handles();

	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, 0);
	fake.discovers[0].func(conn, NULL, fake.discovers[0].params);
	zassert_equal(fake.disconnect_count, 1);
	zassert_equal(fake.subscribe_count, 0);
}

ZTEST(monitor, test_lightlevel_subscribe_request_failure_disconnects)
{
	PlejdBridge::GattHandles h = handles();
	struct bt_gatt_attr attr = {};

	attr.handle = kLightlevelCcc;
	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, 0);
	fake.lightlevel_subscribe_result = -EIO;
	fake.discovers[0].func(conn, &attr, fake.discovers[0].params);
	zassert_equal(fake.disconnect_count, 1);
}

ZTEST(monitor, test_lightlevel_subscription_error_disconnects)
{
	PlejdBridge::GattHandles h = handles();
	struct bt_gatt_attr attr = {};

	attr.handle = kLightlevelCcc;
	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, 0);
	fake.discovers[0].func(conn, &attr, fake.discovers[0].params);
	fake.lightlevel_params->subscribe(conn, 5, fake.lightlevel_params);
	zassert_equal(fake.disconnect_count, 1);
	zassert_equal(fake.reachable_calls, 0);
}

ZTEST(monitor, test_lightlevel_subscription_makes_bridge_reachable_and_polls)
{
	PlejdBridge::GattHandles h = handles();
	struct bt_gatt_attr attr = {};

	attr.handle = kLightlevelCcc;
	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, 0);
	fake.discovers[0].func(conn, &attr, fake.discovers[0].params);
	zassert_equal(fake.lightlevel_params->ccc_handle, kLightlevelCcc);
	zassert_equal(fake.lightlevel_params->value, BT_GATT_CCC_NOTIFY);
	fake.lightlevel_params->subscribe(conn, 0, fake.lightlevel_params);

	zassert_true(fake.reachable);
	zassert_equal(fake.write_count, 1);
	zassert_equal(fake.writes[0].handle, kLightlevelHandle);
	zassert_equal(fake.writes[0].length, 1);
	zassert_equal(fake.writes[0].data[0], 0x01);
}

ZTEST(monitor, test_lightlevel_poll_is_repeated)
{
	bring_up_monitor();
	k_msleep(PlejdBridge::Protocol::kStatePollIntervalMs + 100);
	zassert_equal(fake.write_count, 1);
	zassert_equal(fake.writes[0].handle, kLightlevelHandle);
	k_msleep(PlejdBridge::Protocol::kStatePollIntervalMs);
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_lightlevel_poll_queue_failure_disconnects)
{
	bring_up_monitor();
	fake.write_result = -ENOMEM;
	k_msleep(PlejdBridge::Protocol::kStatePollIntervalMs + 100);
	zassert_equal(fake.disconnect_count, 1);
	/* The poll is not rescheduled after a failed request. */
	k_msleep(2 * PlejdBridge::Protocol::kStatePollIntervalMs);
	zassert_equal(fake.write_count, 1);
}

ZTEST(monitor, test_lightlevel_initial_poll_failure_keeps_connection)
{
	PlejdBridge::GattHandles h = handles();
	struct bt_gatt_attr attr = {};

	attr.handle = kLightlevelCcc;
	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, 0);
	fake.discovers[0].func(conn, &attr, fake.discovers[0].params);
	fake.write_result = -ENOMEM;
	fake.lightlevel_params->subscribe(conn, 0, fake.lightlevel_params);
	zassert_equal(fake.disconnect_count, 0);

	fake.write_result = 0;
	k_msleep(PlejdBridge::Protocol::kStatePollIntervalMs + 100);
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_lightlevel_poll_write_error_disconnects)
{
	bring_up_monitor();
	fake.write_count = 0;
	k_msleep(PlejdBridge::Protocol::kStatePollIntervalMs + 100);
	zassert_equal(fake.write_count, 1);
	fake.writes[0].func(conn, 3, fake.writes[0].params);
	zassert_equal(fake.disconnect_count, 1);
	zassert_equal(fake.discover_count, 1);
}

ZTEST(monitor, test_poll_completion_starts_lastdata_subscription_once)
{
	bring_up_monitor();
	k_msleep(PlejdBridge::Protocol::kStatePollIntervalMs + 100);
	fake.writes[0].func(conn, 0, fake.writes[0].params);
	zassert_equal(fake.discover_count, 2);
	zassert_equal(fake.discovers[1].start_handle, kLastdataHandle + 1);
	zassert_equal(fake.discovers[1].end_handle, kServiceEnd);

	k_msleep(PlejdBridge::Protocol::kStatePollIntervalMs);
	fake.writes[1].func(conn, 0, fake.writes[1].params);
	zassert_equal(fake.discover_count, 2);
}

ZTEST(monitor, test_lastdata_discovery_failure_is_not_fatal)
{
	bring_up_monitor();
	fake.discover_result = -EIO;
	fake.writes[0].func(conn, 0, fake.writes[0].params);
	zassert_equal(fake.disconnect_count, 0);
}

ZTEST(monitor, test_lastdata_ccc_missing_is_not_fatal)
{
	bring_up_monitor();
	fake.writes[0].func(conn, 0, fake.writes[0].params);
	fake.discovers[fake.discover_count - 1].func(
		conn, NULL, fake.discovers[fake.discover_count - 1].params);
	zassert_equal(fake.disconnect_count, 0);
	zassert_equal(fake.lastdata_params, nullptr);
}

ZTEST(monitor, test_lastdata_subscription_requests_initial_temperatures)
{
	bring_up_monitor();
	bring_up_lastdata();
	zassert_equal(fake.lastdata_params->ccc_handle, kLastdataCcc);
	fake.write_count = 0;
	fake.lastdata_params->subscribe(conn, 0, fake.lastdata_params);

	/* Only the tunable-white device is queried. */
	zassert_equal(fake.write_count, 1);
	const uint8_t expected[] = { kTunable, 0x01, PlejdBridge::Protocol::kCmdTypeRead, 0x01,
				     0x01 };
	expect_write(0, expected, sizeof(expected));

	/* Once it completes, the button poll is requested. */
	complete_write(0);
	zassert_equal(fake.write_count, 2);
	const uint8_t button_poll[] = { 0x00, 0x01, 0x10, 0x00,
					static_cast<uint8_t>(PlejdBridge::Protocol::Command::kEventPrepare) };
	expect_write(1, button_poll, sizeof(button_poll));
}

ZTEST(monitor, test_temperature_query_failures_still_reach_button_poll)
{
	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.write_result = -ENOMEM;
	fake.lastdata_params->subscribe(conn, 0, fake.lastdata_params);
	/* The failed temperature query is skipped and the button poll is tried. */
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_temperature_query_encryption_failure_is_skipped)
{
	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	test_crypto_forget_key(crypto);
	fake.lastdata_params->subscribe(conn, 0, fake.lastdata_params);
	zassert_equal(fake.write_count, 0);
}

ZTEST(monitor, test_temperature_query_error_still_continues)
{
	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_params->subscribe(conn, 0, fake.lastdata_params);
	complete_write(0, 4);
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_temperature_query_completion_after_disconnect_is_ignored)
{
	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_params->subscribe(conn, 0, fake.lastdata_params);
	plejd_monitor_disconnected(conn, 0);
	fake.writes[0].func(conn, 0, fake.writes[0].params);
	zassert_equal(fake.write_count, 1);
}

ZTEST(monitor, test_lastdata_subscription_error_skips_queries)
{
	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_params->subscribe(conn, 5, fake.lastdata_params);
	zassert_equal(fake.write_count, 0);
}

ZTEST(monitor, test_lastdata_subscribe_request_failure_is_not_fatal)
{
	struct bt_gatt_attr attr = {};

	bring_up_monitor();
	fake.writes[0].func(conn, 0, fake.writes[0].params);
	fake.lastdata_subscribe_result = -EIO;
	attr.handle = kLastdataCcc;
	fake.discovers[fake.discover_count - 1].func(
		conn, &attr, fake.discovers[fake.discover_count - 1].params);
	zassert_equal(fake.disconnect_count, 0);
}

/* Notifications */

ZTEST(monitor, test_lightlevel_notification_is_forwarded)
{
	const uint8_t record[10] = { kDimmable, 1, 0, 0, 0, 0x00, 0x80 };

	bring_up_monitor();
	zassert_equal(fake.lightlevel_params->notify(
			      conn, fake.lightlevel_params, record,
			      sizeof(record)),
		      BT_GATT_ITER_CONTINUE);
	zassert_equal(fake.lightlevel_calls, 1);
	zassert_equal(fake.lightlevel_length, sizeof(record));
	zassert_mem_equal(fake.lightlevel_data, record, sizeof(record));
}

ZTEST(monitor, test_lightlevel_subscription_end_stops_iteration)
{
	bring_up_monitor();
	zassert_equal(fake.lightlevel_params->notify(
			      conn, fake.lightlevel_params, NULL, 0),
		      BT_GATT_ITER_STOP);
	zassert_equal(fake.lightlevel_calls, 0);
}

ZTEST(monitor, test_lastdata_notification_is_decrypted_and_forwarded)
{
	const uint8_t plain[] = { 0, 0x01, 0x10, 0x00, 0x21, 7 };

	bring_up_monitor();
	bring_up_lastdata();
	notify_lastdata(plain, sizeof(plain));
	zassert_equal(fake.lastdata_calls, 1);
	zassert_equal(fake.lastdata_length, sizeof(plain));
	zassert_mem_equal(fake.lastdata_data, plain, sizeof(plain));
}

ZTEST(monitor, test_lastdata_subscription_end_stops_iteration)
{
	bring_up_monitor();
	bring_up_lastdata();
	zassert_equal(fake.lastdata_params->notify(
			      conn, fake.lastdata_params, NULL, 0),
		      BT_GATT_ITER_STOP);
}

ZTEST(monitor, test_lastdata_notification_with_bad_length_is_dropped)
{
	uint8_t data[PlejdBridge::Protocol::kLastdataMaxLength + 1] = {};

	bring_up_monitor();
	bring_up_lastdata();
	fake.lastdata_params->notify(conn, fake.lastdata_params, data, 4);
	fake.lastdata_params->notify(conn, fake.lastdata_params, data,
				     PlejdBridge::Protocol::kLastdataMaxLength + 1);
	zassert_equal(fake.lastdata_calls, 0);

	/* The limits themselves are accepted. */
	fake.lastdata_params->notify(conn, fake.lastdata_params, data, 5);
	fake.lastdata_params->notify(conn, fake.lastdata_params, data,
				     PlejdBridge::Protocol::kLastdataMaxLength);
	zassert_equal(fake.lastdata_calls, 2);
}

ZTEST(monitor, test_lastdata_notification_is_dropped_when_decryption_fails)
{
	const uint8_t data[8] = {};

	bring_up_monitor();
	bring_up_lastdata();
	test_crypto_forget_key(crypto);
	fake.lastdata_params->notify(conn, fake.lastdata_params, data,
				     sizeof(data));
	zassert_equal(fake.lastdata_calls, 0);
}

ZTEST(monitor, test_button_event_requests_the_next_event)
{
	const uint8_t plain[] = { 0, 0x01, 0x10, 0x00, 0x16, 31, 2 };

	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_button_event = true;
	notify_lastdata(plain, sizeof(plain));
	zassert_equal(fake.write_count, 1);
	const uint8_t button_poll[] = { 0x00, 0x01, 0x10, 0x00,
					static_cast<uint8_t>(PlejdBridge::Protocol::Command::kEventPrepare) };
	expect_write(0, button_poll, sizeof(button_poll));
}

ZTEST(monitor, test_button_polls_are_serialised)
{
	const uint8_t plain[] = { 0, 0x01, 0x10, 0x00, 0x16, 31, 2 };

	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_button_event = true;
	notify_lastdata(plain, sizeof(plain));
	notify_lastdata(plain, sizeof(plain));
	zassert_equal(fake.write_count, 1);

	/* The second request is sent once the first completes. */
	complete_write(0);
	zassert_equal(fake.write_count, 2);
	complete_write(1);
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_button_poll_error_does_not_stall_polling)
{
	const uint8_t plain[] = { 0, 0x01, 0x10, 0x00, 0x16, 31, 2 };

	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_button_event = true;
	notify_lastdata(plain, sizeof(plain));
	complete_write(0, 7);
	notify_lastdata(plain, sizeof(plain));
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_repeated_button_poll_failure_is_reported)
{
	const uint8_t plain[] = { 0, 0x01, 0x10, 0x00, 0x16, 31, 2 };

	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_button_event = true;
	notify_lastdata(plain, sizeof(plain));
	notify_lastdata(plain, sizeof(plain));
	fake.write_result = -ENOMEM;
	complete_write(0);
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_button_poll_queue_failure_can_be_retried)
{
	const uint8_t plain[] = { 0, 0x01, 0x10, 0x00, 0x16, 31, 2 };

	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_button_event = true;
	fake.write_result = -ENOMEM;
	notify_lastdata(plain, sizeof(plain));
	fake.write_result = 0;
	notify_lastdata(plain, sizeof(plain));
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_button_poll_encryption_failure_is_reported_not_sent)
{
	const uint8_t plain[] = { 0, 0x01, 0x10, 0x00, 0x16, 31, 2 };
	uint8_t cipher[sizeof(plain)];

	bring_up_monitor();
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_button_event = true;
	crypt(plain, sizeof(plain), cipher);
	/* Decryption works for the notification, then the key disappears. */
	test_crypto_forget_key(crypto);
	fake.lastdata_params->notify(conn, fake.lastdata_params, cipher,
				     sizeof(cipher));
	zassert_equal(fake.write_count, 0);
}

ZTEST(monitor, test_button_poll_needs_data_handle)
{
	PlejdBridge::GattHandles h = handles();
	struct bt_gatt_attr attr = {};
	const uint8_t plain[] = { 0, 0x01, 0x10, 0x00, 0x16, 31, 2 };

	h.data = 0;
	plejd_monitor_connected(conn, &h);
	fake.auth_complete(fake.auth_context, conn, 0);
	attr.handle = kLightlevelCcc;
	fake.discovers[0].func(conn, &attr, fake.discovers[0].params);
	fake.lightlevel_params->subscribe(conn, 0, fake.lightlevel_params);
	bring_up_lastdata();
	fake.write_count = 0;
	fake.lastdata_button_event = true;
	notify_lastdata(plain, sizeof(plain));
	zassert_equal(fake.write_count, 0);
}

/* Control requests */

ZTEST(monitor, test_controls_reject_unknown_devices)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_write_output(99, true, false, 0), -ENOENT);
	zassert_equal(plejd_monitor_write_color_temperature(99, 300), -ENOENT);
	zassert_equal(plejd_monitor_write_thermostat_setpoint(99, 2000),
		      -ENOENT);
	zassert_equal(plejd_monitor_write_thermostat_mode(99, 0), -ENOENT);
	zassert_equal(plejd_monitor_activate_scene(99), -ENOENT);
	run_work();
	zassert_equal(fake.write_count, 0);
}

ZTEST(monitor, test_controls_reject_unsupported_operations)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_write_output(kThermostat, true, true, 50),
		      -ENOTSUP);
	zassert_equal(plejd_monitor_write_color_temperature(kDimmable, 300),
		      -ENOTSUP);
	zassert_equal(plejd_monitor_write_thermostat_setpoint(kDimmable, 2000),
		      -ENOTSUP);
	zassert_equal(plejd_monitor_write_thermostat_mode(kDimmable, 0),
		      -ENOTSUP);
}

ZTEST(monitor, test_controls_reject_out_of_range_values)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_write_color_temperature(kTunable, 249),
		      -EINVAL);
	zassert_equal(plejd_monitor_write_color_temperature(kTunable, 456),
		      -EINVAL);
	zassert_equal(plejd_monitor_write_thermostat_setpoint(kThermostat, 1499),
		      -EINVAL);
	zassert_equal(plejd_monitor_write_thermostat_setpoint(kThermostat, 2701),
		      -EINVAL);
	zassert_equal(plejd_monitor_write_thermostat_mode(kThermostat, 3),
		      -EINVAL);
	run_work();
	zassert_equal(fake.write_count, 0);
}

ZTEST(monitor, test_controls_fail_when_not_connected)
{
	zassert_equal(plejd_monitor_write_output(kDimmable, true, false, 0),
		      -ENOTCONN);
	zassert_equal(plejd_monitor_write_color_temperature(kTunable, 300),
		      -ENOTCONN);
	zassert_equal(plejd_monitor_write_thermostat_setpoint(kThermostat, 2000),
		      -ENOTCONN);
	zassert_equal(plejd_monitor_write_thermostat_mode(kThermostat, 0),
		      -ENOTCONN);
	zassert_equal(plejd_monitor_activate_scene(7), -ENOTCONN);
}

ZTEST(monitor, test_controls_fail_before_the_subscription_is_active)
{
	PlejdBridge::GattHandles h = handles();

	plejd_monitor_connected(conn, &h);
	zassert_equal(plejd_monitor_write_output(kDimmable, true, false, 0),
		      -ENOTCONN);
}

ZTEST(monitor, test_switch_on_and_off_payloads)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_write_output(kDimmable, true, false, 0), 0);
	run_work();
	const uint8_t on[] = { kDimmable, 0x01, 0x10, 0x00, 0x97, 0x01 };
	expect_write(0, on, sizeof(on));
	complete_write(0);

	zassert_equal(plejd_monitor_write_output(kDimmable, false, false, 0), 0);
	run_work();
	const uint8_t off[] = { kDimmable, 0x01, 0x10, 0x00, 0x97, 0x00 };
	expect_write(1, off, sizeof(off));
}

ZTEST(monitor, test_dim_payload_carries_the_level_twice)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_write_output(kDimmable, true, true, 0x80), 0);
	run_work();
	const uint8_t expected[] = { kDimmable, 0x01, 0x10, 0x00, 0x98, 0x01,
				     0x80, 0x80 };
	expect_write(0, expected, sizeof(expected));
}

ZTEST(monitor, test_requests_for_one_device_are_coalesced)
{
	bring_up_monitor();
	plejd_monitor_write_output(kDimmable, true, true, 10);
	plejd_monitor_write_output(kDimmable, true, true, 200);
	run_work();
	zassert_equal(fake.write_count, 1);
	const uint8_t expected[] = { kDimmable, 0x01, 0x10, 0x00, 0x98, 0x01,
				     200, 200 };
	expect_write(0, expected, sizeof(expected));

	complete_write(0);
	zassert_equal(fake.write_count, 1);
}

ZTEST(monitor, test_only_one_write_is_in_flight_at_a_time)
{
	bring_up_monitor();
	plejd_monitor_write_output(kDimmable, true, false, 0);
	plejd_monitor_write_output(kTunable, true, false, 0);
	run_work();
	zassert_equal(fake.write_count, 1);
	zassert_equal(written_plaintext(0, (uint8_t[kMaxData]){}), 6U);

	complete_write(0);
	zassert_equal(fake.write_count, 2);
	complete_write(1);
	zassert_equal(fake.write_count, 2);

	uint8_t first[kMaxData];
	uint8_t second[kMaxData];

	written_plaintext(0, first);
	written_plaintext(1, second);
	zassert_equal(first[0], kDimmable);
	zassert_equal(second[0], kTunable);
}

ZTEST(monitor, test_devices_are_served_round_robin)
{
	bring_up_monitor();
	plejd_monitor_write_output(kDimmable, true, false, 0);
	run_work();
	complete_write(0);

	/* After serving address 11 the search continues from 12. */
	plejd_monitor_write_output(kDimmable, false, false, 0);
	plejd_monitor_write_output(kTunable, true, false, 0);
	run_work();
	uint8_t plain[kMaxData];

	written_plaintext(1, plain);
	zassert_equal(plain[0], kTunable);
}

ZTEST(monitor, test_scene_trigger_payload)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_activate_scene(7), 0);
	run_work();
	const uint8_t expected[] = { 0x00, 0x01, 0x10, 0x00, 0x21, 7 };
	expect_write(0, expected, sizeof(expected));
}

ZTEST(monitor, test_scenes_are_sent_before_light_controls)
{
	bring_up_monitor();
	plejd_monitor_write_output(kDimmable, true, false, 0);
	plejd_monitor_activate_scene(3);
	run_work();
	const uint8_t scene[] = { 0x00, 0x01, 0x10, 0x00, 0x21, 3 };
	expect_write(0, scene, sizeof(scene));
	complete_write(0);
	zassert_equal(fake.write_count, 2);
	uint8_t plain[kMaxData];

	written_plaintext(1, plain);
	zassert_equal(plain[0], kDimmable);
}

ZTEST(monitor, test_color_temperature_payload)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_write_color_temperature(kTunable, 350), 0);
	run_work();
	/* 350 mireds is 2857 K (0x0b29). */
	const uint8_t expected[] = { kTunable, 0x01, 0x10, 0x04, 0x20, 0x03,
				     0x01, 0x11, 0x0b, 0x29 };
	expect_write(0, expected, sizeof(expected));
}

ZTEST(monitor, test_level_and_color_temperature_are_sent_one_after_another)
{
	bring_up_monitor();
	plejd_monitor_write_output(kTunable, true, true, 100);
	plejd_monitor_write_color_temperature(kTunable, 350);
	run_work();
	zassert_equal(fake.write_count, 1);
	uint8_t plain[kMaxData];

	zassert_equal(written_plaintext(0, plain), 8U);
	complete_write(0);
	zassert_equal(fake.write_count, 2);
	zassert_equal(written_plaintext(1, plain), 10U);
	zassert_equal(plain[8], 0x0b);
	complete_write(1);
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_thermostat_setpoint_payload_and_rounding)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_write_thermostat_setpoint(kThermostat, 2150),
		      0);
	run_work();
	/* 21.5 C is 215 in tenths of a degree, little-endian. */
	const uint8_t first[] = { kThermostat, 0x01, 0x00, 0x04, 0x5c, 0xd7,
				  0x00 };
	expect_write(0, first, sizeof(first));
	complete_write(0);

	zassert_equal(plejd_monitor_write_thermostat_setpoint(kThermostat, 2155),
		      0);
	run_work();
	const uint8_t rounded[] = { kThermostat, 0x01, 0x00, 0x04, 0x5c, 0xd8,
				    0x00 };
	expect_write(1, rounded, sizeof(rounded));
}

ZTEST(monitor, test_thermostat_mode_payload)
{
	bring_up_monitor();
	zassert_equal(plejd_monitor_write_thermostat_mode(kThermostat, 7), 0);
	run_work();
	const uint8_t on[] = { kThermostat, 0x01, 0x00, 0x04, 0x5f, 0x07 };
	expect_write(0, on, sizeof(on));
	complete_write(0);

	zassert_equal(plejd_monitor_write_thermostat_mode(kThermostat, 0), 0);
	run_work();
	const uint8_t off[] = { kThermostat, 0x01, 0x00, 0x04, 0x5f, 0x00 };
	expect_write(1, off, sizeof(off));
}

ZTEST(monitor, test_setpoint_is_sent_before_mode)
{
	bring_up_monitor();
	plejd_monitor_write_thermostat_mode(kThermostat, 7);
	plejd_monitor_write_thermostat_setpoint(kThermostat, 2000);
	run_work();
	uint8_t plain[kMaxData];

	written_plaintext(0, plain);
	zassert_equal(plain[4], 0x5c);
	complete_write(0);
	written_plaintext(1, plain);
	zassert_equal(plain[4], 0x5f);
}

ZTEST(monitor, test_write_completion_error_still_sends_the_next_request)
{
	bring_up_monitor();
	plejd_monitor_write_output(kDimmable, true, false, 0);
	plejd_monitor_write_output(kTunable, true, false, 0);
	run_work();
	complete_write(0, 9);
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_completed_writes_of_each_kind_are_handled)
{
	bring_up_monitor();
	plejd_monitor_activate_scene(7);
	plejd_monitor_write_color_temperature(kTunable, 300);
	plejd_monitor_write_thermostat_setpoint(kThermostat, 2000);
	plejd_monitor_write_thermostat_mode(kThermostat, 7);
	plejd_monitor_write_output(kDimmable, true, true, 10);
	run_work();
	for (int i = 0; i < 5; i++) {
		zassert_equal(fake.write_count, i + 1);
		complete_write(i, i == 2 ? 1 : 0);
	}
	zassert_equal(fake.write_count, 5);
}

ZTEST(monitor, test_scene_write_errors_are_handled)
{
	bring_up_monitor();
	plejd_monitor_activate_scene(7);
	run_work();
	complete_write(0, 2);
	plejd_monitor_activate_scene(3);
	run_work();
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_queue_failure_does_not_block_later_requests)
{
	bring_up_monitor();
	fake.write_result = -ENOMEM;
	plejd_monitor_write_output(kDimmable, true, false, 0);
	run_work();
	zassert_equal(fake.write_count, 1);

	fake.write_result = 0;
	plejd_monitor_write_output(kTunable, true, false, 0);
	run_work();
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_scene_queue_failure_does_not_block_later_requests)
{
	bring_up_monitor();
	fake.write_result = -ENOMEM;
	plejd_monitor_activate_scene(7);
	run_work();
	fake.write_result = 0;
	plejd_monitor_activate_scene(3);
	run_work();
	zassert_equal(fake.write_count, 2);
}

ZTEST(monitor, test_encryption_failure_drops_only_that_request)
{
	bring_up_monitor();
	test_crypto_forget_key(crypto);
	plejd_monitor_write_output(kDimmable, true, false, 0);
	plejd_monitor_activate_scene(7);
	run_work();
	zassert_equal(fake.write_count, 0);

	zassert_equal(crypto.Init(), 0);
	plejd_monitor_write_output(kTunable, true, false, 0);
	run_work();
	zassert_equal(fake.write_count, 1);
}

/* Disconnect handling */

ZTEST(monitor, test_disconnect_drops_queued_requests_and_marks_unreachable)
{
	bring_up_monitor();
	plejd_monitor_write_output(kDimmable, true, false, 0);
	plejd_monitor_activate_scene(7);
	plejd_monitor_disconnected(conn, 0);
	run_work();

	zassert_equal(fake.write_count, 0);
	zassert_false(fake.reachable);
	zassert_equal(fake.auth_cancel_count, 1);
	zassert_equal(plejd_monitor_write_output(kDimmable, true, false, 0),
		      -ENOTCONN);
}

ZTEST(monitor, test_disconnect_stops_polling)
{
	bring_up_monitor();
	plejd_monitor_disconnected(conn, 0);
	k_msleep(2 * PlejdBridge::Protocol::kStatePollIntervalMs);
	zassert_equal(fake.write_count, 0);
}

ZTEST(monitor, test_disconnect_of_another_connection_is_ignored)
{
	bring_up_monitor();
	int reachable_calls = fake.reachable_calls;

	plejd_monitor_disconnected(other_conn, 0);
	zassert_equal(fake.reachable_calls, reachable_calls);
	zassert_true(fake.reachable);
	zassert_equal(plejd_monitor_write_output(kDimmable, true, false, 0), 0);
}

ZTEST(monitor, test_requests_queued_across_a_reconnect_are_dropped)
{
	PlejdBridge::GattHandles h = handles();

	bring_up_monitor();
	plejd_monitor_write_output(kDimmable, true, false, 0);
	plejd_monitor_activate_scene(7);
	/* A new connection resets the state before the queued work runs. */
	plejd_monitor_connected(conn, &h);
	run_work();
	zassert_equal(fake.write_count, 0);
}

ZTEST(monitor, test_output_queued_across_a_reconnect_is_dropped)
{
	PlejdBridge::GattHandles h = handles();

	bring_up_monitor();
	plejd_monitor_write_output(kDimmable, true, false, 0);
	plejd_monitor_connected(conn, &h);
	run_work();
	zassert_equal(fake.write_count, 0);
}

ZTEST(monitor, test_reconnect_starts_over)
{
	bring_up_monitor();
	bring_up_lastdata();
	plejd_monitor_disconnected(conn, 0);
	bring_up_monitor();
	zassert_true(fake.reachable);
	zassert_equal(plejd_monitor_write_output(kDimmable, true, false, 0), 0);
}
