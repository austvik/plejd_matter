#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/ztest.h>

extern "C" {
#include "plejd/protocol.h"

void test_discovery_reset(void);
void test_conn_connected(struct bt_conn *conn, uint8_t err);
void test_conn_disconnected(struct bt_conn *conn, uint8_t reason);
}

#include "plejd/discovery.h"
#include "plejd/uuids.h"

PlejdBridge::Discovery &test_discovery();

#define MAX_DEVICES 64

ZTEST(discovery, test_protocol_uuids)
{
	const bt_uuid_128 *uuids[] = {
		&PlejdBridge::Uuids::kService, &PlejdBridge::Uuids::kLightlevel,
		&PlejdBridge::Uuids::kData, &PlejdBridge::Uuids::kLastdata,
		&PlejdBridge::Uuids::kAuth, &PlejdBridge::Uuids::kPing,
	};
	const uint8_t ids[] = { 0x01, 0x03, 0x04, 0x05, 0x09, 0x0a };
	uint8_t expected[] = {
		0xb5, 0x91, 0x73, 0x95, 0x0c, 0x04, 0x45, 0xbe,
		0x26, 0x47, 0x85, 0x60, 0x00, 0x00, 0xba, 0x31,
	};

	for (size_t i = 0; i < ARRAY_SIZE(uuids); ++i) {
		expected[12] = ids[i];
		zassert_equal(uuids[i]->uuid.type, BT_UUID_TYPE_128);
		zassert_mem_equal(uuids[i]->val, expected, sizeof(expected));
	}
	zassert_equal(PlejdBridge::Uuids::kCcc.uuid.type, BT_UUID_TYPE_16);
	zassert_equal(PlejdBridge::Uuids::kCcc.val, 0x2902);
}

static struct bt_conn *const fake_conn = reinterpret_cast<struct bt_conn *>(0x1000);
static struct bt_conn *const other_conn = reinterpret_cast<struct bt_conn *>(0x2000);

static struct {
	int scan_start_calls;
	int scan_stop_calls;
	int create_calls;
	int disconnect_calls;
	int unref_calls;
	int discover_calls;
	int scan_start_result;
	int scan_stop_result;
	int create_result;
	int disconnect_result;
	int discover_result;
	bt_le_scan_cb_t *scan_cb;
	struct bt_le_scan_param scan_params;
	struct bt_conn_le_create_param create_params;
	struct bt_le_conn_param conn_params;
	bt_addr_le_t created_addr;
	struct bt_gatt_discover_params *discover;
	struct bt_uuid_128 discover_uuid;
	uint8_t disconnect_reason;
} bt;

static struct {
	int ready_calls;
	PlejdBridge::GattHandles handles;
	int disconnected_calls;
	uint8_t reason;
	void *ready_context;
	void *disconnected_context;
} cb;

extern "C" int bt_le_scan_start(const struct bt_le_scan_param *param, bt_le_scan_cb_t cb_fn)
{
	bt.scan_start_calls++;
	bt.scan_params = *param;
	bt.scan_cb = cb_fn;
	return bt.scan_start_result;
}

extern "C" int bt_le_scan_stop(void)
{
	bt.scan_stop_calls++;
	return bt.scan_stop_result;
}

extern "C" int bt_conn_le_create(const bt_addr_le_t *peer, const struct bt_conn_le_create_param *cp,
				 const struct bt_le_conn_param *p, struct bt_conn **conn)
{
	bt.create_calls++;
	bt.create_params = *cp;
	bt.conn_params = *p;
	bt.created_addr = *peer;
	if (bt.create_result) {
		return bt.create_result;
	}
	*conn = fake_conn;
	return 0;
}

extern "C" int bt_conn_disconnect(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(conn);

	bt.disconnect_calls++;
	bt.disconnect_reason = reason;
	return bt.disconnect_result;
}

extern "C" void bt_conn_unref(struct bt_conn *conn)
{
	ARG_UNUSED(conn);

	bt.unref_calls++;
}

extern "C" int bt_gatt_discover(struct bt_conn *conn, struct bt_gatt_discover_params *params)
{
	ARG_UNUSED(conn);

	bt.discover_calls++;
	bt.discover = params;
	if (params->uuid != NULL) {
		memcpy(&bt.discover_uuid, params->uuid, sizeof(bt.discover_uuid));
	}
	return bt.discover_result;
}

/* Walks the length/type/data records of an advertisement. */
extern "C" void bt_data_parse(struct net_buf_simple *ad,
			      bool (*func)(struct bt_data *data, void *user_data), void *user_data)
{
	size_t pos = 0;

	while (pos < ad->len) {
		uint8_t len = ad->data[pos];
		struct bt_data data;

		if (len == 0 || pos + 1 + len > ad->len) {
			return;
		}
		data.type = ad->data[pos + 1];
		data.data_len = len - 1;
		data.data = &ad->data[pos + 2];
		if (!func(&data, user_data)) {
			return;
		}
		pos += 1 + len;
	}
}

extern "C" int bt_uuid_cmp(const struct bt_uuid *u1, const struct bt_uuid *u2)
{
	if (u1->type != u2->type) {
		return u1->type - u2->type;
	}
	if (u1->type == BT_UUID_TYPE_128) {
		return memcmp(BT_UUID_128(u1)->val, BT_UUID_128(u2)->val, 16);
	}
	return BT_UUID_16(u1)->val - BT_UUID_16(u2)->val;
}

extern "C" void bt_uuid_to_str(const struct bt_uuid *uuid, char *str, size_t len)
{
	ARG_UNUSED(uuid);

	snprintk(str, len, "uuid");
}

extern "C" struct bt_addr_le_tmp_str bt_addr_le_tmp_str(const bt_addr_le_t *addr)
{
	struct bt_addr_le_tmp_str str = {};

	ARG_UNUSED(addr);
	snprintk(str.str, sizeof(str.str), "addr");
	return str;
}

static void on_ready(void *context, struct bt_conn *conn, const PlejdBridge::GattHandles *handles)
{
	ARG_UNUSED(conn);

	cb.ready_calls++;
	cb.ready_context = context;
	cb.handles = *handles;
}

static void on_disconnected(void *context, struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(conn);

	cb.disconnected_calls++;
	cb.disconnected_context = context;
	cb.reason = reason;
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	test_discovery_reset();
	memset(&bt, 0, sizeof(bt));
	memset(&cb, 0, sizeof(cb));
}

ZTEST_SUITE(discovery, NULL, NULL, before, NULL, NULL);

static bt_addr_le_t make_addr(uint8_t id)
{
	bt_addr_le_t addr = {};

	addr.type = BT_ADDR_LE_RANDOM;
	addr.a.val[0] = id;
	addr.a.val[1] = id >> 8;
	return addr;
}

/* Delivers one advertisement with a single name record to the scan callback. */
static void advertise(uint16_t id, uint8_t ad_type, uint8_t name_type, const char *name)
{
	uint8_t buf[48];
	struct net_buf_simple ad = {};
	bt_addr_le_t addr = make_addr(id);
	size_t name_len = strlen(name);

	buf[0] = name_len + 1;
	buf[1] = name_type;
	memcpy(&buf[2], name, name_len);
	ad.data = buf;
	ad.len = name_len + 2;
	ad.size = sizeof(buf);
	bt.scan_cb(&addr, -50, ad_type, &ad);
}

static void start_scanning(void)
{
	zassert_equal(test_discovery().Init(on_ready, on_disconnected, &cb), 0);
	zassert_equal(test_discovery().Start(), 0);
	zassert_equal(bt.scan_start_calls, 1);
}

/* Finds a Plejd device so that a connection is created, and marks it connected. */
static void connect_device(void)
{
	start_scanning();
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 1);
	test_conn_connected(fake_conn, 0);
	zassert_equal(bt.discover_calls, 1);
}

static void report_service(void)
{
	struct bt_gatt_service_val service = {};
	struct bt_gatt_attr attr = {};

	service.end_handle = 0x40;
	attr.handle = 0x10;
	attr.user_data = &service;
	zassert_equal(bt.discover->func(fake_conn, &attr, bt.discover), BT_GATT_ITER_STOP);
	zassert_equal(bt.discover->type, BT_GATT_DISCOVER_CHARACTERISTIC);
}

static uint8_t report_characteristic(const struct bt_uuid_128 *uuid, uint16_t value_handle)
{
	struct bt_gatt_chrc chrc = {};
	struct bt_gatt_attr attr = {};

	chrc.uuid = &uuid->uuid;
	chrc.value_handle = value_handle;
	attr.user_data = &chrc;
	return bt.discover->func(fake_conn, &attr, bt.discover);
}

static void end_discovery(void)
{
	zassert_equal(bt.discover->func(fake_conn, NULL, bt.discover), BT_GATT_ITER_STOP);
}

ZTEST(discovery, test_init_and_start_validate_state)
{
	zassert_equal(test_discovery().Init(NULL, on_disconnected), -EINVAL);
	zassert_equal(test_discovery().Init(on_ready, NULL), -EINVAL);
	zassert_equal(test_discovery().Start(), -EINVAL);
	zassert_equal(bt.scan_start_calls, 0);

	start_scanning();
}

ZTEST(discovery, test_scan_start_failure_is_not_fatal)
{
	bt.scan_start_result = -EIO;
	zassert_equal(test_discovery().Init(on_ready, on_disconnected), 0);
	zassert_equal(test_discovery().Start(), 0);
	zassert_equal(bt.scan_start_calls, 1);
}

ZTEST(discovery, test_callbacks_require_initialized_owner)
{
	test_conn_connected(fake_conn, 0);
	test_conn_disconnected(fake_conn, 0);
	zassert_equal(bt.discover_calls, 0);

	zassert_equal(test_discovery().Init(on_ready, on_disconnected), 0);
	PlejdBridge::Discovery another;
	zassert_equal(another.Init(on_ready, on_disconnected), -EALREADY);
}

ZTEST(discovery, test_scan_and_connection_parameters_match_zephyr_defaults)
{
	start_scanning();
	zassert_equal(bt.scan_params.type, BT_LE_SCAN_TYPE_ACTIVE);
	zassert_equal(bt.scan_params.options, BT_LE_SCAN_OPT_FILTER_DUPLICATE);
	zassert_equal(bt.scan_params.interval, BT_GAP_SCAN_FAST_INTERVAL);
	zassert_equal(bt.scan_params.window, BT_GAP_SCAN_FAST_WINDOW);
	zassert_equal(bt.scan_params.timeout, 0);
	zassert_equal(bt.scan_params.interval_coded, 0);
	zassert_equal(bt.scan_params.window_coded, 0);

	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 1);
	zassert_equal(bt.create_params.options, BT_CONN_LE_OPT_NONE);
	zassert_equal(bt.create_params.interval, BT_GAP_SCAN_FAST_INTERVAL);
	zassert_equal(bt.create_params.window, BT_GAP_SCAN_FAST_INTERVAL);
	zassert_equal(bt.create_params.interval_coded, 0);
	zassert_equal(bt.create_params.window_coded, 0);
	zassert_equal(bt.create_params.timeout, 0);
	zassert_equal(bt.conn_params.interval_min, BT_GAP_INIT_CONN_INT_MIN);
	zassert_equal(bt.conn_params.interval_max, BT_GAP_INIT_CONN_INT_MAX);
	zassert_equal(bt.conn_params.latency, 0);
	zassert_equal(bt.conn_params.timeout, BT_GAP_MS_TO_CONN_TIMEOUT(4000));
}

ZTEST(discovery, test_only_plejd_named_devices_are_probed)
{
	start_scanning();
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "Other");
	advertise(2, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh2");
	advertise(3, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_MANUFACTURER_DATA, "P mesh");
	zassert_equal(bt.create_calls, 0);

	advertise(4, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_SHORTENED, "P mesh");
	zassert_equal(bt.create_calls, 1);
}

ZTEST(discovery, test_long_name_is_truncated_not_matched)
{
	start_scanning();
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE,
		  "P mesh and then a very long name");
	zassert_equal(bt.create_calls, 0);
}

ZTEST(discovery, test_only_connectable_advertisements_are_probed)
{
	start_scanning();
	advertise(1, BT_GAP_ADV_TYPE_ADV_NONCONN_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 0);

	advertise(1, BT_GAP_ADV_TYPE_SCAN_RSP, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 1);
	zassert_equal(bt.scan_stop_calls, 1);
	zassert_mem_equal(&bt.created_addr, &(const bt_addr_le_t &)make_addr(1), sizeof(bt_addr_le_t));
}

ZTEST(discovery, test_no_second_connection_while_connected)
{
	connect_device();
	advertise(2, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 1);
}

ZTEST(discovery, test_each_device_is_probed_only_once)
{
	connect_device();
	test_conn_disconnected(fake_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 1);

	advertise(2, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 2);
}

ZTEST(discovery, test_scan_stop_failure_skips_connection)
{
	start_scanning();
	bt.scan_stop_result = -EIO;
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.scan_stop_calls, 1);
	zassert_equal(bt.create_calls, 0);
}

ZTEST(discovery, test_connection_create_failure_restarts_scan)
{
	start_scanning();
	bt.create_result = -ENOMEM;
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 1);
	zassert_equal(bt.scan_start_calls, 2);
}

ZTEST(discovery, test_device_table_limit)
{
	start_scanning();
	/* Not connectable, so the table fills without any connection attempt. */
	for (uint16_t i = 1; i <= MAX_DEVICES + 2; i++) {
		advertise(i, BT_GAP_ADV_TYPE_ADV_NONCONN_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	}
	advertise(MAX_DEVICES + 3, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 0);

	/* Devices that fit in the table can still be probed. */
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	zassert_equal(bt.create_calls, 1);
}

ZTEST(discovery, test_connect_error_restarts_scan)
{
	start_scanning();
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	test_conn_connected(fake_conn, BT_HCI_ERR_UNKNOWN_CONN_ID);

	zassert_equal(bt.unref_calls, 1);
	zassert_equal(bt.scan_start_calls, 2);
	zassert_equal(bt.discover_calls, 0);

	/* A connect error without a pending connection must not unref anything. */
	test_conn_connected(fake_conn, BT_HCI_ERR_UNKNOWN_CONN_ID);
	zassert_equal(bt.unref_calls, 1);
}

ZTEST(discovery, test_connection_of_other_peer_is_ignored)
{
	start_scanning();
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	test_conn_connected(other_conn, 0);
	zassert_equal(bt.discover_calls, 0);
}

ZTEST(discovery, test_connected_starts_service_discovery)
{
	connect_device();
	zassert_equal(bt.discover->type, BT_GATT_DISCOVER_PRIMARY);
	zassert_equal(bt_uuid_cmp(&bt.discover_uuid.uuid, &PlejdBridge::Uuids::kService.uuid), 0);
	zassert_equal(bt.discover->start_handle, BT_ATT_FIRST_ATTRIBUTE_HANDLE);
	zassert_equal(bt.discover->end_handle, BT_ATT_LAST_ATTRIBUTE_HANDLE);
}

ZTEST(discovery, test_service_discovery_start_failure_disconnects)
{
	start_scanning();
	advertise(1, BT_GAP_ADV_TYPE_ADV_IND, BT_DATA_NAME_COMPLETE, "P mesh");
	bt.discover_result = -ENOMEM;
	test_conn_connected(fake_conn, 0);

	zassert_equal(bt.disconnect_calls, 1);
	zassert_equal(bt.disconnect_reason, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
}

ZTEST(discovery, test_missing_service_disconnects)
{
	connect_device();
	end_discovery();

	zassert_equal(bt.disconnect_calls, 1);
	zassert_equal(cb.ready_calls, 0);
}

ZTEST(discovery, test_late_discovery_completion_after_disconnect_is_ignored)
{
	connect_device();
	test_conn_disconnected(fake_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);

	end_discovery();

	zassert_equal(bt.disconnect_calls, 0);
	zassert_equal(cb.ready_calls, 0);
}

ZTEST(discovery, test_full_discovery_reports_all_handles)
{
	connect_device();
	report_service();
	zassert_equal(bt.discover->start_handle, 0x11);
	zassert_equal(bt.discover->end_handle, 0x40);

	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kLightlevel, 0x12), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kData, 0x14), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kLastdata, 0x16), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kAuth, 0x18), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kPing, 0x1a), BT_GATT_ITER_CONTINUE);
	zassert_equal(cb.ready_calls, 0);
	end_discovery();

	zassert_equal(cb.ready_calls, 1);
	zassert_equal(cb.ready_context, &cb);
	zassert_equal(bt.disconnect_calls, 0);
	zassert_equal(cb.handles.service_end, 0x40);
	zassert_equal(cb.handles.lightlevel, 0x12);
	zassert_equal(cb.handles.data, 0x14);
	zassert_equal(cb.handles.lastdata, 0x16);
	zassert_equal(cb.handles.auth, 0x18);
	zassert_equal(cb.handles.ping, 0x1a);
}

ZTEST(discovery, test_unrelated_characteristics_are_ignored)
{
	struct bt_uuid_128 unrelated = {};

	unrelated.uuid.type = BT_UUID_TYPE_128;
	unrelated.val[0] = 0xee;

	connect_device();
	report_service();
	zassert_equal(report_characteristic(&unrelated, 0x13), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kLightlevel, 0x12), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kData, 0x14), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kLastdata, 0x16), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kAuth, 0x18), BT_GATT_ITER_CONTINUE);
	zassert_equal(report_characteristic(&PlejdBridge::Uuids::kPing, 0x1a), BT_GATT_ITER_CONTINUE);
	end_discovery();

	zassert_equal(cb.ready_calls, 1);
}

ZTEST(discovery, test_each_missing_characteristic_disconnects)
{
	const struct bt_uuid_128 *all[] = {
		&PlejdBridge::Uuids::kLightlevel, &PlejdBridge::Uuids::kData, &PlejdBridge::Uuids::kLastdata,
		&PlejdBridge::Uuids::kAuth,	&PlejdBridge::Uuids::kPing,
	};

	for (size_t missing = 0; missing < ARRAY_SIZE(all); missing++) {
		before(NULL);
		connect_device();
		report_service();
		for (size_t i = 0; i < ARRAY_SIZE(all); i++) {
			if (i != missing) {
				report_characteristic(all[i], 0x20 + i);
			}
		}
		end_discovery();

		zassert_equal(cb.ready_calls, 0, "characteristic %zu", missing);
		zassert_equal(bt.disconnect_calls, 1, "characteristic %zu", missing);
	}
}

ZTEST(discovery, test_characteristic_discovery_start_failure_disconnects)
{
	connect_device();
	bt.discover_result = -ENOMEM;
	struct bt_gatt_service_val service = {};
	struct bt_gatt_attr attr = {};

	service.end_handle = 0x40;
	attr.handle = 0x10;
	attr.user_data = &service;
	bt.discover->func(fake_conn, &attr, bt.discover);

	zassert_equal(bt.disconnect_calls, 1);
}

ZTEST(discovery, test_unexpected_discovery_completion_disconnects)
{
	connect_device();
	bt.discover->type = BT_GATT_DISCOVER_DESCRIPTOR;
	end_discovery();
	zassert_equal(bt.disconnect_calls, 1);
}

ZTEST(discovery, test_unexpected_attribute_type_is_ignored)
{
	struct bt_gatt_attr attr = {};

	connect_device();
	bt.discover->type = BT_GATT_DISCOVER_DESCRIPTOR;
	zassert_equal(bt.discover->func(fake_conn, &attr, bt.discover), BT_GATT_ITER_STOP);
	zassert_equal(bt.disconnect_calls, 0);
}

ZTEST(discovery, test_disconnected_notifies_and_rescans)
{
	connect_device();
	test_conn_disconnected(fake_conn, 0x13);

	zassert_equal(cb.disconnected_calls, 1);
	zassert_equal(cb.disconnected_context, &cb);
	zassert_equal(cb.reason, 0x13);
	zassert_equal(bt.unref_calls, 1);
	zassert_equal(bt.scan_start_calls, 2);
}

ZTEST(discovery, test_disconnect_of_other_peer_is_ignored)
{
	connect_device();
	test_conn_disconnected(other_conn, 0x13);

	zassert_equal(cb.disconnected_calls, 0);
	zassert_equal(bt.unref_calls, 0);
}

ZTEST(discovery, test_explicit_disconnect)
{
	connect_device();
	test_discovery().Disconnect(NULL);
	test_discovery().Disconnect(other_conn);
	zassert_equal(bt.disconnect_calls, 0);

	test_discovery().Disconnect(fake_conn);
	zassert_equal(bt.disconnect_calls, 1);

	/* Already-disconnected errors are expected and must not break anything. */
	bt.disconnect_result = -ENOTCONN;
	test_discovery().Disconnect(fake_conn);
	bt.disconnect_result = -EIO;
	test_discovery().Disconnect(fake_conn);
	zassert_equal(bt.disconnect_calls, 3);
}
