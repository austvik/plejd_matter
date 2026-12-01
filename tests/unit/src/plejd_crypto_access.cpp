#include "plejd/crypto.h"

namespace Plejd {
struct CryptoTestAccess {
	static void ForgetKey(Crypto &crypto)
	{
		if (crypto.mKeyId != 0) {
			psa_destroy_key(crypto.mKeyId);
		}
		crypto.mKeyId = 0;
	}
};
} // namespace Plejd

void test_crypto_forget_key(Plejd::Crypto &crypto)
{
	Plejd::CryptoTestAccess::ForgetKey(crypto);
}
