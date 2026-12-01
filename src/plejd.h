#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Plejd::Protocol {

inline constexpr char kAdvertisedName[] = "P mesh";
inline constexpr size_t kLightlevelRecordSize = 10;
inline constexpr size_t kLastdataMaxLength = 64;
inline constexpr uint32_t kStatePollIntervalMs = 5000;
inline constexpr uint16_t kCmdEventPrepare = 0x0015;
inline constexpr uint16_t kCmdEventFired = 0x0016;
inline constexpr uint16_t kCmdScene = 0x0021;
inline constexpr uint16_t kCmdGroupOutputState = 0x0097;
inline constexpr uint16_t kCmdGroupOutputStateAndLevel = 0x0098;
inline constexpr uint16_t kCmdOutputStateAndLevel = 0x00c8;
inline constexpr uint16_t kCmdTunableWhiteTemperature = 0x0101;
inline constexpr uint16_t kCmdThermostatSetpoint = 0x045c;
inline constexpr uint16_t kCmdThermostatMode = 0x045f;
inline constexpr uint16_t kCmdOutputSet = 0x0420;
inline constexpr uint8_t kMinipkgWhitebalance = 0x01;
inline constexpr uint8_t kMinipkgSource = 0x03;
inline constexpr uint8_t kMinipkgSourceManual = 0x01;
inline constexpr uint8_t kCmdTypeRead = 0x02;
inline constexpr uint8_t kCmdTypeWrite = 0x00;
inline constexpr uint32_t kDoubleClickWindowMs = 500;

} // namespace Plejd::Protocol
