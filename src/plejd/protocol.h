#pragma once

#include <stddef.h>
#include <stdint.h>

namespace PlejdBridge::Protocol {

inline constexpr char kAdvertisedName[] = "P mesh";
inline constexpr size_t kLightlevelRecordSize = 10;
inline constexpr size_t kLastdataMaxLength = 64;
inline constexpr uint32_t kStatePollIntervalMs = 5000;

enum class Command : uint16_t {
	kEventPrepare = 0x0015,
	kEventFired = 0x0016,
	kScene = 0x0021,
	kGroupOutputState = 0x0097,
	kGroupOutputStateAndLevel = 0x0098,
	kOutputStateAndLevel = 0x00c8,
	kTunableWhiteTemperature = 0x0101,
	kThermostatSetpoint = 0x045c,
	kThermostatMode = 0x045f,
	kOutputSet = 0x0420,
};

inline constexpr uint8_t kMinipkgWhitebalance = 0x01;
inline constexpr uint8_t kMinipkgSource = 0x03;
inline constexpr uint8_t kMinipkgSourceManual = 0x01;
inline constexpr uint8_t kMinipkgSourceMotion = 0x03;
inline constexpr uint8_t kCmdTypeRead = 0x02;
inline constexpr uint8_t kCmdTypeWrite = 0x00;
inline constexpr uint32_t kDoubleClickWindowMs = 500;

} // namespace PlejdBridge::Protocol
