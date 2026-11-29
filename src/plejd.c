#include <errno.h>
#include <string.h>

#include <psa/crypto.h>
#include <zephyr/logging/log.h>

#include "plejd.h"
#include "plejd_config.h"

LOG_MODULE_REGISTER(plejd_crypto, LOG_LEVEL_INF);

struct bt_uuid_128 plejd_service_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0001, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_lightlevel_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0003, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_data_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0004, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_lastdata_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0005, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_auth_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0009, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_ping_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba000a, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_16 plejd_ccc_uuid = BT_UUID_INIT_16(0x2902);

static psa_key_id_t plejd_aes_key_id;

int plejd_crypto_init(void)
{
	psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;

	psa_set_key_type(&attributes, PSA_KEY_TYPE_AES);
	psa_set_key_bits(&attributes, PLEJD_CRYPTO_KEY_SIZE * 8U);
	psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_ENCRYPT);
	psa_set_key_algorithm(&attributes, PSA_ALG_ECB_NO_PADDING);

	psa_status_t status = psa_import_key(&attributes, plejd_crypto_key,
					     sizeof(plejd_crypto_key),
					     &plejd_aes_key_id);
	psa_reset_key_attributes(&attributes);
	if (status != PSA_SUCCESS) {
		LOG_ERR("Could not import Plejd LastData crypto key: %d", status);
		return -EIO;
	}

	return 0;
}

int plejd_crypt_lastdata(const bt_addr_le_t *addr, const uint8_t *input,
			 size_t length, uint8_t *output)
{
	uint8_t address_block[PLEJD_CRYPTO_KEY_SIZE];
	uint8_t keystream[PLEJD_CRYPTO_KEY_SIZE];
	size_t keystream_length = 0;

	if (addr == NULL || input == NULL || output == NULL) {
		return -EINVAL;
	}

	memcpy(address_block, addr->a.val, sizeof(addr->a.val));
	memcpy(address_block + sizeof(addr->a.val), addr->a.val,
	       sizeof(addr->a.val));
	memcpy(address_block + 2U * sizeof(addr->a.val), addr->a.val,
	       PLEJD_CRYPTO_KEY_SIZE - 2U * sizeof(addr->a.val));

	psa_status_t status = psa_cipher_encrypt(
		plejd_aes_key_id, PSA_ALG_ECB_NO_PADDING, address_block,
		sizeof(address_block), keystream, sizeof(keystream),
		&keystream_length);
	memset(address_block, 0, sizeof(address_block));
	if (status != PSA_SUCCESS || keystream_length != sizeof(keystream)) {
		memset(keystream, 0, sizeof(keystream));
		LOG_ERR("Could not create Plejd LastData keystream: %d", status);
		return -EIO;
	}

	for (size_t i = 0; i < length; i++) {
		output[i] = input[i] ^ keystream[i % sizeof(keystream)];
	}

	memset(keystream, 0, sizeof(keystream));
	return 0;
}
