#pragma once

#include <stddef.h>
#include <stdint.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>

#include "crypto.h"

namespace PlejdBridge {

class Auth {
public:
	using CompleteCallback = void (*)(void *context, struct bt_conn *conn, int status);

	Auth() = default;
	Auth(const Auth &) = delete;
	Auth &operator=(const Auth &) = delete;
	[[nodiscard]] int Start(struct bt_conn *conn, uint16_t auth_handle,
				uint16_t ping_handle, CompleteCallback complete, void *context = nullptr);
	void Cancel(struct bt_conn *conn);

private:
	enum class WriteStage { None, Start, Response, Ping };
	enum class ReadStage { None, Challenge, Ping };

	void Finish(int status);
	static int CalculateResponse(const uint8_t *challenge, uint8_t *response);
	int StartRead(uint16_t handle, ReadStage stage);
	int StartWrite(uint16_t handle, const uint8_t *data, uint16_t length,
		       WriteStage stage);
	void OnWriteComplete(struct bt_conn *conn, uint8_t err,
			     struct bt_gatt_write_params *params);
	uint8_t OnReadComplete(struct bt_conn *conn, uint8_t err,
			       struct bt_gatt_read_params *params,
			       const void *data, uint16_t length);
	static void WriteComplete(struct bt_conn *conn, uint8_t err,
				  struct bt_gatt_write_params *params);
	static uint8_t ReadComplete(struct bt_conn *conn, uint8_t err,
				    struct bt_gatt_read_params *params,
				    const void *data, uint16_t length);

	struct bt_conn *mConn{};
	CompleteCallback mComplete{};
	void *mCompleteContext{};
	uint16_t mAuthHandle{};
	uint16_t mPingHandle{};
	WriteStage mWriteStage{ WriteStage::None };
	ReadStage mReadStage{ ReadStage::None };
	struct bt_gatt_write_params mWriteParams{};
	struct bt_gatt_read_params mReadParams{};
	uint8_t mReadBuffer[Crypto::kKeySize]{};
	size_t mReadBufferLength{};
	uint8_t mAuthStartValue{};
	uint8_t mAuthResponseValue[Crypto::kKeySize]{};
	uint8_t mPingValue{};
};

} // namespace PlejdBridge
