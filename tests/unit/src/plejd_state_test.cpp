#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include <zephyr/kernel.h>
#include <zephyr/ztest.h>

#include "matter/matter_bridge.h"
#include "plejd/protocol.h"

#include "plejd/plejd_state.h"

namespace {

constexpr uint8_t kDimmable = 11;
constexpr uint8_t kTunable = 29;
constexpr uint8_t kThermostat = 36;

struct OutputCall {
	uint8_t address;
	bool on;
	uint8_t level;
	bool update_level;
};

struct ThermostatCall {
	uint8_t address;
	int16_t temperature;
	bool temperature_known;
	int16_t setpoint;
	uint8_t mode;
	bool heating_known;
	bool heating;
};

struct ColorCall {
	uint8_t address;
	uint16_t mireds;
};

struct SceneCall {
	uint8_t index;
	bool active;
};

constexpr int kMaxCalls = 16;

OutputCall outputs[kMaxCalls];
int output_count;
ThermostatCall thermostats[kMaxCalls];
int thermostat_count;
ColorCall colors[kMaxCalls];
int color_count;
SceneCall scenes[kMaxCalls];
int scene_count;
int motion_count;
int motion_clear_count;
PlejdBridge::State decoder;
const PlejdBridge::State emptyDecoder{};

void reset_all()
{
	output_count = thermostat_count = color_count = scene_count =
		motion_count = 0;
	motion_clear_count = 0;
	decoder = emptyDecoder;
}

void *setup(void)
{
	return NULL;
}

void before(void *)
{
	reset_all();
}

/* Builds a 10-byte light-level record. */
void lightlevel_record(uint8_t *out, uint8_t address, uint8_t state,
		       uint16_t dim)
{
	memset(out, 0, PlejdBridge::Protocol::kLightlevelRecordSize);
	out[0] = address;
	out[1] = state;
	out[5] = dim & 0xff;
	out[6] = dim >> 8;
}

int lastdata(uint8_t address, PlejdBridge::Protocol::Command command, const uint8_t *payload,
	     size_t payload_length, bool *button_event = nullptr)
{
	const uint16_t commandValue = static_cast<uint16_t>(command);
	uint8_t packet[32] = { address, 0x01, 0x00,
			       (uint8_t)(commandValue >> 8), (uint8_t)commandValue };
	bool unused;

	memcpy(&packet[5], payload, payload_length);
	return decoder.HandleLastdata(packet, 5 + payload_length,
				      button_event ? *button_event : unused);
}

} // namespace

void plejd_matter_update_output(uint8_t address, bool on, uint8_t level,
				bool update_level)
{
	if (output_count < kMaxCalls) {
		outputs[output_count++] = { address, on, level, update_level };
	}
}

void plejd_matter_update_color_temperature(uint8_t address, uint16_t mireds)
{
	if (color_count < kMaxCalls) {
		colors[color_count++] = { address, mireds };
	}
}

void plejd_matter_update_thermostat(uint8_t address, int16_t temperature,
				    bool temperature_known, int16_t setpoint,
				    uint8_t mode, bool heating_known,
				    bool heating)
{
	if (thermostat_count < kMaxCalls) {
		thermostats[thermostat_count++] = {
			address, temperature, temperature_known, setpoint,
			mode, heating_known, heating
		};
	}
}

void plejd_matter_update_scene(uint8_t scene_index, bool active)
{
	if (scene_count < kMaxCalls) {
		scenes[scene_count++] = { scene_index, active };
	}
}

void plejd_matter_update_motion(uint8_t address, bool occupied)
{
	if ((address == 46 || address == 67) && occupied) {
		++motion_count;
	} else if (address == 67) {
		++motion_clear_count;
	}
}

ZTEST_SUITE(plejd_state, NULL, setup, before, NULL, NULL);

ZTEST(plejd_state, test_instances_track_devices_independently)
{
	static PlejdBridge::State other;
	other = emptyDecoder;
	uint8_t rec[10];
	lightlevel_record(rec, kDimmable, 1, 0x4000);

	zassert_equal(decoder.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(other.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(output_count, 2);
	zassert_equal(decoder.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(other.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(output_count, 2);
}

ZTEST(plejd_state, test_state_is_shared_between_notification_types)
{
	uint8_t rec[10];
	lightlevel_record(rec, kDimmable, 1, 0x4000);
	uint8_t packet[] = { kDimmable, 1, 0, 0, 0x97, 1 };
	bool button = true;

	zassert_equal(decoder.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(decoder.HandleLastdata(packet, sizeof(packet), button), 0);
	zassert_false(button);
	zassert_equal(output_count, 1);
	packet[5] = 0;
	zassert_equal(decoder.HandleLastdata(packet, sizeof(packet), button), 0);
	zassert_equal(output_count, 2);
	zassert_false(outputs[1].on);
}

ZTEST(plejd_state, test_equivalent_levels_from_both_sources_are_not_repeated)
{
	uint8_t rec[10];
	uint8_t full[] = { 1, 0, 0xff };
	uint8_t lower[] = { 1, 0, 0x80 };

	zassert_equal(lastdata(kDimmable, PlejdBridge::Protocol::Command::kOutputStateAndLevel,
			       full, sizeof(full)), 0);
	lightlevel_record(rec, kDimmable, 1, 0xfffe);
	zassert_equal(decoder.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(lastdata(kDimmable, PlejdBridge::Protocol::Command::kOutputStateAndLevel,
			       full, sizeof(full)), 0);
	zassert_equal(output_count, 1);
	zassert_equal(outputs[0].level, 254);

	lightlevel_record(rec, kDimmable, 1, 0x80ff);
	zassert_equal(decoder.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(lastdata(kDimmable, PlejdBridge::Protocol::Command::kOutputStateAndLevel,
			       lower, sizeof(lower)), 0);
	zassert_equal(output_count, 2);
	zassert_equal(outputs[1].level, 0x80);

	lightlevel_record(rec, kDimmable, 0, 0x8001);
	zassert_equal(decoder.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(output_count, 3);
	zassert_false(outputs[2].on);
}

/* Light-level characteristic */

ZTEST(plejd_state, test_lightlevel_rejects_bad_lengths)
{
	uint8_t data[20] = {};

	zassert_equal(decoder.HandleLightlevel(data, 0), -EMSGSIZE);
	zassert_equal(decoder.HandleLightlevel(data, 9), -EMSGSIZE);
	zassert_equal(decoder.HandleLightlevel(data, 11), -EMSGSIZE);
	zassert_equal(output_count, 0);
}

ZTEST(plejd_state, test_lightlevel_reports_initial_state)
{
	uint8_t rec[10];

	lightlevel_record(rec, kDimmable, 1, 0x8000);
	zassert_equal(decoder.HandleLightlevel(rec, sizeof(rec)), 0);
	zassert_equal(output_count, 1);
	zassert_equal(outputs[0].address, kDimmable);
	zassert_true(outputs[0].on);
	zassert_equal(outputs[0].level, 0x80);
	zassert_true(outputs[0].update_level);
}

ZTEST(plejd_state, test_lightlevel_unchanged_is_not_repeated)
{
	uint8_t rec[10];

	lightlevel_record(rec, kDimmable, 1, 0x4000);
	decoder.HandleLightlevel(rec, sizeof(rec));
	decoder.HandleLightlevel(rec, sizeof(rec));
	zassert_equal(output_count, 1);

	lightlevel_record(rec, kDimmable, 1, 0x5000);
	decoder.HandleLightlevel(rec, sizeof(rec));
	zassert_equal(output_count, 2);
	zassert_equal(outputs[1].level, 0x50);

	lightlevel_record(rec, kDimmable, 0, 0x5000);
	decoder.HandleLightlevel(rec, sizeof(rec));
	zassert_equal(output_count, 3);
	zassert_false(outputs[2].on);
}

ZTEST(plejd_state, test_lightlevel_level_is_clamped_to_254)
{
	uint8_t rec[10];

	lightlevel_record(rec, kDimmable, 1, 0xffff);
	decoder.HandleLightlevel(rec, sizeof(rec));
	zassert_equal(outputs[0].level, 254);
}

ZTEST(plejd_state, test_lightlevel_unmapped_address_does_not_update_level)
{
	uint8_t rec[10];

	lightlevel_record(rec, 200, 1, 0x4000);
	decoder.HandleLightlevel(rec, sizeof(rec));
	zassert_equal(output_count, 1);
	zassert_false(outputs[0].update_level);
}

ZTEST(plejd_state, test_lightlevel_handles_multiple_records)
{
	uint8_t recs[20];

	lightlevel_record(recs, kDimmable, 1, 0x1000);
	lightlevel_record(recs + 10, kTunable, 0, 0);
	zassert_equal(decoder.HandleLightlevel(recs, sizeof(recs)), 0);
	zassert_equal(output_count, 2);
	zassert_equal(outputs[0].address, kDimmable);
	zassert_equal(outputs[1].address, kTunable);
}

ZTEST(plejd_state, test_lightlevel_thermostat_is_routed_to_thermostat)
{
	uint8_t rec[10] = {};

	rec[0] = kThermostat;
	rec[1] = 0x00;
	rec[5] = 0x08; /* 21 C, setpoint 22 C */
	rec[6] = 0x1f;
	rec[7] = 0x80; /* heating */
	decoder.HandleLightlevel(rec, sizeof(rec));

	zassert_equal(output_count, 0);
	zassert_equal(thermostat_count, 1);
	zassert_equal(thermostats[0].address, kThermostat);
	zassert_equal(thermostats[0].temperature, 2100);
	zassert_equal(thermostats[0].setpoint, 2200);
	zassert_true(thermostats[0].temperature_known);
	zassert_true(thermostats[0].heating_known);
	zassert_true(thermostats[0].heating);

	/* Same state again is not reported twice. */
	decoder.HandleLightlevel(rec, sizeof(rec));
	zassert_equal(thermostat_count, 1);

	/* A sensor error marks the temperature as unknown. */
	rec[5] |= 0x20;
	decoder.HandleLightlevel(rec, sizeof(rec));
	zassert_equal(thermostat_count, 2);
	zassert_false(thermostats[1].temperature_known);
}

/* LastData: framing */

ZTEST(plejd_state, test_lastdata_rejects_short_packet)
{
	uint8_t packet[4] = { 1, 1, 0, 0 };
	bool button = true;

	zassert_equal(decoder.HandleLastdata(packet, 4, button),
		      -EMSGSIZE);
	zassert_false(button);
}

ZTEST(plejd_state, test_lastdata_rejects_unknown_version)
{
	uint8_t packet[6] = { 1, 0x02, 0, 0x00, 0x21, 3 };
	bool button;

	zassert_equal(decoder.HandleLastdata(packet, 6, button),
		      -EPROTO);
	zassert_equal(scene_count, 0);
}

ZTEST(plejd_state, test_lastdata_ignores_unknown_command)
{
	uint8_t payload[2] = { 0, 0 };

	zassert_equal(lastdata(kDimmable, static_cast<PlejdBridge::Protocol::Command>(0x7777),
			       payload, 2), 0);
	zassert_equal(output_count + scene_count + color_count, 0);
}

/* LastData: scenes */

ZTEST(plejd_state, test_scene_event_maps_known_scene)
{
	uint8_t payload[1] = { 7 };

	zassert_equal(lastdata(0, PlejdBridge::Protocol::Command::kScene, payload, 1), 0);
	zassert_equal(scene_count, 1);
	zassert_equal(scenes[0].index, 7);
	zassert_true(scenes[0].active);
}

ZTEST(plejd_state, test_scene_event_ignores_unknown_scene)
{
	uint8_t payload[1] = { 99 };

	zassert_equal(lastdata(0, PlejdBridge::Protocol::Command::kScene, payload, 1), 0);
	zassert_equal(scene_count, 0);
}

ZTEST(plejd_state, test_scene_event_without_index_is_rejected)
{
	uint8_t packet[5] = { 0, 1, 0, 0x00, 0x21 };
	bool button;

	zassert_equal(decoder.HandleLastdata(packet, 5, button),
		      -EMSGSIZE);
}

/* LastData: color temperature */

ZTEST(plejd_state, test_tunable_white_response_reports_mireds)
{
	uint8_t payload[2] = { 0x0c, 0xe4 }; /* 3300 K */

	zassert_equal(lastdata(kTunable, PlejdBridge::Protocol::Command::kTunableWhiteTemperature,
			       payload, 2), 0);
	zassert_equal(color_count, 1);
	zassert_equal(colors[0].address, kTunable);
	zassert_equal(colors[0].mireds, 303);
}

ZTEST(plejd_state, test_tunable_white_response_wrong_length_is_ignored)
{
	uint8_t payload[3] = { 0x0c, 0xe4, 0x00 };

	zassert_equal(lastdata(kTunable, PlejdBridge::Protocol::Command::kTunableWhiteTemperature,
			       payload, 3), 0);
	zassert_equal(color_count, 0);
}

ZTEST(plejd_state, test_color_temperature_out_of_range_is_dropped)
{
	uint8_t payload[2] = { 0x03, 0xe8 }; /* 1000 K = 1000 mireds */

	lastdata(kTunable, PlejdBridge::Protocol::Command::kTunableWhiteTemperature, payload, 2);
	zassert_equal(color_count, 0);
}

ZTEST(plejd_state, test_unrepresentable_color_temperature_is_dropped)
{
	uint8_t payload[2] = { 0x00, 0x0f };
	zassert_equal(lastdata(kTunable, PlejdBridge::Protocol::Command::kTunableWhiteTemperature,
			       payload, 2), 0);
	zassert_equal(color_count, 0);
}

ZTEST(plejd_state, test_color_temperature_ignored_for_non_tunable_device)
{
	uint8_t payload[2] = { 0x0c, 0xe4 };

	lastdata(kDimmable, PlejdBridge::Protocol::Command::kTunableWhiteTemperature, payload, 2);
	lastdata(200, PlejdBridge::Protocol::Command::kTunableWhiteTemperature, payload, 2);
	zassert_equal(color_count, 0);
}

ZTEST(plejd_state, test_output_set_whitebalance_reports_mireds)
{
	/* header: type 1, two payload bytes */
	uint8_t payload[3] = { 0x11, 0x0c, 0xe4 };

	zassert_equal(lastdata(kTunable, PlejdBridge::Protocol::Command::kOutputSet, payload, 3), 0);
	zassert_equal(color_count, 1);
	zassert_equal(colors[0].mireds, 303);
}

ZTEST(plejd_state, test_output_set_skips_other_mini_packages)
{
	/* Source mini-package (1 byte), then whitebalance. */
	uint8_t payload[5] = { 0x03, 0x01, 0x11, 0x0c, 0xe4 };

	lastdata(kTunable, PlejdBridge::Protocol::Command::kOutputSet, payload, 5);
	zassert_equal(color_count, 1);
}

ZTEST(plejd_state, test_output_set_extended_type_is_parsed)
{
	/* Type 0x0f + 0x02 = 0x11, one payload byte, then whitebalance. */
	uint8_t payload[7] = { 0x0f, 0x02, 0x00, 0x11, 0x0c, 0xe4, 0x00 };

	lastdata(kTunable, PlejdBridge::Protocol::Command::kOutputSet, payload, 6);
	zassert_equal(color_count, 1);
}

ZTEST(plejd_state, test_output_set_truncated_packages_are_ignored)
{
	uint8_t truncated_type[1] = { 0x0f };
	uint8_t truncated_payload[2] = { 0x11, 0x0c };
	uint8_t no_whitebalance[2] = { 0x03, 0x01 };

	lastdata(kTunable, PlejdBridge::Protocol::Command::kOutputSet, truncated_type, 1);
	lastdata(kTunable, PlejdBridge::Protocol::Command::kOutputSet, truncated_payload, 2);
	lastdata(kTunable, PlejdBridge::Protocol::Command::kOutputSet, no_whitebalance, 2);
	zassert_equal(color_count, 0);
}

ZTEST(plejd_state, test_output_set_broadcast_reaches_tunable_devices_only)
{
	uint8_t payload[3] = { 0x11, 0x0c, 0xe4 };

	lastdata(0, PlejdBridge::Protocol::Command::kOutputSet, payload, 3);
	zassert_equal(color_count, 1);
	zassert_equal(colors[0].address, kTunable);
}

/* LastData: buttons */

ZTEST(plejd_state, test_button_press_sets_button_event)
{
	uint8_t payload[2] = { 31, 2 };
	bool button = false;

	zassert_equal(lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 2, &button),
		      0);
	zassert_true(button);
	zassert_equal(scene_count, 0);
}

ZTEST(plejd_state, test_button_double_click_activates_mapped_scene)
{
	uint8_t payload[2] = { 31, 2 };

	lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 2);
	k_msleep(100);
	lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 2);
	zassert_equal(scene_count, 1);
	zassert_equal(scenes[0].index, 7);
	zassert_true(scenes[0].active);
}

ZTEST(plejd_state, test_button_slow_second_press_is_not_double_click)
{
	uint8_t payload[2] = { 31, 2 };

	lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 2);
	k_msleep(PlejdBridge::Protocol::kDoubleClickWindowMs + 100);
	lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 2);
	zassert_equal(scene_count, 0);
}

ZTEST(plejd_state, test_button_release_does_not_count_as_press)
{
	uint8_t press[2] = { 55, 0 };
	uint8_t release[3] = { 55, 0, 0 };
	bool button = false;

	lastdata(0, PlejdBridge::Protocol::Command::kEventFired, press, 2);
	lastdata(0, PlejdBridge::Protocol::Command::kEventFired, release, 3, &button);
	zassert_true(button);
	zassert_equal(scene_count, 0);
}

ZTEST(plejd_state, test_button_double_click_on_unmapped_button_does_nothing)
{
	uint8_t payload[2] = { 60, 5 };

	lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 2);
	lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 2);
	zassert_equal(scene_count, 0);
}

ZTEST(plejd_state, test_button_tracking_survives_more_buttons_than_slots)
{
	for (uint8_t b = 0; b < 40; b++) {
		uint8_t payload[2] = { 100, b };

		zassert_equal(lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 2), 0);
	}
	zassert_equal(scene_count, 0);
}

ZTEST(plejd_state, test_button_event_without_button_is_rejected)
{
	uint8_t payload[1] = { 31 };

	zassert_equal(lastdata(0, PlejdBridge::Protocol::Command::kEventFired, payload, 1),
		      -EMSGSIZE);
}

/* LastData: output state */

ZTEST(plejd_state, test_motion_source_minipackage_reports_mapped_input)
{
	uint8_t motion[] = { 0x03, 0x03 };

	lastdata(46, PlejdBridge::Protocol::Command::kOutputSet, motion,
		 sizeof(motion));
	zassert_equal(motion_count, 1);

	uint8_t manual[] = { 0x03, 0x01 };
	lastdata(46, PlejdBridge::Protocol::Command::kOutputSet, manual,
		 sizeof(manual));
	zassert_equal(motion_count, 1);

	lastdata(200, PlejdBridge::Protocol::Command::kOutputSet, motion,
		 sizeof(motion));
	zassert_equal(motion_count, 1);
}

ZTEST(plejd_state, test_motion_is_inferred_from_attached_output_state)
{
	uint8_t on[] = { 1 };
	uint8_t off[] = { 0 };

	lastdata(67, PlejdBridge::Protocol::Command::kGroupOutputState, on,
		 sizeof(on));
	zassert_equal(motion_count, 1);
	lastdata(67, PlejdBridge::Protocol::Command::kGroupOutputState, off,
		 sizeof(off));
	zassert_equal(motion_clear_count, 1);
}

ZTEST(plejd_state, test_output_state_with_level)
{
	uint8_t payload[3] = { 1, 0x00, 0x80 };

	zassert_equal(lastdata(kDimmable, PlejdBridge::Protocol::Command::kOutputStateAndLevel,
			       payload, 3), 0);
	zassert_equal(output_count, 1);
	zassert_true(outputs[0].on);
	zassert_equal(outputs[0].level, 0x80);
	zassert_true(outputs[0].update_level);
}

ZTEST(plejd_state, test_group_output_state_has_no_level)
{
	uint8_t payload[1] = { 1 };

	lastdata(kDimmable, PlejdBridge::Protocol::Command::kGroupOutputState, payload, 1);
	zassert_equal(output_count, 1);
	zassert_true(outputs[0].on);
	zassert_false(outputs[0].update_level);
}

ZTEST(plejd_state, test_output_state_is_not_repeated_when_unchanged)
{
	uint8_t payload[3] = { 1, 0x00, 0x80 };

	lastdata(kDimmable, PlejdBridge::Protocol::Command::kGroupOutputStateAndLevel, payload, 3);
	lastdata(kDimmable, PlejdBridge::Protocol::Command::kGroupOutputStateAndLevel, payload, 3);
	zassert_equal(output_count, 1);

	payload[0] = 0;
	lastdata(kDimmable, PlejdBridge::Protocol::Command::kGroupOutputStateAndLevel, payload, 3);
	zassert_equal(output_count, 2);
	zassert_false(outputs[1].on);
}

ZTEST(plejd_state, test_group_output_state_for_unmapped_address)
{
	uint8_t payload[1] = { 1 };

	lastdata(200, PlejdBridge::Protocol::Command::kGroupOutputState, payload, 1);
	zassert_equal(output_count, 1);
	zassert_false(outputs[0].update_level);
}

ZTEST(plejd_state, test_output_state_without_state_byte_is_rejected)
{
	uint8_t packet[5] = { 1, 1, 0, 0x00, 0xc8 };
	bool button;

	zassert_equal(decoder.HandleLastdata(packet, 5, button),
		      -EMSGSIZE);
}

ZTEST(plejd_state, test_output_state_broadcast_updates_non_thermostat_devices)
{
	uint8_t payload[1] = { 1 };

	lastdata(0, PlejdBridge::Protocol::Command::kGroupOutputState, payload, 1);
	zassert_equal(output_count, 2);
	zassert_equal(outputs[0].address, kDimmable);
	zassert_equal(outputs[1].address, kTunable);
}

ZTEST(plejd_state, test_output_state_reports_thermostat)
{
	/* state, then packed bytes: 21 C, setpoint 22 C, heating. */
	uint8_t payload[4] = { 0x00, 0x08, 0x1f, 0x80 };

	lastdata(kThermostat, PlejdBridge::Protocol::Command::kOutputStateAndLevel, payload, 4);
	zassert_equal(thermostat_count, 1);
	zassert_equal(thermostats[0].temperature, 2100);
	zassert_equal(thermostats[0].setpoint, 2200);
	zassert_true(thermostats[0].heating);
	zassert_equal(output_count, 0);
}

ZTEST(plejd_state, test_output_state_thermostat_without_heating_byte)
{
	uint8_t payload[3] = { 0x00, 0x08, 0x1f };

	lastdata(kThermostat, PlejdBridge::Protocol::Command::kOutputStateAndLevel, payload, 3);
	zassert_equal(thermostat_count, 1);
	zassert_false(thermostats[0].heating_known);
}

ZTEST(plejd_state, test_thermostat_keeps_last_heating_flag_when_unknown)
{
	uint8_t with_heating[4] = { 0x00, 0x08, 0x1f, 0x80 };
	uint8_t warmer[3] = { 0x00, 0x08, 0x20 };

	lastdata(kThermostat, PlejdBridge::Protocol::Command::kOutputStateAndLevel, with_heating, 4);
	lastdata(kThermostat, PlejdBridge::Protocol::Command::kOutputStateAndLevel, warmer, 3);
	zassert_equal(thermostat_count, 2);
	zassert_true(thermostats[1].heating_known);
	zassert_true(thermostats[1].heating);
}

ZTEST(plejd_state, test_output_state_broadcast_reaches_thermostat)
{
	uint8_t payload[4] = { 0x00, 0x08, 0x1f, 0x80 };

	lastdata(0, PlejdBridge::Protocol::Command::kOutputStateAndLevel, payload, 4);
	zassert_equal(thermostat_count, 1);
	zassert_equal(thermostats[0].address, kThermostat);
}

ZTEST(plejd_state, test_thermostat_group_state_is_not_reported)
{
	uint8_t payload[1] = { 1 };

	lastdata(kThermostat, PlejdBridge::Protocol::Command::kGroupOutputState, payload, 1);
	zassert_equal(thermostat_count, 0);
	zassert_equal(output_count, 0);
}
