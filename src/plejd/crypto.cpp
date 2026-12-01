#include <errno.h>
#include <string.h>

#include <psa/crypto.h>
#include <zephyr/logging/log.h>

#include "crypto.h"
#include "plejd_config.h"

LOG_MODULE_REGISTER(plejd_crypto, LOG_LEVEL_INF);

PlejdBridge::Crypto::~Crypto()
{
	if (mKeyId != 0) {
		psa_status_t status = psa_destroy_key(mKeyId);
		if (status != PSA_SUCCESS) {
			LOG_ERR("Could not destroy Plejd LastData crypto key: %d", status);
		}
	}
}

int PlejdBridge::Crypto::Init()
{
	if (mKeyId != 0) {
		return -EALREADY;
	}
	psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;

	psa_set_key_type(&attributes, PSA_KEY_TYPE_AES);
	psa_set_key_bits(&attributes, kKeySize * 8U);
	psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_ENCRYPT);
	psa_set_key_algorithm(&attributes, PSA_ALG_ECB_NO_PADDING);

	psa_status_t status = psa_import_key(&attributes, Config::kCryptoKey.data(),
					     Config::kCryptoKey.size(),
					     &mKeyId);
	psa_reset_key_attributes(&attributes);
	if (status != PSA_SUCCESS) {
		LOG_ERR("Could not import Plejd LastData crypto key: %d", status);
		return -EIO;
	}

	return 0;
}

int PlejdBridge::Crypto::CryptLastdata(const bt_addr_le_t *addr, const uint8_t *input,
				 size_t length, uint8_t *output) const
{
	uint8_t address_block[kKeySize];
	uint8_t keystream[kKeySize];
	size_t keystream_length = 0;

	if (addr == nullptr || input == nullptr || output == nullptr) {
		return -EINVAL;
	}

	memcpy(address_block, addr->a.val, sizeof(addr->a.val));
	memcpy(address_block + sizeof(addr->a.val), addr->a.val,
	       sizeof(addr->a.val));
	memcpy(address_block + 2U * sizeof(addr->a.val), addr->a.val,
	       kKeySize - 2U * sizeof(addr->a.val));

	psa_status_t status = psa_cipher_encrypt(
		mKeyId, PSA_ALG_ECB_NO_PADDING, address_block,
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
