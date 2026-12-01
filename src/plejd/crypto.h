#pragma once

#include <stddef.h>
#include <stdint.h>

#include <psa/crypto.h>
#include <zephyr/bluetooth/addr.h>

namespace Plejd {

class Crypto {
public:
	static constexpr size_t kKeySize = 16;

	static Crypto &Instance();
	int Init();
	int CryptLastdata(const bt_addr_le_t *addr, const uint8_t *input,
			  size_t length, uint8_t *output) const;

private:
	friend struct CryptoTestAccess;

	Crypto() = default;
	Crypto(const Crypto &) = delete;
	Crypto &operator=(const Crypto &) = delete;

	static Crypto sInstance;
	psa_key_id_t mKeyId{};
};

} // namespace Plejd
