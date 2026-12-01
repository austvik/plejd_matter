#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "device_map.h"
#include "matter/matter_bridge.h"
#include "protocol.h"
#include "color_temperature.h"
#include "plejd_state.h"

LOG_MODULE_REGISTER(plejd_state, LOG_LEVEL_INF);

static void log_plejd_state(uint8_t address, bool on, bool dim_available,
			    uint16_t dim, const char *source, const char *change)
{
	const PlejdBridge::DeviceMap::Device *device =
		PlejdBridge::DeviceMap::FindDevice(address);

	if (device != nullptr && dim_available) {
		LOG_INF("Plejd state %s source=%s room=\"%s\" device=\"%s\" address=%u state=%s dim_raw=%u",
			change, source, device->room, device->name, address,
			on ? "on" : "off", dim);
	} else if (device != nullptr) {
		LOG_INF("Plejd state %s source=%s room=\"%s\" device=\"%s\" address=%u state=%s",
			change, source, device->room, device->name, address,
			on ? "on" : "off");
	} else if (dim_available) {
		LOG_INF("Plejd state %s source=%s address=%u state=%s dim_raw=%u (unmapped)",
			change, source, address, on ? "on" : "off", dim);
	} else {
		LOG_INF("Plejd state %s source=%s address=%u state=%s (unmapped)",
			change, source, address, on ? "on" : "off");
	}
}

static uint8_t plejd_dim_to_matter_level(uint16_t dim)
{
	uint8_t level = static_cast<uint8_t>(dim >> 8);

	return level > 254U ? 254U : level;
}

void PlejdBridge::State::ReportOutputState(uint8_t address, bool on, bool dim_available,
				    uint16_t dim, const char *source)
{
	bool known = mLightlevelStateKnown[address];
	bool changed = !known || mLightlevelStateOn[address] != on;
	const PlejdBridge::DeviceMap::Device *device =
		PlejdBridge::DeviceMap::FindDevice(address);
	if (device != nullptr && device->thermostat != 0U) {
		return;
	}
	const auto *motion = PlejdBridge::DeviceMap::FindMotion(address);
	bool level_changed = dim_available &&
		(!mLightlevelDimKnown[address] ||
		 plejd_dim_to_matter_level(mLightlevelStateDim[address]) !=
			 plejd_dim_to_matter_level(dim));

	mLightlevelStateKnown[address] = true;
	mLightlevelStateOn[address] = on;
	if (dim_available) {
		mLightlevelDimKnown[address] = true;
		mLightlevelStateDim[address] = dim;
	}
	if (!changed && !level_changed) {
		return;
	}
	plejd_matter_update_output(address, on,
				   plejd_dim_to_matter_level(dim),
				   dim_available && device != nullptr &&
					   device->dimmable != 0U);
	if (motion != nullptr && motion->infer_from_output != 0U && changed) {
		plejd_matter_update_motion(address, on);
	}
	log_plejd_state(address, on, mLightlevelDimKnown[address],
			mLightlevelStateDim[address], source,
			known ? "changed" : "initial");
}

void PlejdBridge::State::ReportThermostatState(uint8_t address, uint8_t encoded_state,
					const uint8_t *payload,
					size_t payload_length,
					const char *source)
{
	const PlejdBridge::DeviceMap::Device *device =
		PlejdBridge::DeviceMap::FindDevice(address);
	if (device == nullptr || device->thermostat == 0U) {
		return;
	}

	PlejdBridge::ThermostatState state;
	if (state.Decode(encoded_state, payload, payload_length) != 0) {
		LOG_WRN("Invalid Plejd thermostat state for address %u", address);
		return;
	}

	bool changed = !mThermostatStateKnown[address] ||
		mLastThermostatState[address].local_temperature_centi !=
			state.local_temperature_centi ||
		mLastThermostatState[address].heating_setpoint_centi !=
			state.heating_setpoint_centi ||
		mLastThermostatState[address].mode != state.mode ||
		mLastThermostatState[address].error != state.error ||
		(state.heating_known &&
		 (!mLastThermostatState[address].heating_known ||
		  mLastThermostatState[address].heating != state.heating));
	if (!mThermostatErrorKnown[address] ||
	    mThermostatErrorState[address] != state.error) {
		LOG_INF("Plejd thermostat sensor status changed address=%u error=%u",
			address, state.error);
	}
	mThermostatErrorKnown[address] = true;
	mThermostatErrorState[address] = state.error;

	if (!changed) {
		return;
	}
	if (!state.heating_known && mLastThermostatState[address].heating_known) {
		state.heating_known = true;
		state.heating = mLastThermostatState[address].heating;
	}

	mThermostatStateKnown[address] = true;
	mLastThermostatState[address] = state;
	plejd_matter_update_thermostat(address,
				       state.local_temperature_centi,
				       !state.error,
				       state.heating_setpoint_centi,
				       state.mode,
				       state.heating_known,
				       state.heating);
	LOG_INF("Plejd thermostat state source=%s room=\"%s\" device=\"%s\" "
		"address=%u mode=%u local_temperature_centi=%d "
		"heating_setpoint_centi=%d heating=%s",
		source, device->room, device->name, address, state.mode,
		state.local_temperature_centi, state.heating_setpoint_centi,
		state.heating_known ? (state.heating ? "on" : "off") : "unknown");
}

bool PlejdBridge::State::ButtonWasDoubleClicked(uint8_t address, uint8_t button)
{
	int64_t now = k_uptime_get();
	TrackedButton *empty_slot = nullptr;

	for (auto &tracked : mTrackedButtons) {
		if (!tracked.in_use) {
			if (empty_slot == nullptr) {
				empty_slot = &tracked;
			}
			continue;
		}

		if (tracked.address == address && tracked.button == button) {
			bool double_click =
				now - tracked.last_press_ms <=
				PlejdBridge::Protocol::kDoubleClickWindowMs;

			tracked.last_press_ms = now;
			return double_click;
		}
	}

	if (empty_slot != nullptr) {
		empty_slot->in_use = true;
		empty_slot->address = address;
		empty_slot->button = button;
		empty_slot->last_press_ms = now;
	}

	return false;
}

static bool find_minipackage(const uint8_t *decoded, size_t length,
			     uint8_t wanted_type, const uint8_t **payload,
			     size_t *payload_length_out)
{
	size_t offset = 5U;

	while (offset < length) {
		uint8_t header = decoded[offset++];
		uint8_t type = header & 0x0fU;
		size_t payload_length = ((header >> 4) & 0x07U) + 1U;

		if (type == 0x0fU) {
			if (offset >= length) {
				LOG_WRN("Truncated Plejd LastData mini-package type");
				return false;
			}
			type = static_cast<uint8_t>(type + decoded[offset++]);
		}
		if (payload_length > length - offset) {
			LOG_WRN("Truncated Plejd LastData mini-package payload");
			return false;
		}
		if (type == wanted_type) {
			*payload = decoded + offset;
			*payload_length_out = payload_length;
			return true;
		}
		offset += payload_length;
	}

	return false;
}

static bool extract_white_balance(const uint8_t *decoded, size_t length,
				  uint16_t *kelvin)
{
	const uint8_t *payload;
	size_t payload_length;
	if (!find_minipackage(decoded, length,
			      PlejdBridge::Protocol::kMinipkgWhitebalance,
			      &payload, &payload_length) ||
	    payload_length != sizeof(*kelvin)) {
		return false;
	}
	*kelvin = (static_cast<uint16_t>(payload[0]) << 8) | payload[1];
	return true;
}

static bool extract_motion(const uint8_t *decoded, size_t length)
{
	const uint8_t *payload;
	size_t payload_length;
	return find_minipackage(decoded, length,
				PlejdBridge::Protocol::kMinipkgSource,
				&payload, &payload_length) &&
	       payload_length != 0U &&
	       payload[0] == PlejdBridge::Protocol::kMinipkgSourceMotion;
}

static void report_color_temperature(uint8_t address, uint16_t kelvin)
{
	const PlejdBridge::DeviceMap::Device *device =
		PlejdBridge::DeviceMap::FindDevice(address);

	if (device == nullptr || device->tunable_white == 0U) {
		return;
	}

	const auto temperature = PlejdBridge::ColorTemperature::FromKelvin(kelvin);
	if (!temperature) {
		LOG_WRN("Ignoring unrepresentable Plejd color temperature: address %u kelvin %u",
			address, kelvin);
		return;
	}
	uint16_t mireds = temperature->ToMireds();

	if (mireds < device->color_temp_min_mireds ||
	    mireds > device->color_temp_max_mireds) {
		LOG_WRN("Ignoring out-of-range Plejd color temperature: "
			"address %u kelvin %u mireds %u",
			address, kelvin, mireds);
		return;
	}

	plejd_matter_update_color_temperature(address, mireds);
	LOG_INF("Plejd color temperature changed source=lastdata room=\"%s\" "
		"device=\"%s\" address=%u color_temp_mireds=%u",
		device->room, device->name, address, mireds);
}

void PlejdBridge::State::ReportThermostatLastdata(uint8_t address,
					   const uint8_t *decoded,
					   Protocol::Command command, uint16_t length)
{
	if (command != PlejdBridge::Protocol::Command::kOutputStateAndLevel || length < 8U) {
		return;
	}

	uint8_t payload[3] = { decoded[6], decoded[7], 0U };
	size_t payload_length = 2U;
	if (length >= 9U) {
		payload[2] = decoded[8];
		payload_length = 3U;
	}
	ReportThermostatState(address, decoded[5], payload,
				payload_length, "lastdata");
}

int PlejdBridge::State::HandleLightlevel(const uint8_t *bytes, uint16_t length)
{
	if (length == 0U || length % PlejdBridge::Protocol::kLightlevelRecordSize != 0U) {
		LOG_WRN("Unexpected light-level notification length: %u", length);
		return -EMSGSIZE;
	}

	for (size_t offset = 0; offset < length;
	     offset += PlejdBridge::Protocol::kLightlevelRecordSize) {
		uint8_t address = bytes[offset];
		const PlejdBridge::DeviceMap::Device *device =
			PlejdBridge::DeviceMap::FindDevice(address);
		if (device != nullptr && device->thermostat != 0U) {
			ReportThermostatState(address, bytes[offset + 1U],
						&bytes[offset + 5U], 3U,
						"lightlevel");
			continue;
		}
		bool on = bytes[offset + 1U] != 0U;
		uint16_t dim = static_cast<uint16_t>(bytes[offset + 5U]) |
			       (static_cast<uint16_t>(bytes[offset + 6U]) << 8);
		ReportOutputState(address, on, true, dim, "lightlevel");
	}

	return 0;
}
int PlejdBridge::State::HandleLastdata(const uint8_t *decoded, uint16_t length,
				 bool &button_event)
{
	button_event = false;

	if (length < 5U) {
		LOG_WRN("Unexpected Plejd LastData notification length: %u", length);
		return -EMSGSIZE;
	}

	if (decoded[1] != 0x01U) {
		LOG_WRN("Unexpected Plejd LastData protocol version: %u",
			decoded[1]);
		return -EPROTO;
	}

	const uint16_t commandValue = (static_cast<uint16_t>(decoded[3]) << 8) | decoded[4];
	const auto command = static_cast<Protocol::Command>(commandValue);
	LOG_DBG("Plejd LastData address=%u command=0x%04x",
		decoded[0], static_cast<unsigned int>(commandValue));
	if (command == PlejdBridge::Protocol::Command::kScene) {
		if (length < 6U) {
			LOG_WRN("Short Plejd scene event: %u bytes", length);
			return -EMSGSIZE;
		}

		uint8_t scene_index = decoded[5];
		const PlejdBridge::DeviceMap::Scene *scene =
			PlejdBridge::DeviceMap::FindScene(scene_index);
		if (scene != nullptr) {
			plejd_matter_update_scene(scene_index, true);
			LOG_INF("Plejd scene activated source=lastdata scene=\"%s\" index=%u",
				scene->name, scene_index);
		}
		return 0;
	}
	if (command == PlejdBridge::Protocol::Command::kTunableWhiteTemperature) {
		LOG_INF("Plejd tunable-white response address=%u type=%u length=%u",
			decoded[0], decoded[2], length);
		if (length == 7U) {
			uint16_t kelvin = (static_cast<uint16_t>(decoded[5]) << 8) |
					  decoded[6];

			LOG_INF("Plejd tunable-white response address=%u kelvin=%u",
				decoded[0], kelvin);
			report_color_temperature(decoded[0], kelvin);
		} else {
			LOG_WRN("Unrecognized Plejd tunable-white response length: %u",
				length);
		}
		return 0;
	}
	if (command == PlejdBridge::Protocol::Command::kOutputSet) {
		if (decoded[0] != 0U && extract_motion(decoded, length)) {
			const auto *motion =
				PlejdBridge::DeviceMap::FindMotion(decoded[0]);
			if (motion != nullptr) {
				plejd_matter_update_motion(decoded[0], true);
				LOG_INF("Plejd motion detected room=\"%s\" device=\"%s\" "
					"address=%u input=%u",
					motion->room, motion->name,
					motion->address, motion->input);
			}
		}
		uint16_t kelvin;

		if (extract_white_balance(decoded, length, &kelvin)) {
			if (decoded[0] == 0U) {
				for (size_t i = 0; i < PlejdBridge::DeviceMap::DeviceCount(); i++) {
					const PlejdBridge::DeviceMap::Device *device =
						PlejdBridge::DeviceMap::DeviceAt(i);

					report_color_temperature(device->address,
								 kelvin);
				}
			} else {
				report_color_temperature(decoded[0], kelvin);
			}
		}
		return 0;
	}
	if (command == PlejdBridge::Protocol::Command::kEventFired) {
		if (length < 7U) {
			LOG_WRN("Short Plejd button event: %u bytes", length);
			return -EMSGSIZE;
		}

		uint8_t address = decoded[5];
		uint8_t button = decoded[6];
		bool released = length >= 8U && decoded[length - 1U] == 0U;

		LOG_INF("Plejd button event address=%u button=%u action=%s",
			address, button, released ? "release" : "press");
		if (!released && ButtonWasDoubleClicked(address, button)) {
			LOG_INF("Plejd button event address=%u button=%u action=double_click",
				address, button);
			const PlejdBridge::DeviceMap::SceneButton *scene_button =
				PlejdBridge::DeviceMap::FindSceneButton(address, button);
			if (scene_button != nullptr) {
				const PlejdBridge::DeviceMap::Scene *scene =
					PlejdBridge::DeviceMap::FindScene(
						scene_button->scene_index);
				plejd_matter_update_scene(
					scene_button->scene_index, true);
				LOG_INF("Plejd scene activated source=button "
					"scene=\"%s\" index=%u",
					scene != nullptr ? scene->name : "unknown",
					scene_button->scene_index);
			}
		}

		button_event = true;
		return 0;
	}

	if (command == PlejdBridge::Protocol::Command::kGroupOutputState ||
	    command == PlejdBridge::Protocol::Command::kGroupOutputStateAndLevel ||
	    command == PlejdBridge::Protocol::Command::kOutputStateAndLevel) {
		if (length < 6U) {
			LOG_WRN("Short Plejd output-state event: %u bytes", length);
			return -EMSGSIZE;
		}

		uint8_t address = decoded[0];
		if (address == 0U) {
			for (size_t i = 0; i < PlejdBridge::DeviceMap::DeviceCount(); i++) {
				const PlejdBridge::DeviceMap::Device *device =
					PlejdBridge::DeviceMap::DeviceAt(i);
				if (device != nullptr && device->thermostat != 0U) {
					ReportThermostatLastdata(device->address,
								   decoded, command,
								   length);
				}
			}
		} else {
			ReportThermostatLastdata(address, decoded, command,
						   length);
		}
		bool on = decoded[5] != 0U;
		bool dim_available =
			command != PlejdBridge::Protocol::Command::kGroupOutputState && length >= 8U;
		uint16_t dim = dim_available ?
			static_cast<uint16_t>(decoded[7]) << 8 : 0U;

		if (address == 0U) {
			for (size_t i = 0; i < PlejdBridge::DeviceMap::DeviceCount(); i++) {
				const PlejdBridge::DeviceMap::Device *device =
					PlejdBridge::DeviceMap::DeviceAt(i);

				ReportOutputState(device->address, on,
						    dim_available, dim,
						    "lastdata");
			}
		} else {
			ReportOutputState(address, on, dim_available, dim,
					    "lastdata");
		}
	}

	return 0;
}
