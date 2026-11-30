#include <errno.h>
#include <string.h>

#include <psa/crypto.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>

#include "auth.h"
#include "plejd.h"
#include "plejd_crypto.h"
#include "plejd_config.h"

LOG_MODULE_REGISTER(plejd_auth, LOG_LEVEL_INF);

enum auth_write_stage {
	AUTH_WRITE_NONE,
	AUTH_WRITE_START,
	AUTH_WRITE_RESPONSE,
	AUTH_WRITE_PING,
};

enum auth_read_stage {
	AUTH_READ_NONE,
	AUTH_READ_CHALLENGE,
	AUTH_READ_PING,
};

static struct bt_conn *auth_conn;
static plejd_auth_complete_cb auth_complete;
static uint16_t auth_value_handle;
static uint16_t ping_value_handle;
static enum auth_write_stage write_stage;
static enum auth_read_stage read_stage;
static struct bt_gatt_write_params write_params;
static struct bt_gatt_read_params read_params;
static uint8_t read_buffer[PLEJD_CRYPTO_KEY_SIZE];
static size_t read_buffer_length;
static uint8_t auth_start_value;
static uint8_t auth_response_value[PLEJD_CRYPTO_KEY_SIZE];
static uint8_t ping_value;

static void finish_authentication(int status)
{
	struct bt_conn *conn = auth_conn;
	plejd_auth_complete_cb complete = auth_complete;

	auth_conn = NULL;
	auth_complete = NULL;
	write_stage = AUTH_WRITE_NONE;
	read_stage = AUTH_READ_NONE;
	read_buffer_length = 0;
	memset(read_buffer, 0, sizeof(read_buffer));
	memset(auth_response_value, 0, sizeof(auth_response_value));

	if (complete != NULL) {
		complete(conn, status);
	}
}

static int calculate_auth_response(
	const uint8_t challenge[PLEJD_CRYPTO_KEY_SIZE],
	uint8_t response[PLEJD_CRYPTO_KEY_SIZE])
{
	uint8_t input[PLEJD_CRYPTO_KEY_SIZE];
	uint8_t digest[32];
	size_t digest_length = 0;
	psa_status_t status;

	for (size_t i = 0; i < sizeof(input); i++) {
		input[i] = plejd_crypto_key[i] ^ challenge[i];
	}

	status = psa_hash_compute(PSA_ALG_SHA_256, input, sizeof(input), digest,
				  sizeof(digest), &digest_length);
	memset(input, 0, sizeof(input));
	if (status != PSA_SUCCESS || digest_length != sizeof(digest)) {
		memset(digest, 0, sizeof(digest));
		return -EIO;
	}

	for (size_t i = 0; i < PLEJD_CRYPTO_KEY_SIZE; i++) {
		response[i] = digest[i] ^ digest[i + PLEJD_CRYPTO_KEY_SIZE];
	}
	memset(digest, 0, sizeof(digest));
	return 0;
}

static int start_read(uint16_t handle, enum auth_read_stage stage);
static int start_write(uint16_t handle, const uint8_t *data, uint16_t length,
		       enum auth_write_stage stage);

static void write_complete(struct bt_conn *conn, uint8_t err,
			   struct bt_gatt_write_params *params)
{
	enum auth_write_stage completed_stage = write_stage;

	ARG_UNUSED(params);

	if (conn != auth_conn) {
		return;
	}
	/* Only one completion is expected per write; a repeat must fail. */
	write_stage = AUTH_WRITE_NONE;
	if (err) {
		LOG_ERR("Plejd authentication write failed: %u", err);
		finish_authentication(-EIO);
		return;
	}

	switch (completed_stage) {
	case AUTH_WRITE_START:
		LOG_INF("Plejd authentication challenge requested");
		if (start_read(auth_value_handle, AUTH_READ_CHALLENGE)) {
			finish_authentication(-EIO);
		}
		break;
	case AUTH_WRITE_RESPONSE:
		memset(auth_response_value, 0, sizeof(auth_response_value));
		ping_value = (uint8_t)sys_rand32_get();
		if (start_write(ping_value_handle, &ping_value,
				sizeof(ping_value), AUTH_WRITE_PING)) {
			finish_authentication(-EIO);
		}
		break;
	case AUTH_WRITE_PING:
		if (start_read(ping_value_handle, AUTH_READ_PING)) {
			finish_authentication(-EIO);
		}
		break;
	case AUTH_WRITE_NONE:
	default:
		LOG_ERR("Unexpected Plejd authentication write completion, stage %d",
			(int)completed_stage);
		finish_authentication(-EIO);
		break;
	}
}

static int start_write(uint16_t handle, const uint8_t *data, uint16_t length,
		       enum auth_write_stage stage)
{
	memset(&write_params, 0, sizeof(write_params));
	write_params.func = write_complete;
	write_params.handle = handle;
	write_params.data = data;
	write_params.length = length;
	write_stage = stage;

	int err = bt_gatt_write(auth_conn, &write_params);
	if (err) {
		write_stage = AUTH_WRITE_NONE;
		LOG_ERR("Starting Plejd authentication write failed: %d", err);
	}
	return err;
}

static uint8_t read_complete(struct bt_conn *conn, uint8_t err,
			     struct bt_gatt_read_params *params,
			     const void *data, uint16_t length)
{
	ARG_UNUSED(params);

	if (conn != auth_conn) {
		return BT_GATT_ITER_STOP;
	}
	if (err) {
		LOG_ERR("Plejd authentication read failed: %u", err);
		finish_authentication(-EIO);
		return BT_GATT_ITER_STOP;
	}

	if (data != NULL) {
		if (read_buffer_length + length > sizeof(read_buffer)) {
			LOG_ERR("Plejd authentication value exceeded expected size");
			finish_authentication(-EMSGSIZE);
			return BT_GATT_ITER_STOP;
		}

		memcpy(&read_buffer[read_buffer_length], data, length);
		read_buffer_length += length;
		return BT_GATT_ITER_CONTINUE;
	}

	enum auth_read_stage completed_stage = read_stage;
	read_stage = AUTH_READ_NONE;

	if (completed_stage == AUTH_READ_CHALLENGE) {
		if (read_buffer_length != sizeof(read_buffer)) {
			LOG_ERR("Plejd authentication challenge has unexpected length: %u",
				(unsigned int)read_buffer_length);
			finish_authentication(-EMSGSIZE);
			return BT_GATT_ITER_STOP;
		}

		int status = calculate_auth_response(read_buffer,
						     auth_response_value);
		memset(read_buffer, 0, sizeof(read_buffer));
		if (status) {
			LOG_ERR("Could not calculate Plejd authentication response");
			finish_authentication(status);
			return BT_GATT_ITER_STOP;
		}

		LOG_INF("Plejd authentication challenge received");
		if (start_write(auth_value_handle, auth_response_value,
				sizeof(auth_response_value),
				AUTH_WRITE_RESPONSE)) {
			finish_authentication(-EIO);
		}
	} else if (completed_stage == AUTH_READ_PING) {
		bool valid = read_buffer_length == 1U &&
			     read_buffer[0] == (uint8_t)(ping_value + 1U);

		memset(read_buffer, 0, sizeof(read_buffer));
		if (!valid) {
			LOG_ERR("Plejd authentication ping check failed");
			finish_authentication(-EACCES);
			return BT_GATT_ITER_STOP;
		}

		LOG_INF("Plejd GATT authentication succeeded");
		finish_authentication(0);
	} else {
		LOG_ERR("Unexpected Plejd authentication read completion, stage %d",
			(int)completed_stage);
		finish_authentication(-EIO);
	}

	return BT_GATT_ITER_STOP;
}

static int start_read(uint16_t handle, enum auth_read_stage stage)
{
	memset(&read_params, 0, sizeof(read_params));
	read_params.func = read_complete;
	read_params.handle_count = 1;
	read_params.single.handle = handle;
	read_params.single.offset = 0;
	read_buffer_length = 0;
	memset(read_buffer, 0, sizeof(read_buffer));
	read_stage = stage;

	int err = bt_gatt_read(auth_conn, &read_params);
	if (err) {
		read_stage = AUTH_READ_NONE;
		LOG_ERR("Starting Plejd authentication read failed: %d", err);
	}
	return err;
}

int plejd_auth_start(struct bt_conn *conn, uint16_t auth_handle,
		     uint16_t ping_handle, plejd_auth_complete_cb complete)
{
	if (conn == NULL || auth_handle == 0U || ping_handle == 0U ||
	    complete == NULL) {
		return -EINVAL;
	}
	if (auth_conn != NULL) {
		return -EBUSY;
	}

	auth_conn = conn;
	auth_value_handle = auth_handle;
	ping_value_handle = ping_handle;
	auth_complete = complete;
	LOG_INF("Starting Plejd GATT authentication");

	int err = start_write(auth_value_handle, &auth_start_value,
			      sizeof(auth_start_value), AUTH_WRITE_START);
	if (err) {
		auth_conn = NULL;
		auth_complete = NULL;
	}
	return err;
}

void plejd_auth_cancel(struct bt_conn *conn)
{
	if (conn != auth_conn) {
		return;
	}

	auth_conn = NULL;
	auth_complete = NULL;
	write_stage = AUTH_WRITE_NONE;
	read_stage = AUTH_READ_NONE;
	read_buffer_length = 0;
	memset(read_buffer, 0, sizeof(read_buffer));
	memset(auth_response_value, 0, sizeof(auth_response_value));
}
