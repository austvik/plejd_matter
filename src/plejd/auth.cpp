#include <errno.h>
#include <string.h>

#include <psa/crypto.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>

#include "auth.h"
#include "crypto.h"
#include "plejd_config.h"

LOG_MODULE_REGISTER(plejd_auth, LOG_LEVEL_INF);

void PlejdBridge::Auth::WriteComplete(struct bt_conn *conn, uint8_t err,
				struct bt_gatt_write_params *params)
{
	CONTAINER_OF(params, Auth, mWriteParams)->OnWriteComplete(conn, err, params);
}

uint8_t PlejdBridge::Auth::ReadComplete(struct bt_conn *conn, uint8_t err,
				  struct bt_gatt_read_params *params,
				  const void *data, uint16_t length)
{
	return CONTAINER_OF(params, Auth, mReadParams)->OnReadComplete(conn, err, params,
								      data, length);
}

void PlejdBridge::Auth::Finish(int status)
{
	struct bt_conn *conn = mConn;
	CompleteCallback complete = mComplete;
	void *context = mCompleteContext;

	mConn = nullptr;
	mComplete = nullptr;
	mCompleteContext = nullptr;
	mWriteStage = WriteStage::None;
	mReadStage = ReadStage::None;
	mReadBufferLength = 0;
	memset(mReadBuffer, 0, sizeof(mReadBuffer));
	memset(mAuthResponseValue, 0, sizeof(mAuthResponseValue));

	if (complete != nullptr) {
		complete(context, conn, status);
	}
}

int PlejdBridge::Auth::CalculateResponse(
	const uint8_t challenge[Crypto::kKeySize],
	uint8_t response[Crypto::kKeySize])
{
	uint8_t input[Crypto::kKeySize];
	uint8_t digest[32];
	size_t digest_length = 0;
	psa_status_t status;

	for (size_t i = 0; i < sizeof(input); i++) {
		input[i] = Config::kCryptoKey[i] ^ challenge[i];
	}

	status = psa_hash_compute(PSA_ALG_SHA_256, input, sizeof(input), digest,
				  sizeof(digest), &digest_length);
	memset(input, 0, sizeof(input));
	if (status != PSA_SUCCESS || digest_length != sizeof(digest)) {
		memset(digest, 0, sizeof(digest));
		return -EIO;
	}

	for (size_t i = 0; i < Crypto::kKeySize; i++) {
		response[i] = digest[i] ^ digest[i + Crypto::kKeySize];
	}
	memset(digest, 0, sizeof(digest));
	return 0;
}

void PlejdBridge::Auth::OnWriteComplete(struct bt_conn *conn, uint8_t err,
				   struct bt_gatt_write_params *params)
{
	WriteStage completed_stage = mWriteStage;

	ARG_UNUSED(params);

	if (conn != mConn) {
		return;
	}
	/* Only one completion is expected per write; a repeat must fail. */
	mWriteStage = WriteStage::None;
	if (err) {
		LOG_ERR("Plejd authentication write failed: %u", err);
		Finish(-EIO);
		return;
	}

	switch (completed_stage) {
	case WriteStage::Start:
		LOG_INF("Plejd authentication challenge requested");
		if (StartRead(mAuthHandle, ReadStage::Challenge)) {
			Finish(-EIO);
		}
		break;
	case WriteStage::Response:
		memset(mAuthResponseValue, 0, sizeof(mAuthResponseValue));
		mPingValue = static_cast<uint8_t>(sys_rand32_get());
		if (StartWrite(mPingHandle, &mPingValue,
			       sizeof(mPingValue), WriteStage::Ping)) {
			Finish(-EIO);
		}
		break;
	case WriteStage::Ping:
		if (StartRead(mPingHandle, ReadStage::Ping)) {
			Finish(-EIO);
		}
		break;
	case WriteStage::None:
	default:
		LOG_ERR("Unexpected Plejd authentication write completion, stage %d",
			static_cast<int>(completed_stage));
		Finish(-EIO);
		break;
	}
}

int PlejdBridge::Auth::StartWrite(uint16_t handle, const uint8_t *data, uint16_t length,
			    WriteStage stage)
{
	mWriteParams = {
		.func = WriteComplete,
		.handle = handle,
		.data = data,
		.length = length,
	};
	mWriteStage = stage;

	int err = bt_gatt_write(mConn, &mWriteParams);
	if (err) {
		mWriteStage = WriteStage::None;
		LOG_ERR("Starting Plejd authentication write failed: %d", err);
	}
	return err;
}

uint8_t PlejdBridge::Auth::OnReadComplete(struct bt_conn *conn, uint8_t err,
				    struct bt_gatt_read_params *params,
				    const void *data, uint16_t length)
{
	ARG_UNUSED(params);

	if (conn != mConn) {
		return BT_GATT_ITER_STOP;
	}
	if (err) {
		LOG_ERR("Plejd authentication read failed: %u", err);
		Finish(-EIO);
		return BT_GATT_ITER_STOP;
	}

	if (data != nullptr) {
		if (mReadBufferLength + length > sizeof(mReadBuffer)) {
			LOG_ERR("Plejd authentication value exceeded expected size");
			Finish(-EMSGSIZE);
			return BT_GATT_ITER_STOP;
		}

		memcpy(&mReadBuffer[mReadBufferLength], data, length);
		mReadBufferLength += length;
		return BT_GATT_ITER_CONTINUE;
	}

	ReadStage completed_stage = mReadStage;
	mReadStage = ReadStage::None;

	if (completed_stage == ReadStage::Challenge) {
		if (mReadBufferLength != sizeof(mReadBuffer)) {
			LOG_ERR("Plejd authentication challenge has unexpected length: %u",
				static_cast<unsigned int>(mReadBufferLength));
			Finish(-EMSGSIZE);
			return BT_GATT_ITER_STOP;
		}

		int status = CalculateResponse(mReadBuffer, mAuthResponseValue);
		memset(mReadBuffer, 0, sizeof(mReadBuffer));
		if (status) {
			LOG_ERR("Could not calculate Plejd authentication response");
			Finish(status);
			return BT_GATT_ITER_STOP;
		}

		LOG_INF("Plejd authentication challenge received");
		if (StartWrite(mAuthHandle, mAuthResponseValue,
			       sizeof(mAuthResponseValue), WriteStage::Response)) {
			Finish(-EIO);
		}
	} else if (completed_stage == ReadStage::Ping) {
		bool valid = mReadBufferLength == 1U &&
			     mReadBuffer[0] == static_cast<uint8_t>(mPingValue + 1U);

		memset(mReadBuffer, 0, sizeof(mReadBuffer));
		if (!valid) {
			LOG_ERR("Plejd authentication ping check failed");
			Finish(-EACCES);
			return BT_GATT_ITER_STOP;
		}

		LOG_INF("Plejd GATT authentication succeeded");
		Finish(0);
	} else {
		LOG_ERR("Unexpected Plejd authentication read completion, stage %d",
			static_cast<int>(completed_stage));
		Finish(-EIO);
	}

	return BT_GATT_ITER_STOP;
}

int PlejdBridge::Auth::StartRead(uint16_t handle, ReadStage stage)
{
	mReadParams = {
		.func = ReadComplete,
		.handle_count = 1,
		.single = {
			.handle = handle,
			.offset = 0,
		},
	};
	mReadBufferLength = 0;
	memset(mReadBuffer, 0, sizeof(mReadBuffer));
	mReadStage = stage;

	int err = bt_gatt_read(mConn, &mReadParams);
	if (err) {
		mReadStage = ReadStage::None;
		LOG_ERR("Starting Plejd authentication read failed: %d", err);
	}
	return err;
}

int PlejdBridge::Auth::Start(struct bt_conn *conn, uint16_t auth_handle,
		       uint16_t ping_handle, CompleteCallback complete, void *context)
{
	if (conn == nullptr || auth_handle == 0U || ping_handle == 0U ||
	    complete == nullptr) {
		return -EINVAL;
	}
	if (mConn != nullptr) {
		return -EBUSY;
	}

	mConn = conn;
	mAuthHandle = auth_handle;
	mPingHandle = ping_handle;
	mComplete = complete;
	mCompleteContext = context;
	LOG_INF("Starting Plejd GATT authentication");

	int err = StartWrite(mAuthHandle, &mAuthStartValue,
			     sizeof(mAuthStartValue), WriteStage::Start);
	if (err) {
		mConn = nullptr;
		mComplete = nullptr;
		mCompleteContext = nullptr;
	}
	return err;
}

void PlejdBridge::Auth::Cancel(struct bt_conn *conn)
{
	if (conn != mConn) {
		return;
	}

	mConn = nullptr;
	mComplete = nullptr;
	mCompleteContext = nullptr;
	mWriteStage = WriteStage::None;
	mReadStage = ReadStage::None;
	mReadBufferLength = 0;
	memset(mReadBuffer, 0, sizeof(mReadBuffer));
	memset(mAuthResponseValue, 0, sizeof(mAuthResponseValue));
}
