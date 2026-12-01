#include "plejd/crypto.h"

namespace Plejd {
struct CryptoTestAccess {
	static void ForgetKey()
	{
		auto &crypto = Crypto::Instance();
		if (crypto.mKeyId != 0) {
			psa_destroy_key(crypto.mKeyId);
		}
		crypto.mKeyId = 0;
	}
};
} // namespace Plejd

extern "C" void test_crypto_forget_key()
{
	Plejd::CryptoTestAccess::ForgetKey();
}
