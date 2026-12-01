#include <errno.h>
#include <string.h>

#include <psa/crypto.h>
#include <zephyr/ztest.h>

#include "plejd/crypto.h"

extern "C" {
psa_status_t __real_psa_import_key(const psa_key_attributes_t *attributes, const uint8_t *data,
				   size_t data_length, mbedtls_svc_key_id_t *key);
psa_status_t __real_psa_cipher_encrypt(mbedtls_svc_key_id_t key, psa_algorithm_t alg,
				       const uint8_t *input, size_t input_length, uint8_t *output,
				       size_t output_size, size_t *output_length);
}

void test_crypto_forget_key(Plejd::Crypto &crypto);
static Plejd::Crypto crypto;

static bool fail_import;
static bool short_keystream;
static bool fail_encrypt;

extern "C" psa_status_t __wrap_psa_import_key(const psa_key_attributes_t *attributes,
					      const uint8_t *data, size_t data_length,
					      mbedtls_svc_key_id_t *key)
{
	if (fail_import) {
		return PSA_ERROR_GENERIC_ERROR;
	}
	return __real_psa_import_key(attributes, data, data_length, key);
}

extern "C" psa_status_t __wrap_psa_cipher_encrypt(mbedtls_svc_key_id_t key, psa_algorithm_t alg,
						  const uint8_t *input, size_t input_length,
						  uint8_t *output, size_t output_size,
						  size_t *output_length)
{
	if (fail_encrypt) {
		return PSA_ERROR_GENERIC_ERROR;
	}

	psa_status_t status = __real_psa_cipher_encrypt(key, alg, input, input_length, output,
							output_size, output_length);

	if (short_keystream && status == PSA_SUCCESS) {
		*output_length = 8;
	}
	return status;
}

/* Key bytes 0xa0..0xaf, shared with the auth tests. */
extern "C" const uint8_t plejd_crypto_key[16];

/* AES-128-ECB of the block built from the address below, keyed with plejd_crypto_key. */
static const uint8_t keystream[16] = {0x6a, 0x8a, 0xaa, 0x1e, 0xa1, 0x19, 0x81, 0xcb,
				      0xdd, 0xa7, 0x74, 0xfd, 0x8d, 0xb2, 0x7e, 0x25};

static bt_addr_le_t make_addr(void)
{
	bt_addr_le_t addr = {};

	addr.type = BT_ADDR_LE_RANDOM;
	for (int i = 0; i < 6; i++) {
		addr.a.val[i] = i + 1;
	}
	return addr;
}

static void *setup(void)
{
	zassert_equal(psa_crypto_init(), PSA_SUCCESS);
	return NULL;
}

static void before(void *unused)
{
	ARG_UNUSED(unused);
	fail_import = false;
	short_keystream = false;
	fail_encrypt = false;
	test_crypto_forget_key(crypto);
	zassert_equal(crypto.Init(), 0);
}

ZTEST_SUITE(plejd_crypto, NULL, setup, before, NULL, NULL);

ZTEST(plejd_crypto, test_instances_own_independent_keys)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t input[1] = {};
	uint8_t output[1] = {};
	{
		Plejd::Crypto other;
		zassert_equal(other.Init(), 0);
		zassert_equal(other.Init(), -EALREADY);
		zassert_equal(other.CryptLastdata(&addr, input, sizeof(input), output), 0);
	}
	zassert_equal(crypto.CryptLastdata(&addr, input, sizeof(input), output), 0);
	zassert_equal(output[0], keystream[0]);
}

ZTEST(plejd_crypto, test_init_fails_when_key_import_fails)
{
	test_crypto_forget_key(crypto);
	fail_import = true;

	zassert_equal(crypto.Init(), -EIO);
}

ZTEST(plejd_crypto, test_decrypts_with_known_keystream)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t plain[16];
	uint8_t output[16];

	for (int i = 0; i < 16; i++) {
		plain[i] = i;
	}
	uint8_t cipher[16];

	for (int i = 0; i < 16; i++) {
		cipher[i] = plain[i] ^ keystream[i];
	}

	zassert_equal(crypto.CryptLastdata(&addr, cipher, sizeof(cipher), output), 0);
	zassert_mem_equal(output, plain, sizeof(plain));
}

ZTEST(plejd_crypto, test_encrypting_twice_returns_the_input)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t input[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
	uint8_t once[10];
	uint8_t twice[10];

	zassert_equal(crypto.CryptLastdata(&addr, input, sizeof(input), once), 0);
	zassert_not_equal(memcmp(once, input, sizeof(input)), 0);
	zassert_equal(crypto.CryptLastdata(&addr, once, sizeof(once), twice), 0);
	zassert_mem_equal(twice, input, sizeof(input));
}

ZTEST(plejd_crypto, test_keystream_repeats_after_16_bytes)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t zeros[40] = {};
	uint8_t output[40];

	zassert_equal(crypto.CryptLastdata(&addr, zeros, sizeof(zeros), output), 0);
	for (size_t i = 0; i < sizeof(output); i++) {
		zassert_equal(output[i], keystream[i % 16], "byte %zu", i);
	}
}

ZTEST(plejd_crypto, test_short_input_uses_start_of_keystream)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t zeros[3] = {};
	uint8_t output[3];

	zassert_equal(crypto.CryptLastdata(&addr, zeros, sizeof(zeros), output), 0);
	zassert_mem_equal(output, keystream, sizeof(output));
}

ZTEST(plejd_crypto, test_zero_length_writes_nothing)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t input[1] = {0};
	uint8_t output[1] = {0x55};

	zassert_equal(crypto.CryptLastdata(&addr, input, 0, output), 0);
	zassert_equal(output[0], 0x55);
}

ZTEST(plejd_crypto, test_in_place_decryption_works)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t data[16] = {};

	zassert_equal(crypto.CryptLastdata(&addr, data, sizeof(data), data), 0);
	zassert_mem_equal(data, keystream, sizeof(data));
}

ZTEST(plejd_crypto, test_keystream_depends_on_the_address)
{
	bt_addr_le_t other = make_addr();
	const bt_addr_le_t addr = make_addr();
	uint8_t zeros[16] = {};
	uint8_t a[16];
	uint8_t b[16];

	other.a.val[0] ^= 0xff;
	zassert_equal(crypto.CryptLastdata(&addr, zeros, sizeof(zeros), a), 0);
	zassert_equal(crypto.CryptLastdata(&other, zeros, sizeof(zeros), b), 0);
	zassert_not_equal(memcmp(a, b, sizeof(a)), 0);
}

ZTEST(plejd_crypto, test_rejects_null_arguments)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t input[4] = {};
	uint8_t output[4];

	zassert_equal(crypto.CryptLastdata(NULL, input, sizeof(input), output), -EINVAL);
	zassert_equal(crypto.CryptLastdata(&addr, NULL, sizeof(input), output), -EINVAL);
	zassert_equal(crypto.CryptLastdata(&addr, input, sizeof(input), NULL), -EINVAL);
}

ZTEST(plejd_crypto, test_fails_when_key_is_not_loaded)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t input[4] = {};
	uint8_t output[4] = {};

	test_crypto_forget_key(crypto);

	zassert_equal(crypto.CryptLastdata(&addr, input, sizeof(input), output), -EIO);
}

ZTEST(plejd_crypto, test_fails_when_encryption_fails)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t input[4] = {};
	uint8_t output[4] = { 0x55, 0x55, 0x55, 0x55 };
	const uint8_t expected[4] = { 0x55, 0x55, 0x55, 0x55 };

	fail_encrypt = true;

	zassert_equal(crypto.CryptLastdata(&addr, input, sizeof(input), output), -EIO);
	zassert_mem_equal(output, expected, sizeof(output));
}

ZTEST(plejd_crypto, test_fails_when_keystream_is_short)
{
	const bt_addr_le_t addr = make_addr();
	uint8_t input[4] = {};
	uint8_t output[4] = { 0x55, 0x55, 0x55, 0x55 };
	const uint8_t expected[4] = { 0x55, 0x55, 0x55, 0x55 };

	short_keystream = true;

	zassert_equal(crypto.CryptLastdata(&addr, input, sizeof(input), output), -EIO);
	zassert_mem_equal(output, expected, sizeof(output));
}
