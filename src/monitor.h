#pragma once

#include <stdbool.h>
#include <stdint.h>

namespace PlejdBridge {

class CommandSink {
public:
	virtual ~CommandSink() = default;
	[[nodiscard]] virtual int WriteOutput(uint8_t address, bool on, bool setLevel,
					      uint8_t level) = 0;
	[[nodiscard]] virtual int WriteColorTemperature(uint8_t address, uint16_t mireds) = 0;
	[[nodiscard]] virtual int WriteThermostatSetpoint(uint8_t address, int16_t setpointCenti) = 0;
	[[nodiscard]] virtual int WriteThermostatMode(uint8_t address, uint8_t mode) = 0;
	[[nodiscard]] virtual int ActivateScene(uint8_t sceneIndex) = 0;
};

} // namespace PlejdBridge
