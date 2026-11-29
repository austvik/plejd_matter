import unittest

from generate_plejd_config import device_map


class DeviceMapTest(unittest.TestCase):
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
                (17, "Dimmer", "Unassigned", True, False, 0, 0, False, 0, 0),
                (18, "Relay", "Unassigned", False, False, 0, 0, False, 0, 0),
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
                (17, "Tunable", "Unassigned", True, True, 154, 370, False, 0, 0),
                (18, "Tunable", "Unassigned", True, True, 250, 455, False, 0, 0),
            ],
        )

    def test_missing_traits_default_to_on_off_only(self):
        data = {
            "devices": [{"deviceId": "unknown", "title": "Unknown"}],
            "outputAddress": {"unknown": [19]},
        }

        self.assertEqual(
            device_map(data),
            [(19, "Unknown", "Unassigned", False, False, 0, 0, False, 0, 0)],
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
            [(20, "Floor", "Unassigned", False, False, 0, 0, True, 1500, 2700)],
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
            [(21, "PWM", "Unassigned", False, False, 0, 0, False, 0, 0)],
        )


if __name__ == "__main__":
    unittest.main()
