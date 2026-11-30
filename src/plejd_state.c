#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "device_map.h"
#include "matter_bridge.h"
#include "plejd.h"
#include "plejd_color_temperature.h"
#include "plejd_state.h"
#include "plejd_thermostat.h"

LOG_MODULE_REGISTER(plejd_state, LOG_LEVEL_INF);

#define MAX_TRACKED_BUTTONS 32
#define PLEJD_ADDRESS_COUNT 256

static bool lightlevel_state_known[PLEJD_ADDRESS_COUNT];
static bool lightlevel_state_on[PLEJD_ADDRESS_COUNT];
static bool lightlevel_dim_known[PLEJD_ADDRESS_COUNT];
static uint16_t lightlevel_state_dim[PLEJD_ADDRESS_COUNT];
static bool thermostat_state_known[PLEJD_ADDRESS_COUNT];
static struct plejd_thermostat_state last_thermostat_state[PLEJD_ADDRESS_COUNT];
static bool thermostat_error_known[PLEJD_ADDRESS_COUNT];
static bool thermostat_error_state[PLEJD_ADDRESS_COUNT];

struct tracked_button {
	uint8_t address;
	uint8_t button;
	int64_t last_press_ms;
	bool in_use;
};

static struct tracked_button tracked_buttons[MAX_TRACKED_BUTTONS];

static void log_plejd_state(uint8_t address, bool on, bool dim_available,
			    uint16_t dim, const char *source, const char *change)
{
	const struct plejd_device_map_entry *device =
		plejd_device_map_find(address);

	if (device != NULL && dim_available) {
		LOG_INF("Plejd state %s source=%s room=\"%s\" device=\"%s\" address=%u state=%s dim_raw=%u",
			change, source, device->room, device->name, address,
			on ? "on" : "off", dim);
	} else if (device != NULL) {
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
	uint8_t level = (uint8_t)(dim >> 8);

	return level > 254U ? 254U : level;
}

static void report_output_state(uint8_t address, bool on, bool dim_available,
				uint16_t dim, const char *source)
{
	bool known = lightlevel_state_known[address];
	bool changed = !known || lightlevel_state_on[address] != on;
	const struct plejd_device_map_entry *device =
		plejd_device_map_find(address);
	if (device != NULL && device->thermostat != 0U) {
		return;
	}
	bool level_changed = dim_available &&
		(!lightlevel_dim_known[address] ||
		 lightlevel_state_dim[address] != dim);

	if (!changed && !level_changed) {
		return;
	}

	lightlevel_state_known[address] = true;
	lightlevel_state_on[address] = on;
	if (dim_available) {
		lightlevel_dim_known[address] = true;
		lightlevel_state_dim[address] = dim;
	}
	plejd_matter_update_output(address, on,
				   plejd_dim_to_matter_level(dim),
				   dim_available && device != NULL &&
					   device->dimmable != 0U);
	log_plejd_state(address, on, lightlevel_dim_known[address],
			lightlevel_state_dim[address], source,
			known ? "changed" : "initial");
}

static void report_thermostat_state(uint8_t address, uint8_t encoded_state,
				    const uint8_t *payload,
				    size_t payload_length,
				    const char *source)
{
	const struct plejd_device_map_entry *device =
		plejd_device_map_find(address);
	if (device == NULL || device->thermostat == 0U) {
		return;
	}

	struct plejd_thermostat_state state;
	if (plejd_thermostat_decode_state(encoded_state, payload,
					  payload_length, &state) != 0) {
		LOG_WRN("Invalid Plejd thermostat state for address %u", address);
		return;
	}

	bool changed = !thermostat_state_known[address] ||
		last_thermostat_state[address].local_temperature_centi !=
			state.local_temperature_centi ||
		last_thermostat_state[address].heating_setpoint_centi !=
			state.heating_setpoint_centi ||
		last_thermostat_state[address].mode != state.mode ||
		last_thermostat_state[address].error != state.error ||
		(state.heating_known &&
		 (!last_thermostat_state[address].heating_known ||
		  last_thermostat_state[address].heating != state.heating));
	if (!thermostat_error_known[address] ||
	    thermostat_error_state[address] != state.error) {
		LOG_INF("Plejd thermostat sensor status changed address=%u error=%u",
			address, state.error);
	}
	thermostat_error_known[address] = true;
	thermostat_error_state[address] = state.error;

	if (!changed) {
		return;
	}
	if (!state.heating_known && last_thermostat_state[address].heating_known) {
		state.heating_known = true;
		state.heating = last_thermostat_state[address].heating;
	}

	thermostat_state_known[address] = true;
	last_thermostat_state[address] = state;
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

static bool button_was_double_clicked(uint8_t address, uint8_t button)
{
	int64_t now = k_uptime_get();
	struct tracked_button *empty_slot = NULL;

	for (size_t i = 0; i < ARRAY_SIZE(tracked_buttons); i++) {
		struct tracked_button *tracked = &tracked_buttons[i];

		if (!tracked->in_use) {
			if (empty_slot == NULL) {
				empty_slot = tracked;
			}
			continue;
		}

		if (tracked->address == address && tracked->button == button) {
			bool double_click =
				now - tracked->last_press_ms <=
				PLEJD_DOUBLE_CLICK_WINDOW_MS;

			tracked->last_press_ms = now;
			return double_click;
		}
	}

	if (empty_slot != NULL) {
		empty_slot->in_use = true;
		empty_slot->address = address;
		empty_slot->button = button;
		empty_slot->last_press_ms = now;
	}

	return false;
}

static bool extract_white_balance(const uint8_t *decoded, size_t length,
				  uint16_t *kelvin)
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
			type = (uint8_t)(type + decoded[offset++]);
		}
		if (payload_length > length - offset) {
			LOG_WRN("Truncated Plejd LastData mini-package payload");
			return false;
		}
		if (type == PLEJD_MINIPKG_WHITEBALANCE &&
		    payload_length == sizeof(*kelvin)) {
			*kelvin = ((uint16_t)decoded[offset] << 8) |
				  decoded[offset + 1U];
			return true;
		}
		offset += payload_length;
	}

	return false;
}

static void report_color_temperature(uint8_t address, uint16_t kelvin)
{
	const struct plejd_device_map_entry *device =
		plejd_device_map_find(address);

	if (device == NULL || device->tunable_white == 0U) {
		return;
	}

	uint16_t mireds = plejd_kelvin_to_mireds(kelvin);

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

static void report_thermostat_lastdata(uint8_t address,
				       const uint8_t *decoded,
				       uint16_t command, uint16_t length)
{
	if (command != PLEJD_CMD_OUTPUT_STATE_AND_LEVEL || length < 8U) {
		return;
	}

	uint8_t payload[3] = { decoded[6], decoded[7], 0U };
	size_t payload_length = 2U;
	if (length >= 9U) {
		payload[2] = decoded[8];
		payload_length = 3U;
	}
	report_thermostat_state(address, decoded[5], payload,
				payload_length, "lastdata");
}

int plejd_state_handle_lightlevel(const uint8_t *bytes, uint16_t length)
{
	if (length == 0U || length % PLEJD_LIGHTLEVEL_RECORD_SIZE != 0U) {
		LOG_WRN("Unexpected light-level notification length: %u", length);
		return -EMSGSIZE;
	}

	for (size_t offset = 0; offset < length;
	     offset += PLEJD_LIGHTLEVEL_RECORD_SIZE) {
		uint8_t address = bytes[offset];
		const struct plejd_device_map_entry *device =
			plejd_device_map_find(address);
		if (device != NULL && device->thermostat != 0U) {
			report_thermostat_state(address, bytes[offset + 1U],
						&bytes[offset + 5U], 3U,
						"lightlevel");
			continue;
		}
		bool on = bytes[offset + 1U] != 0U;
		uint16_t dim = (uint16_t)bytes[offset + 5U] |
			       ((uint16_t)bytes[offset + 6U] << 8);
		bool known = lightlevel_state_known[address];
		bool changed = known &&
			       (lightlevel_state_on[address] != on ||
				!lightlevel_dim_known[address] ||
				lightlevel_state_dim[address] != dim);
		if (known && !changed) {
			continue;
		}

		lightlevel_state_known[address] = true;
		lightlevel_state_on[address] = on;
		lightlevel_dim_known[address] = true;
		lightlevel_state_dim[address] = dim;
		plejd_matter_update_output(
			address, on, plejd_dim_to_matter_level(dim),
			device != NULL && device->dimmable != 0U);
		log_plejd_state(address, on, true, dim, "lightlevel",
				changed ? "changed" : "initial");
	}

	return 0;
}


int plejd_state_handle_lastdata(const uint8_t *decoded, uint16_t length,
				bool *button_event)
{
	*button_event = false;

	if (length < 5U) {
		LOG_WRN("Unexpected Plejd LastData notification length: %u", length);
		return -EMSGSIZE;
	}

	if (decoded[1] != 0x01U) {
		LOG_WRN("Unexpected Plejd LastData protocol version: %u",
			decoded[1]);
		return -EPROTO;
	}

	uint16_t command = ((uint16_t)decoded[3] << 8) | decoded[4];
	LOG_DBG("Plejd LastData address=%u command=0x%04x",
		decoded[0], command);
	if (command == PLEJD_CMD_SCENE) {
		if (length < 6U) {
			LOG_WRN("Short Plejd scene event: %u bytes", length);
			return -EMSGSIZE;
		}

		uint8_t scene_index = decoded[5];
		const struct plejd_scene_map_entry *scene =
			plejd_scene_map_find(scene_index);
		if (scene != NULL) {
			plejd_matter_update_scene(scene_index, true);
			LOG_INF("Plejd scene activated source=lastdata scene=\"%s\" index=%u",
				scene->name, scene_index);
		}
		return 0;
	}
	if (command == PLEJD_CMD_TUNABLE_WHITE_TEMPERATURE) {
		LOG_INF("Plejd tunable-white response address=%u type=%u length=%u",
			decoded[0], decoded[2], length);
		if (length == 7U) {
			uint16_t kelvin = ((uint16_t)decoded[5] << 8) |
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
	if (command == PLEJD_CMD_OUTPUT_SET) {
		uint16_t kelvin;

		if (extract_white_balance(decoded, length, &kelvin)) {
			if (decoded[0] == 0U) {
				for (size_t i = 0; i < plejd_device_map_count(); i++) {
					const struct plejd_device_map_entry *device =
						plejd_device_map_at(i);

					report_color_temperature(device->address,
								 kelvin);
				}
			} else {
				report_color_temperature(decoded[0], kelvin);
			}
		}
		return 0;
	}
	if (command == PLEJD_CMD_EVENT_FIRED) {
		if (length < 7U) {
			LOG_WRN("Short Plejd button event: %u bytes", length);
			return -EMSGSIZE;
		}

		uint8_t address = decoded[5];
		uint8_t button = decoded[6];
		bool released = length >= 8U && decoded[length - 1U] == 0U;

		LOG_INF("Plejd button event address=%u button=%u action=%s",
			address, button, released ? "release" : "press");
		if (!released && button_was_double_clicked(address, button)) {
			LOG_INF("Plejd button event address=%u button=%u action=double_click",
				address, button);
			const struct plejd_scene_button_map_entry *scene_button =
				plejd_scene_button_map_find(address, button);
			if (scene_button != NULL) {
				const struct plejd_scene_map_entry *scene =
					plejd_scene_map_find(
						scene_button->scene_index);
				plejd_matter_update_scene(
					scene_button->scene_index, true);
				LOG_INF("Plejd scene activated source=button "
					"scene=\"%s\" index=%u",
					scene != NULL ? scene->name : "unknown",
					scene_button->scene_index);
			}
		}

		*button_event = true;
		return 0;
	}

	if (command == PLEJD_CMD_GROUP_OUTPUT_STATE ||
	    command == PLEJD_CMD_GROUP_OUTPUT_STATE_AND_LEVEL ||
	    command == PLEJD_CMD_OUTPUT_STATE_AND_LEVEL) {
		if (length < 6U) {
			LOG_WRN("Short Plejd output-state event: %u bytes", length);
			return -EMSGSIZE;
		}

		uint8_t address = decoded[0];
		if (address == 0U) {
			for (size_t i = 0; i < plejd_device_map_count(); i++) {
				const struct plejd_device_map_entry *device =
					plejd_device_map_at(i);
				if (device != NULL && device->thermostat != 0U) {
					report_thermostat_lastdata(device->address,
								   decoded, command,
								   length);
				}
			}
		} else {
			report_thermostat_lastdata(address, decoded, command,
						   length);
		}
		bool on = decoded[5] != 0U;
		bool dim_available =
			command != PLEJD_CMD_GROUP_OUTPUT_STATE && length >= 8U;
		uint16_t dim = dim_available ?
			(uint16_t)decoded[7] << 8 : 0U;

		if (address == 0U) {
			for (size_t i = 0; i < plejd_device_map_count(); i++) {
				const struct plejd_device_map_entry *device =
					plejd_device_map_at(i);

				report_output_state(device->address, on,
						    dim_available, dim,
						    "lastdata");
			}
		} else {
			report_output_state(address, on, dim_available, dim,
					    "lastdata");
		}
	}

	return 0;
}

