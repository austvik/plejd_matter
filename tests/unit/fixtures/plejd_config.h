#pragma once

#include <array>
#include <stdint.h>

/* Synthetic stand-in for the generated plejd_config.h; the key is defined by the tests. */
namespace PlejdBridge::Config {

extern const std::array<uint8_t, 16> kCryptoKey;

} // namespace PlejdBridge::Config
