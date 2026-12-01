#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/bluetooth/conn.h>

#include "plejd/discovery.h"

namespace Plejd {
class Auth;
class Crypto;
}

int plejd_monitor_init(Plejd::Crypto &crypto, Plejd::Auth &auth);
int plejd_monitor_write_output(uint8_t address, bool on, bool set_level,
			       uint8_t level);
int plejd_monitor_write_color_temperature(uint8_t address, uint16_t mireds);
int plejd_monitor_write_thermostat_setpoint(uint8_t address,
					    int16_t setpoint_centi);
int plejd_monitor_write_thermostat_mode(uint8_t address, uint8_t mode);
int plejd_monitor_activate_scene(uint8_t scene_index);
void plejd_monitor_connected(struct bt_conn *conn,
			     const Plejd::GattHandles *handles);
void plejd_monitor_disconnected(struct bt_conn *conn, uint8_t reason);
