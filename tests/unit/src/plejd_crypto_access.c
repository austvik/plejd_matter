/*
 * Builds plejd_crypto.c and lets the tests drop the imported key to exercise
 * the not-initialised path.
 */
#include "plejd_crypto.c"

void test_crypto_forget_key(void)
{
	if (plejd_aes_key_id != 0) {
		psa_destroy_key(plejd_aes_key_id);
	}
	plejd_aes_key_id = 0;
}
