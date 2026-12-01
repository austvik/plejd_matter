#pragma once

#include <stdbool.h>
#include <stdint.h>

namespace PlejdBridge {
class Monitor;
class Discovery;
class Watchdog;
}

int plejd_matter_start(PlejdBridge::Monitor &monitor, PlejdBridge::Discovery &discovery);
void plejd_matter_update_output(uint8_t address, bool on, uint8_t level,
				bool update_level);
void plejd_matter_update_color_temperature(uint8_t address, uint16_t mireds);
void plejd_matter_update_thermostat(uint8_t address,
				    int16_t local_temperature_centi,
				    bool local_temperature_known,
				    int16_t heating_setpoint_centi,
				    uint8_t mode, bool heating_known,
				    bool heating);
void plejd_matter_update_scene(uint8_t scene_index, bool active);
void plejd_matter_update_motion(uint8_t address, bool occupied);
void plejd_matter_set_reachable(bool reachable);
void plejd_matter_heartbeat(PlejdBridge::Watchdog &watchdog);
