import json
import tempfile
import unittest
from pathlib import Path

from generate_plejd_config import device_map, generate_config, scene_button_map, scene_map


class DeviceMapTest(unittest.TestCase):
    def test_generated_counts_preserve_empty_scene_maps(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            env = root / "env"
            diagnostics = root / "diagnostics.json"
            env.write_text("PLEJD_CRYPTO_KEY=" + "-".join(["00"] * 16), encoding="utf-8")
            diagnostics.write_text(json.dumps({"data": {
                "devices": [{"deviceId": "relay", "title": "Relay", "traits": 0}],
                "outputAddress": {"relay": [17]},
            }}), encoding="utf-8")
            map_header = root / "device_map_data.h"
            generate_config(env, diagnostics, root / "config.h", root / "config.c", map_header)

            generated = map_header.read_text(encoding="utf-8")
            self.assertIn("inline constexpr size_t kPlejdDeviceMapCount = 1;", generated)
            self.assertIn("inline constexpr size_t kPlejdSceneMapCount = 0;", generated)
            self.assertIn("inline constexpr size_t kPlejdSceneButtonMapCount = 0;", generated)

    def test_device_traits_identify_dimmable_outputs(self):
        data = {
            "devices": [
                {"deviceId": "dim", "title": "Dimmer", "traits": 2},
                {"deviceId": "relay", "title": "Relay", "traits": "0x1"},
            ],
            "outputAddress": {"dim": [17], "relay": [18]},
        }

        self.assertEqual(
            device_map(data),
            [
                (17, "Dimmer", "Unassigned", True, False, 0, 0, False, 0, 0, 3),
                (18, "Relay", "Unassigned", False, False, 0, 0, False, 0, 0, 4),
            ],
        )

    def test_tunable_white_outputs_use_their_own_temperature_ranges(self):
        data = {
            "devices": [
                {"deviceId": "tunable", "title": "Tunable", "traits": "0x6"},
            ],
            "outputAddress": {"tunable": {"0": 17, "1": 18}},
            "outputSettings": [
                {
                    "deviceId": "tunable",
                    "output": 0,
                    "colorTemperature": {
                        "minTemperature": 2700,
                        "maxTemperature": 6500,
                    },
                },
                {
                    "deviceId": "tunable",
                    "output": 1,
                    "colorTemperature": {
                        "minTemperature": 2200,
                        "maxTemperature": 4000,
                    },
                },
            ],
        }

        self.assertEqual(
            device_map(data),
            [
                (17, "Tunable", "Unassigned", True, True, 154, 370, False, 0, 0, 3),
                (18, "Tunable", "Unassigned", True, True, 250, 455, False, 0, 0, 4),
            ],
        )

    def test_missing_traits_default_to_on_off_only(self):
        data = {
            "devices": [{"deviceId": "unknown", "title": "Unknown"}],
            "outputAddress": {"unknown": [19]},
        }

        self.assertEqual(
            device_map(data),
            [(19, "Unknown", "Unassigned", False, False, 0, 0, False, 0, 0, 3)],
        )

    def test_devices_without_titles_are_not_mapped(self):
        data = {
            "devices": [
                {"deviceId": "untitled-output", "traits": 0},
                {"deviceId": "untitled-device"},
            ],
            "outputAddress": {"untitled-output": [22]},
            "deviceAddress": {"untitled-device": 23},
        }

        self.assertEqual(device_map(data), [])

    def test_untitled_outputs_reserve_endpoint_ids(self):
        data = {
            "devices": [
                {"deviceId": "untitled", "traits": 0},
                {"deviceId": "named", "title": "Named", "traits": 0},
            ],
            "outputAddress": {"untitled": [22], "named": [23]},
        }

        self.assertEqual(
            device_map(data),
            [(23, "Named", "Unassigned", False, False, 0, 0, False, 0, 0, 4)],
        )

    def test_floor_thermostat_uses_user_temperature_limits(self):
        data = {
            "devices": [
                {"deviceId": "thermostat", "title": "Floor", "traits": "0x28"},
            ],
            "outputAddress": {"thermostat": [20]},
            "outputSettings": [
                {
                    "deviceId": "thermostat",
                    "output": 0,
                    "climateSettings": {
                        "temperatureLimits": {
                            "minUserInputTemperature": 15,
                            "maxUserInputTemperature": 27,
                        }
                    },
                }
            ],
        }

        self.assertEqual(
            device_map(data),
            [(20, "Floor", "Unassigned", False, False, 0, 0, True, 1500, 2700, 3)],
        )

    def test_pwm_climate_output_is_not_mapped_as_supported_thermostat(self):
        data = {
            "devices": [
                {"deviceId": "pwm", "title": "PWM", "traits": "0xA8"},
            ],
            "outputAddress": {"pwm": [21]},
        }

        self.assertEqual(
            device_map(data),
            [(21, "PWM", "Unassigned", False, False, 0, 0, False, 0, 0, 3)],
        )

    def test_scene_map_uses_indices_and_omits_hidden_scenes(self):
        data = {
            "scenes": [
                {"sceneId": "visible-b", "title": "Evening"},
                {
                    "sceneId": "hidden",
                    "title": "Hidden",
                    "hiddenFromSceneList": True,
                },
                {"sceneId": "visible-a", "title": "Morning"},
            ],
            "sceneIndex": {
                "visible-a": 3,
                "visible-b": "0x02",
                "hidden": 1,
            },
        }

        self.assertEqual(
            scene_map(data, endpoint_base=37),
            [
                (2, "visible-b", "Evening", 37),
                (3, "visible-a", "Morning", 38),
            ],
        )

    def test_scene_map_rejects_visible_scenes_without_an_index(self):
        with self.assertRaisesRegex(ValueError, "without an index"):
            scene_map(
                {
                    "scenes": [{"sceneId": "missing", "title": "Missing"}],
                    "sceneIndex": {},
                }
            )

    def test_scene_button_map_links_double_clicks_to_visible_scenes(self):
        data = {
            "scenes": [
                {"sceneId": "visible", "title": "Evening"},
                {
                    "sceneId": "hidden",
                    "title": "Hidden",
                    "hiddenFromSceneList": True,
                },
            ],
            "sceneIndex": {"visible": 10, "hidden": 11},
            "inputSettings": [
                {
                    "deviceId": "switch",
                    "input": 2,
                    "doubleClick": "visible",
                },
                {
                    "deviceId": "switch",
                    "input": 0,
                    "doubleClick": "hidden",
                },
                {
                    "deviceId": "switch",
                    "input": 1,
                    "doubleClick": None,
                },
            ],
            "inputAddress": {"switch": {"2": 32, "0": 33, "1": 34}},
        }

        self.assertEqual(scene_button_map(data), [(32, 2, 10)])

    def test_scene_button_map_rejects_missing_input_address(self):
        with self.assertRaisesRegex(ValueError, "invalid scene-button mapping"):
            scene_button_map(
                {
                    "scenes": [{"sceneId": "visible", "title": "Evening"}],
                    "sceneIndex": {"visible": 10},
                    "inputSettings": [
                        {
                            "deviceId": "switch",
                            "input": 2,
                            "doubleClick": "visible",
                        }
                    ],
                    "inputAddress": {"switch": {}},
                }
            )


if __name__ == "__main__":
    unittest.main()
