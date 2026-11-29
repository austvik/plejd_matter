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
                (17, "Dimmer", "Unassigned", True),
                (18, "Relay", "Unassigned", False),
            ],
        )

    def test_missing_traits_default_to_on_off_only(self):
        data = {
            "devices": [{"deviceId": "unknown", "title": "Unknown"}],
            "outputAddress": {"unknown": [19]},
        }

        self.assertEqual(
            device_map(data),
            [(19, "Unknown", "Unassigned", False)],
        )


if __name__ == "__main__":
    unittest.main()
