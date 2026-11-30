#include "plejd.h"

struct bt_uuid_128 plejd_service_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0001, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_lightlevel_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0003, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_data_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0004, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_lastdata_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0005, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_auth_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba0009, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_128 plejd_ping_uuid =
	BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x31ba000a, 0x6085, 0x4726,
					    0xbe45, 0x040c957391b5));
struct bt_uuid_16 plejd_ccc_uuid = BT_UUID_INIT_16(0x2902);
