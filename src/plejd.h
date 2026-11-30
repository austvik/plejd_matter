#pragma once

#include <stddef.h>
#include <stdint.h>

#include <zephyr/bluetooth/addr.h>
#include <zephyr/bluetooth/uuid.h>

#define PLEJD_ADVERTISED_NAME "P mesh"
#define PLEJD_LIGHTLEVEL_RECORD_SIZE 10
#define PLEJD_CRYPTO_KEY_SIZE 16
#define PLEJD_LASTDATA_MAX_LEN 64
#define PLEJD_STATE_POLL_INTERVAL_MS 5000
#define PLEJD_CMD_EVENT_PREPARE 0x0015
#define PLEJD_CMD_EVENT_FIRED 0x0016
#define PLEJD_CMD_SCENE 0x0021
#define PLEJD_CMD_GROUP_OUTPUT_STATE 0x0097
#define PLEJD_CMD_GROUP_OUTPUT_STATE_AND_LEVEL 0x0098
#define PLEJD_CMD_OUTPUT_STATE_AND_LEVEL 0x00c8
#define PLEJD_CMD_TUNABLE_WHITE_TEMPERATURE 0x0101
#define PLEJD_CMD_THERMOSTAT_SETPOINT 0x045c
#define PLEJD_CMD_THERMOSTAT_MODE 0x045f
#define PLEJD_CMD_OUTPUT_SET 0x0420
#define PLEJD_MINIPKG_WHITEBALANCE 0x01
#define PLEJD_MINIPKG_SOURCE 0x03
#define PLEJD_MINIPKG_SOURCE_MANUAL 0x01
#define PLEJD_CMD_TYPE_READ 0x02
#define PLEJD_CMD_TYPE_WRITE 0x00
#define PLEJD_DOUBLE_CLICK_WINDOW_MS 500

extern struct bt_uuid_128 plejd_service_uuid;
extern struct bt_uuid_128 plejd_lightlevel_uuid;
extern struct bt_uuid_128 plejd_data_uuid;
extern struct bt_uuid_128 plejd_lastdata_uuid;
extern struct bt_uuid_128 plejd_auth_uuid;
extern struct bt_uuid_128 plejd_ping_uuid;
extern struct bt_uuid_16 plejd_ccc_uuid;

int plejd_crypto_init(void);
int plejd_crypt_lastdata(const bt_addr_le_t *addr, const uint8_t *input,
			 size_t length, uint8_t *output);
