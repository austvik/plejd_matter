#pragma once

#include <stddef.h>
#include <stdint.h>

#include <zephyr/bluetooth/addr.h>

#define PLEJD_CRYPTO_KEY_SIZE 16

#ifdef __cplusplus
extern "C" {
#endif

int plejd_crypto_init(void);
int plejd_crypt_lastdata(const bt_addr_le_t *addr, const uint8_t *input,
			 size_t length, uint8_t *output);

#ifdef __cplusplus
}
#endif
