#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <psa/crypto.h>
#include <zephyr/bluetooth/gatt.h>

#include "plejd/auth.h"
#include "plejd/crypto.h"
#include "plejd/plejd_state.h"
#include "plejd/plejd_thermostat.h"
#include "plejd/protocol.h"
#include "plejd_config.h"

extern "C" void plejd_fuzz_network(const uint8_t *data, size_t size);

namespace {

size_t updateCount;
PlejdBridge::Crypto crypto;
bt_gatt_write_params *writeParams;
bt_gatt_read_params *readParams;

bt_conn *const connection = reinterpret_cast<bt_conn *>(0x1000);
uint8_t pingValue;

void CompleteFuzzAuth(const uint8_t *data, size_t size) {
  PlejdBridge::Auth auth;
  const auto completedCallback = [](void *, bt_conn *, int) {};
  const size_t headerSize = std::min(size, size_t{1});

  writeParams = nullptr;
  readParams = nullptr;
  if (auth.Start(connection, 0x11, 0x22, completedCallback) != 0 ||
      writeParams == nullptr) {
    std::abort();
  }
  writeParams->func(connection, data != nullptr && size != 0U ? data[0] : 0,
                    writeParams);
  data += headerSize;
  size -= headerSize;
  if (readParams == nullptr) {
    auth.Cancel(connection);
    return;
  }

  size_t challengeSize = 0;
  while (size != 0U && challengeSize < PlejdBridge::Crypto::kKeySize) {
    const size_t chunk =
        std::min<size_t>(1U + static_cast<size_t>(data[0] % 8U), size - 1U);
    const size_t accepted =
        std::min(chunk, PlejdBridge::Crypto::kKeySize - challengeSize);
    ++data;
    --size;
    readParams->func(connection, 0, readParams, data, accepted);
    data += accepted;
    challengeSize += accepted;
    size -= accepted;
  }
  if (challengeSize == PlejdBridge::Crypto::kKeySize) {
    readParams->func(connection, 0, readParams, nullptr, 0);
    if (writeParams == nullptr) {
      std::abort();
    }
    writeParams->func(connection, 0, writeParams);
    writeParams->func(connection, 0, writeParams);
    const uint8_t reply = static_cast<uint8_t>(pingValue + 1U);
    readParams->func(connection, 0, readParams, &reply, sizeof(reply));
    readParams->func(connection, 0, readParams, nullptr, 0);
  } else {
    readParams->func(connection, 0, readParams, nullptr, 0);
  }
  auth.Cancel(connection);
}

void HandleFrame(PlejdBridge::State &state, uint8_t kind, const uint8_t *data,
                 size_t size) {
  const size_t previousUpdates = updateCount;
  switch (kind % 6U) {
  case 0: {
    bool buttonEvent = false;
    const int result =
        state.HandleLastdata(data,
                             static_cast<uint16_t>(std::min(
                                 size, PlejdBridge::Protocol::kLastdataMaxLength)),
                             buttonEvent);
    if (result != 0 && updateCount != previousUpdates) {
      std::abort();
    }
    break;
  }
  case 1: {
    const int result =
        state.HandleLightlevel(data, static_cast<uint16_t>(size));
    if (result != 0 && updateCount != previousUpdates) {
      std::abort();
    }
    break;
  }
  case 2: {
    PlejdBridge::ThermostatState thermostat;
    if (size != 0U) {
      thermostat.Decode(data[0], data + 1U, size - 1U);
    } else {
      thermostat.Decode(0, nullptr, 0);
    }
    break;
  }
  case 3:
    CompleteFuzzAuth(data, size);
    break;
  case 4: {
    bt_addr_le_t address{};
    uint8_t output[PlejdBridge::Protocol::kLastdataMaxLength]{};
    const size_t length = std::min(size, PlejdBridge::Protocol::kLastdataMaxLength);
    address.type = BT_ADDR_LE_RANDOM;
    memcpy(address.a.val, data, std::min(length, sizeof(address.a.val)));
    if (crypto.CryptLastdata(&address, data, length, output) != 0) {
      std::abort();
    }
    bool buttonEvent = false;
    state.HandleLastdata(output, static_cast<uint16_t>(length), buttonEvent);
    break;
  }
  case 5:
    plejd_fuzz_network(data, size);
    break;
  }
}

} // namespace

extern "C" void plejd_fuzz_process(const uint8_t *data, size_t size) {
  PlejdBridge::State state;
  updateCount = 0;
  static bool initialized;
  if (!initialized) {
    if (psa_crypto_init() != PSA_SUCCESS || crypto.Init() != 0) {
      std::abort();
    }
    initialized = true;
  }
  if (size == 0U) {
    return;
  }
  const uint8_t mode = data[0] % 6U;
  ++data;
  --size;
  if (mode != 3U) {
    HandleFrame(state, mode, data, std::min(size, size_t{1024}));
    return;
  }

  while (size >= 2U) {
    const uint8_t kind = data[0];
    const size_t length = std::min(size_t{data[1]}, size - 2U);
    HandleFrame(state, kind, data + 2U, length);
    data += 2U + length;
    size -= 2U + length;
  }
}

void plejd_matter_update_output(uint8_t, bool, uint8_t level, bool) {
  ++updateCount;
  if (level > 254U) {
    std::abort();
  }
}

void plejd_matter_update_color_temperature(uint8_t, uint16_t) { ++updateCount; }
void plejd_matter_update_thermostat(uint8_t, int16_t, bool, int16_t, uint8_t,
                                    bool, bool) {
  ++updateCount;
}
void plejd_matter_update_motion(uint8_t, bool) { ++updateCount; }
void plejd_matter_update_scene(uint8_t, bool) { ++updateCount; }

const std::array<uint8_t, 16> PlejdBridge::Config::kCryptoKey = {
    0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7,
    0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf,
};

extern "C" int bt_gatt_write(bt_conn *, bt_gatt_write_params *params) {
  writeParams = params;
  pingValue =
      params->length != 0U ? static_cast<const uint8_t *>(params->data)[0] : 0U;
  return 0;
}

extern "C" int bt_gatt_read(bt_conn *, bt_gatt_read_params *params) {
  readParams = params;
  return 0;
}
