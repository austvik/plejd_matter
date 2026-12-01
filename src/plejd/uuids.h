#pragma once

#include <zephyr/bluetooth/uuid.h>

namespace PlejdBridge::Uuids {
inline constexpr bt_uuid_128 kService = { { BT_UUID_TYPE_128 },
	{ BT_UUID_128_ENCODE(0x31ba0001, 0x6085, 0x4726, 0xbe45, 0x040c957391b5) } };
inline constexpr bt_uuid_128 kLightlevel = { { BT_UUID_TYPE_128 },
	{ BT_UUID_128_ENCODE(0x31ba0003, 0x6085, 0x4726, 0xbe45, 0x040c957391b5) } };
inline constexpr bt_uuid_128 kData = { { BT_UUID_TYPE_128 },
	{ BT_UUID_128_ENCODE(0x31ba0004, 0x6085, 0x4726, 0xbe45, 0x040c957391b5) } };
inline constexpr bt_uuid_128 kLastdata = { { BT_UUID_TYPE_128 },
	{ BT_UUID_128_ENCODE(0x31ba0005, 0x6085, 0x4726, 0xbe45, 0x040c957391b5) } };
inline constexpr bt_uuid_128 kAuth = { { BT_UUID_TYPE_128 },
	{ BT_UUID_128_ENCODE(0x31ba0009, 0x6085, 0x4726, 0xbe45, 0x040c957391b5) } };
inline constexpr bt_uuid_128 kPing = { { BT_UUID_TYPE_128 },
	{ BT_UUID_128_ENCODE(0x31ba000a, 0x6085, 0x4726, 0xbe45, 0x040c957391b5) } };
inline constexpr bt_uuid_16 kCcc = { { BT_UUID_TYPE_16 }, 0x2902 };
} // namespace PlejdBridge::Uuids
