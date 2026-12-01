#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <zephyr/logging/log.h>

int fake_write_output(uint8_t, bool, bool, uint8_t);
int fake_write_color(uint8_t, uint16_t);
int fake_write_setpoint(uint8_t, int16_t);
int fake_write_mode(uint8_t, uint8_t);
int fake_activate_scene(uint8_t);

#define plejd_monitor_write_output fake_write_output
#define plejd_monitor_write_color_temperature fake_write_color
#define plejd_monitor_write_thermostat_setpoint fake_write_setpoint
#define plejd_monitor_write_thermostat_mode fake_write_mode
#define plejd_monitor_activate_scene fake_activate_scene

LOG_MODULE_REGISTER(fuzz_network, LOG_LEVEL_NONE);

#include "matter/plejd_light_provider.h"
#include "matter/plejd_scene_provider.h"
#include "matter/plejd_thermostat_provider.h"

#undef plejd_monitor_write_output
#undef plejd_monitor_write_color_temperature
#undef plejd_monitor_write_thermostat_setpoint
#undef plejd_monitor_write_thermostat_mode
#undef plejd_monitor_activate_scene

namespace {

int writeResult;

void PulseResetHandler(k_work *) {}

} // namespace

int fake_write_output(uint8_t, bool, bool, uint8_t) { return writeResult; }

int fake_write_color(uint8_t, uint16_t) { return writeResult; }

int fake_write_setpoint(uint8_t, int16_t) { return writeResult; }

int fake_write_mode(uint8_t, uint8_t) { return writeResult; }

int fake_activate_scene(uint8_t) { return writeResult; }

void Nrf::BridgeManager::HandleUpdate(BridgedDeviceDataProvider &,
                                      chip::ClusterId, chip::AttributeId,
                                      void *, size_t) {}

extern "C" void plejd_fuzz_network(const uint8_t *data, size_t size) {
  uint8_t value[8]{};
  const size_t copied = std::min(size, sizeof(value));
  memcpy(value, data, copied);

  const uint32_t cluster =
      static_cast<uint32_t>(value[0]) | (static_cast<uint32_t>(value[1]) << 8);
  const uint32_t attribute =
      static_cast<uint32_t>(value[2]) | (static_cast<uint32_t>(value[3]) << 8);
  static constexpr int errors[] = {0,        -ENOTCONN, -ENOTSUP, -ENOENT,
                                   -ENOBUFS, -EINVAL,   -EIO};
  writeResult = errors[value[4] % (sizeof(errors) / sizeof(errors[0]))];

  static PlejdMatter::PlejdOnOffProvider light(11, true, true);
  static PlejdMatter::PlejdThermostatProvider thermostat(36, 1500, 2700);
  static PlejdMatter::PlejdSceneProvider scene(7, PulseResetHandler);

  light.UpdateState(static_cast<chip::ClusterId>(cluster),
                    static_cast<chip::AttributeId>(attribute), value + 5U);
  thermostat.UpdateState(static_cast<chip::ClusterId>(cluster),
                         static_cast<chip::AttributeId>(attribute), value + 5U);
  scene.UpdateState(static_cast<chip::ClusterId>(cluster),
                    static_cast<chip::AttributeId>(attribute), value + 5U);
  scene.SetState(false);
}
