#pragma once

/* Minimal BitMask: the real one needs <type_traits>, which the native_sim
 * test build does not provide. Only the storage layout matters to the tests.
 */

namespace chip {

template <typename T> class BitMask {
public:
	using UnderlyingType = __underlying_type(T);

	constexpr BitMask() = default;
	constexpr UnderlyingType Raw() const { return mValue; }

private:
	UnderlyingType mValue = 0;
};

} // namespace chip
