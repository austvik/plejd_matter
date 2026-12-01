#pragma once

#include <array>
#include <stdint.h>

#include "protocol.h"
#include "plejd_thermostat.h"

namespace PlejdBridge {

class State {
public:
	int HandleLightlevel(const uint8_t *data, uint16_t length);
	int HandleLastdata(const uint8_t *decoded, uint16_t length, bool &button_event);

private:
	static constexpr size_t kAddressCount = 256;
	static constexpr size_t kMaxTrackedButtons = 32;

	struct TrackedButton {
		uint8_t address;
		uint8_t button;
		int64_t last_press_ms;
		bool in_use;
	};

	void ReportOutputState(uint8_t address, bool on, bool dim_available,
			       uint16_t dim, const char *source);
	void ReportThermostatState(uint8_t address, uint8_t encoded_state,
				   const uint8_t *payload, size_t payload_length,
				   const char *source);
	void ReportThermostatLastdata(uint8_t address, const uint8_t *decoded,
				      Protocol::Command command, uint16_t length);
	bool ButtonWasDoubleClicked(uint8_t address, uint8_t button);

	std::array<bool, kAddressCount> mLightlevelStateKnown{};
	std::array<bool, kAddressCount> mLightlevelStateOn{};
	std::array<bool, kAddressCount> mLightlevelDimKnown{};
	uint16_t mLightlevelStateDim[kAddressCount]{};
	std::array<bool, kAddressCount> mThermostatStateKnown{};
	ThermostatState mLastThermostatState[kAddressCount]{};
	std::array<bool, kAddressCount> mThermostatErrorKnown{};
	std::array<bool, kAddressCount> mThermostatErrorState{};
	TrackedButton mTrackedButtons[kMaxTrackedButtons]{};
};

} // namespace PlejdBridge
