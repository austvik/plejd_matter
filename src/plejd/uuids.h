#pragma once

#include <zephyr/bluetooth/uuid.h>

namespace Plejd::Uuids {
extern const bt_uuid_128 kService;
extern const bt_uuid_128 kLightlevel;
extern const bt_uuid_128 kData;
extern const bt_uuid_128 kLastdata;
extern const bt_uuid_128 kAuth;
extern const bt_uuid_128 kPing;
extern const bt_uuid_16 kCcc;
} // namespace Plejd::Uuids
