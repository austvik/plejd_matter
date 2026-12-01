#include "plejd/crypto.h"

namespace PlejdBridge {
struct CryptoTestAccess {
	static void ForgetKey(Crypto &crypto)
	{
		if (crypto.mKeyId != 0) {
			psa_destroy_key(crypto.mKeyId);
		}
		crypto.mKeyId = 0;
	}
};
} // namespace PlejdBridge

void test_crypto_forget_key(PlejdBridge::Crypto &crypto)
{
	PlejdBridge::CryptoTestAccess::ForgetKey(crypto);
}
