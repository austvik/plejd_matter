#include <errno.h>
#include <string.h>

#include <psa/crypto.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/ztest.h>

#include "plejd_config.h"

#include "plejd/auth.h"

#define AUTH_HANDLE 0x0011
#define PING_HANDLE 0x0022
#define KEY_SIZE 16

const std::array<uint8_t, 16> PlejdBridge::Config::kCryptoKey = {
	0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7,
	0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf,
};

static const uint8_t challenge[KEY_SIZE] = {
	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
	0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
};

/* SHA-256(key ^ challenge), with the two halves XORed together. */
static const uint8_t expected_response[KEY_SIZE] = {
	0xfd, 0xbd, 0x2e, 0x40, 0x2d, 0xd7, 0x27, 0x4a,
	0xeb, 0xa3, 0xa2, 0xe8, 0x49, 0xdb, 0x29, 0x96,
};

static psa_status_t hash_result;

extern "C" psa_status_t __real_psa_hash_compute(psa_algorithm_t alg, const uint8_t *input,
						size_t input_length, uint8_t *hash,
						size_t hash_size, size_t *hash_length);

extern "C" psa_status_t __wrap_psa_hash_compute(psa_algorithm_t alg, const uint8_t *input,
						size_t input_length, uint8_t *hash,
						size_t hash_size, size_t *hash_length)
{
	if (hash_result != PSA_SUCCESS) {
		return hash_result;
	}
	return __real_psa_hash_compute(alg, input, input_length, hash, hash_size, hash_length);
}

static struct bt_conn *const conn = reinterpret_cast<struct bt_conn *>(0x1000);
static struct bt_conn *const other_conn = reinterpret_cast<struct bt_conn *>(0x2000);
static PlejdBridge::Auth auth;

static struct {
	int write_calls;
	int read_calls;
	int write_result;
	int read_result;
	struct bt_gatt_write_params write;
	struct bt_gatt_read_params read;
	struct bt_gatt_write_params *write_params;
	struct bt_gatt_read_params *read_params;
	uint8_t write_data[KEY_SIZE];
	uint16_t write_length;
} gatt;

static struct {
	int calls;
	struct bt_conn *conn;
	int status;
	void *context;
} done;

extern "C" int bt_gatt_write(struct bt_conn *c, struct bt_gatt_write_params *params)
{
	ARG_UNUSED(c);

	gatt.write_calls++;
	if (gatt.write_result) {
		return gatt.write_result;
	}
	gatt.write = *params;
	gatt.write_params = params;
	/* Authentication clears its buffers after use, so keep a copy of the payload. */
	gatt.write_length = params->length;
	memcpy(gatt.write_data, params->data, params->length);
	return 0;
}

extern "C" int bt_gatt_read(struct bt_conn *c, struct bt_gatt_read_params *params)
{
	ARG_UNUSED(c);

	gatt.read_calls++;
	if (gatt.read_result) {
		return gatt.read_result;
	}
	gatt.read = *params;
	gatt.read_params = params;
	return 0;
}

static void on_done(void *context, struct bt_conn *c, int status)
{
	done.calls++;
	done.conn = c;
	done.status = status;
	done.context = context;
}

static int restart_status;

static void restart_on_done(void *context, struct bt_conn *c, int status)
{
	on_done(context, c, status);
	restart_status = auth.Start(other_conn, AUTH_HANDLE,
						      PING_HANDLE, on_done);
}

static void complete_write(struct bt_conn *c, uint8_t err)
{
	gatt.write.func(c, err, gatt.write_params);
}

/* Delivers a value in chunks, then the NULL-data notification that ends a read. */
static void complete_read(const uint8_t *data, size_t length, size_t chunk)
{
	for (size_t off = 0; off < length; off += chunk) {
		size_t n = MIN(chunk, length - off);

		gatt.read.func(conn, 0, gatt.read_params, data + off, n);
	}
	gatt.read.func(conn, 0, gatt.read_params, NULL, 0);
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	auth.Cancel(conn);
	auth.Cancel(other_conn);
	memset(&gatt, 0, sizeof(gatt));
	memset(&done, 0, sizeof(done));
	hash_result = PSA_SUCCESS;
}

static void *suite_setup(void)
{
	zassert_equal(psa_crypto_init(), PSA_SUCCESS);
	return NULL;
}

ZTEST_SUITE(auth, NULL, suite_setup, before, NULL, NULL);

ZTEST(auth, test_completion_receives_context)
{
	int context;
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done, &context), 0);
	complete_write(conn, 1);
	zassert_equal(done.calls, 1);
	zassert_equal(done.context, &context);
}

ZTEST(auth, test_callbacks_route_to_independent_instances)
{
	PlejdBridge::Auth other;
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	auto *first_write = gatt.write_params;
	zassert_equal(other.Start(other_conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	auto *second_write = gatt.write_params;
	zassert_not_equal(first_write, second_write);

	first_write->func(conn, 0, first_write);
	auto *first_read = gatt.read_params;
	second_write->func(other_conn, 0, second_write);
	auto *second_read = gatt.read_params;
	zassert_not_equal(first_read, second_read);

	second_read->func(other_conn, BT_ATT_ERR_UNLIKELY, second_read, NULL, 0);
	zassert_equal(done.calls, 1);
	zassert_equal(done.conn, other_conn);
	first_read->func(conn, BT_ATT_ERR_UNLIKELY, first_read, NULL, 0);
	zassert_equal(done.calls, 2);
	zassert_equal(done.conn, conn);
}

/* Runs the handshake up to the point where the challenge read is requested. */
static void start_until_challenge_read(void)
{
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	complete_write(conn, 0);
	zassert_equal(gatt.read.single.handle, AUTH_HANDLE);
}

ZTEST(auth, test_rejects_invalid_arguments)
{
	zassert_equal(auth.Start(NULL, AUTH_HANDLE, PING_HANDLE, on_done), -EINVAL);
	zassert_equal(auth.Start(conn, 0, PING_HANDLE, on_done), -EINVAL);
	zassert_equal(auth.Start(conn, AUTH_HANDLE, 0, on_done), -EINVAL);
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, NULL), -EINVAL);
	zassert_equal(gatt.write_calls, 0);
}

ZTEST(auth, test_full_handshake_succeeds)
{
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);

	/* Step 1: write 0x00 to the auth characteristic to request a challenge. */
	zassert_equal(gatt.write.handle, AUTH_HANDLE);
	zassert_equal(gatt.write_length, 1);
	zassert_equal(gatt.write_data[0], 0);
	complete_write(conn, 0);

	/* Step 2: read the challenge (delivered in two chunks) and answer it. */
	zassert_equal(gatt.read.single.handle, AUTH_HANDLE);
	complete_read(challenge, sizeof(challenge), 8);
	zassert_equal(gatt.write.handle, AUTH_HANDLE);
	zassert_equal(gatt.write_length, KEY_SIZE);
	zassert_mem_equal(gatt.write_data, expected_response, KEY_SIZE);
	complete_write(conn, 0);

	/* Step 3: ping; the device must answer with the ping byte plus one. */
	zassert_equal(gatt.write.handle, PING_HANDLE);
	zassert_equal(gatt.write_length, 1);
	uint8_t reply = (uint8_t)(gatt.write_data[0] + 1U);

	zassert_equal(done.calls, 0);
	complete_write(conn, 0);
	zassert_equal(gatt.read.single.handle, PING_HANDLE);
	complete_read(&reply, 1, 1);

	zassert_equal(done.calls, 1);
	zassert_equal(done.conn, conn);
	zassert_equal(done.status, 0);
}

ZTEST(auth, test_start_while_busy_is_rejected)
{
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	zassert_equal(auth.Start(other_conn, AUTH_HANDLE, PING_HANDLE, on_done), -EBUSY);
	zassert_equal(gatt.write_calls, 1);
}

ZTEST(auth, test_start_submit_failure_releases_state)
{
	gatt.write_result = -ENOMEM;
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), -ENOMEM);
	zassert_equal(done.calls, 0);

	gatt.write_result = 0;
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
}

ZTEST(auth, test_write_error_fails_authentication)
{
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	complete_write(conn, BT_ATT_ERR_UNLIKELY);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
}

ZTEST(auth, test_completion_can_start_another_authentication)
{
	restart_status = -1;
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE,
						    restart_on_done), 0);
	complete_write(conn, BT_ATT_ERR_UNLIKELY);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
	zassert_equal(restart_status, 0);
	zassert_equal(gatt.write_calls, 2);
	complete_write(other_conn, 0);
	zassert_equal(gatt.read_calls, 1);
	auth.Cancel(other_conn);
}

ZTEST(auth, test_challenge_read_submit_failure)
{
	gatt.read_result = -ENOMEM;
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	complete_write(conn, 0);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
}

ZTEST(auth, test_read_error_fails_authentication)
{
	start_until_challenge_read();
	gatt.read.func(conn, BT_ATT_ERR_UNLIKELY, gatt.read_params, NULL, 0);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
}

ZTEST(auth, test_short_challenge_is_rejected)
{
	start_until_challenge_read();
	complete_read(challenge, KEY_SIZE - 1, KEY_SIZE);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EMSGSIZE);
}

ZTEST(auth, test_oversized_challenge_is_rejected)
{
	start_until_challenge_read();
	gatt.read.func(conn, 0, gatt.read_params, challenge, KEY_SIZE);
	gatt.read.func(conn, 0, gatt.read_params, challenge, 1);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EMSGSIZE);
}

ZTEST(auth, test_hash_failure_fails_authentication)
{
	start_until_challenge_read();
	hash_result = PSA_ERROR_GENERIC_ERROR;
	complete_read(challenge, sizeof(challenge), KEY_SIZE);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
	/* No response may be written when the hash could not be computed. */
	zassert_equal(gatt.write_calls, 1);
}

ZTEST(auth, test_response_write_submit_failure)
{
	start_until_challenge_read();
	gatt.write_result = -ENOMEM;
	complete_read(challenge, sizeof(challenge), KEY_SIZE);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
}

ZTEST(auth, test_ping_write_submit_failure)
{
	start_until_challenge_read();
	complete_read(challenge, sizeof(challenge), KEY_SIZE);
	gatt.write_result = -ENOMEM;
	complete_write(conn, 0);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
}

ZTEST(auth, test_ping_read_submit_failure)
{
	start_until_challenge_read();
	complete_read(challenge, sizeof(challenge), KEY_SIZE);
	complete_write(conn, 0);
	gatt.read_result = -ENOMEM;
	complete_write(conn, 0);

	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
}

ZTEST(auth, test_wrong_ping_reply_is_rejected)
{
	start_until_challenge_read();
	complete_read(challenge, sizeof(challenge), KEY_SIZE);
	complete_write(conn, 0);
	complete_write(conn, 0);

	uint8_t wrong = (uint8_t)(gatt.write_data[0] + 2U);

	complete_read(&wrong, 1, 1);
	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EACCES);
}

ZTEST(auth, test_cancel_stops_callbacks_and_allows_restart)
{
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	auth.Cancel(conn);

	complete_write(conn, 0);
	zassert_equal(done.calls, 0);
	zassert_equal(gatt.read_calls, 0);

	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
}

ZTEST(auth, test_cancel_of_other_connection_is_ignored)
{
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	auth.Cancel(other_conn);

	complete_write(conn, 0);
	zassert_equal(gatt.read_calls, 1);
}

ZTEST(auth, test_callbacks_for_other_connection_are_ignored)
{
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	complete_write(other_conn, BT_ATT_ERR_UNLIKELY);

	zassert_equal(done.calls, 0);
	zassert_equal(gatt.read_calls, 0);
}

ZTEST(auth, test_read_from_other_connection_is_ignored)
{
	start_until_challenge_read();
	gatt.read.func(other_conn, BT_ATT_ERR_UNLIKELY, gatt.read_params, NULL, 0);

	zassert_equal(done.calls, 0);
	complete_read(challenge, sizeof(challenge), KEY_SIZE);
	zassert_mem_equal(gatt.write_data, expected_response, KEY_SIZE);
}

ZTEST(auth, test_duplicate_write_completion_fails_authentication)
{
	zassert_equal(auth.Start(conn, AUTH_HANDLE, PING_HANDLE, on_done), 0);
	complete_write(conn, 0);
	zassert_equal(gatt.read_calls, 1);

	/* A second completion for the same write must not advance the handshake. */
	complete_write(conn, 0);
	zassert_equal(done.calls, 1);
	zassert_equal(done.status, -EIO);
	zassert_equal(gatt.read_calls, 1);
}
