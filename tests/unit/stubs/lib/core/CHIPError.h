#pragma once

/* Minimal CHIP_ERROR: the real header needs a full C++ standard library,
 * which the native_sim test build does not provide.
 */

#include <stdint.h>

#define CHIP_ERROR_FORMAT "u"

class CHIP_ERROR {
public:
	constexpr CHIP_ERROR() : mCode(0) {}
	explicit constexpr CHIP_ERROR(uint32_t code) : mCode(code) {}
	constexpr bool operator==(const CHIP_ERROR &other) const { return mCode == other.mCode; }
	constexpr bool operator!=(const CHIP_ERROR &other) const { return mCode != other.mCode; }
	constexpr uint32_t Code() const { return mCode; }
	constexpr uint32_t Format() const { return mCode; }

private:
	uint32_t mCode;
};

inline constexpr CHIP_ERROR CHIP_NO_ERROR{ 0 };
inline constexpr CHIP_ERROR CHIP_ERROR_INVALID_ARGUMENT{ 0x2f };
inline constexpr CHIP_ERROR CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE{ 0x50 };
inline constexpr CHIP_ERROR CHIP_ERROR_INCORRECT_STATE{ 0x51 };
inline constexpr CHIP_ERROR CHIP_ERROR_NOT_FOUND{ 0x52 };
inline constexpr CHIP_ERROR CHIP_ERROR_NO_MEMORY{ 0x53 };
inline constexpr CHIP_ERROR CHIP_ERROR_INTERNAL{ 0x54 };
