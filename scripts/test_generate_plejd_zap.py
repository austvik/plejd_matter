import json
import tempfile
import unittest
from pathlib import Path

from generate_plejd_zap import generate_matter, generate_zap


class GeneratePlejdMatterTest(unittest.TestCase):
    def test_zap_placeholder_includes_all_command_clusters(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp_path = Path(temp_dir)
            bridge_path = temp_path / "bridge.zap"
            dimmable_path = temp_path / "dimmable.zap"
            tunable_white_path = temp_path / "tunable_white.zap"
            thermostat_path = temp_path / "thermostat.zap"
            temperature_sensor_path = temp_path / "temperature_sensor.zap"
            occupancy_path = temp_path / "occupancy.zap"
            output_path = temp_path / "generated" / "bridge.zap"
            bridge_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-rootdevice"},'
                '{"id": 2, "deviceTypeName": "MA-aggregator"},'
                '{"id": 3, "deviceTypeName": "MA-onofflight", "clusters": ['
                '{"name": "On/Off", "side": "server", "commands": ['
                '{"name": "On", "isIncoming": 1}]}]}'
                '], "endpoints": ['
                '{"endpointId": 0, "endpointTypeName": "MA-rootdevice", '
                '"endpointTypeIndex": 0},'
                '{"endpointId": 1, "endpointTypeName": "MA-aggregator", '
                '"endpointTypeIndex": 1},'
                '{"endpointId": 2, "endpointTypeName": "MA-onofflight", '
                '"endpointTypeIndex": 2}]}',
                encoding="utf-8",
            )
            dimmable_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-dimmablelight", '
                '"clusters": [{"name": "Level Control", "side": "server", '
                '"enabled": 1, "commands": [{"name": "MoveToLevelWithOnOff", '
                '"isIncoming": 1}]},'
                '{"name": "On/Off", "side": "server"}]}]}',
                encoding="utf-8",
            )
            tunable_white_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-colortemperaturelight", '
                '"clusters": [{"name": "Color Control", "side": "server", '
                '"enabled": 1, "commands": [{"name": "MoveToColorTemperature", '
                '"isIncoming": 1}]},'
                '{"name": "On/Off", "side": "server"}]}]}',
                encoding="utf-8",
            )
            thermostat_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-thermostat", '
                '"clusters": [{"name": "Thermostat"}]}]}',
                encoding="utf-8",
            )
            temperature_sensor_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-tempsensor", '
                '"clusters": [{"name": "Temperature Measurement", '
                '"side": "server"}]}]}',
                encoding="utf-8",
            )
            occupancy_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-occupancysensor", '
                '"clusters": [{"name": "Occupancy Sensing", '
                '"side": "server", "enabled": 1}]}]}',
                encoding="utf-8",
            )

            generate_zap(
                bridge_path,
                dimmable_path,
                tunable_white_path,
                thermostat_path,
                temperature_sensor_path,
                output_path,
                occupancy_path,
            )

            result = json.loads(output_path.read_text(encoding="utf-8"))
            placeholder = next(
                endpoint
                for endpoint in result["endpoints"]
                if endpoint["endpointId"] == 2
            )
            self.assertEqual(placeholder["endpointTypeName"], "MA-thermostat")
            self.assertEqual(
                result["endpointTypes"][2]["clusters"][0]["name"],
                "Level Control",
            )
            self.assertEqual(placeholder["endpointTypeIndex"], 4)
            self.assertEqual(
                result["endpointTypes"][4]["clusters"][0]["name"],
                "Thermostat",
            )
            self.assertEqual(
                result["endpointTypes"][4]["clusters"][1]["name"],
                "Temperature Measurement",
            )
            self.assertEqual(
                result["endpointTypes"][4]["clusters"][2]["name"], "On/Off"
            )
            self.assertEqual(
                result["endpointTypes"][4]["clusters"][2]["commands"][0][
                    "name"
                ],
                "On",
            )
            self.assertEqual(
                result["endpointTypes"][4]["clusters"][3]["name"],
                "Occupancy Sensing",
            )
            placeholder_clusters = result["endpointTypes"][
                placeholder["endpointTypeIndex"]
            ]["clusters"]
            for cluster_name, command_name in (
                ("Level Control", "MoveToLevelWithOnOff"),
                ("Color Control", "MoveToColorTemperature"),
            ):
                cluster = next(c for c in placeholder_clusters if c["name"] == cluster_name)
                self.assertEqual(cluster["side"], "server")
                self.assertEqual(cluster["enabled"], 1)
                self.assertIn(
                    {"name": command_name, "isIncoming": 1}, cluster["commands"]
                )
            self.assertFalse(
                any(
                    endpoint_type["deviceTypeName"] == "MA-onofflight"
                    for endpoint_type in result["endpointTypes"]
                )
            )
            onoff_server_type_count = sum(
                any(
                    cluster.get("name") == "On/Off"
                    and cluster.get("side") == "server"
                    for cluster in endpoint_type.get("clusters", [])
                )
                for endpoint_type in result["endpointTypes"]
            )
            self.assertEqual(onoff_server_type_count, 3)

    def test_adds_light_clusters_and_server_definitions(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp_path = Path(temp_dir)
            bridge_path = temp_path / "bridge.matter"
            dimmable_path = temp_path / "dimmable.matter"
            tunable_white_path = temp_path / "tunable_white.matter"
            thermostat_path = temp_path / "thermostat.matter"
            temperature_sensor_path = temp_path / "temperature_sensor.matter"
            occupancy_path = temp_path / "occupancy.matter"
            output_path = temp_path / "generated" / "bridge.matter"
            bridge_path.write_text(
                "cluster OnOff = 6 {\n  command On(): DefaultSuccess = 1;\n}\n"
                "server cluster Switch {\n"
                "  ram attribute numberOfPositions default = 2;\n"
                "}\n"
                "endpoint 2 {\n"
                "  device type ma_onofflight = 256, version 3;\n"
                "  server cluster OnOff {\n"
                "    handle command On;\n"
                "  }\n"
                "}\n",
                encoding="utf-8",
            )
            dimmable_path.write_text(
                "cluster LevelControl = 8 {\n"
                "  request struct MoveRequest {\n"
                "    int8u mode = 0;\n"
                "  }\n"
                "  command Move(MoveRequest): DefaultSuccess = 1;\n"
                "}\n"
                "server cluster LevelControl {\n"
                "  handle command Move;\n"
                "}\n",
                encoding="utf-8",
            )
            tunable_white_path.write_text(
                "cluster ColorControl = 768 {\n"
                "  command MoveToColorTemperature(): DefaultSuccess = 10;\n"
                "}\n"
                "server cluster ColorControl {\n"
                "  handle command MoveToColorTemperature;\n"
                "}\n",
                encoding="utf-8",
            )
            thermostat_path.write_text(
                "cluster Thermostat = 513 {\n"
                "  revision 9;\n"
                "  command SetpointRaiseLower(): DefaultSuccess = 0;\n"
                "}\n"
                "server cluster Thermostat {\n"
                "  handle command SetpointRaiseLower;\n"
                "}\n",
                encoding="utf-8",
            )
            temperature_sensor_path.write_text(
                "server cluster TemperatureMeasurement {\n"
                "  callback attribute measuredValue;\n"
                "}\n",
                encoding="utf-8",
            )
            occupancy_path.write_text(
                "cluster OccupancySensing = 1030 {\n"
                "  readonly attribute bitmap8 occupancy = 0;\n"
                "}\n"
                "server cluster OccupancySensing {\n"
                "  callback attribute occupancy;\n"
                "}\n",
                encoding="utf-8",
            )

            generate_matter(
                bridge_path,
                dimmable_path,
                tunable_white_path,
                thermostat_path,
                temperature_sensor_path,
                output_path,
                occupancy_path,
            )

            result = output_path.read_text(encoding="utf-8")
            self.assertIn("server cluster OnOff", result)
            self.assertNotIn("server cluster Switch", result)
            self.assertIn("cluster LevelControl = 8", result)
            self.assertIn("server cluster LevelControl", result)
            self.assertIn("cluster ColorControl = 768", result)
            self.assertIn("server cluster ColorControl", result)
            self.assertIn("cluster Thermostat = 513", result)
            self.assertIn("server cluster Thermostat", result)
            self.assertIn("cluster OccupancySensing = 1030", result)
            self.assertIn("server cluster OccupancySensing", result)
            self.assertIn(
                "server cluster TemperatureMeasurement",
                result,
            )
            self.assertEqual(result.count("server cluster LevelControl"), 1)
            self.assertEqual(result.count("server cluster ColorControl"), 1)
            self.assertEqual(result.count("server cluster Thermostat"), 1)
            self.assertEqual(result.count("server cluster OccupancySensing"), 1)
            self.assertEqual(
                result.count("server cluster TemperatureMeasurement"), 1
            )
            self.assertLess(
                result.index("cluster LevelControl = 8"),
                result.index("endpoint 2"),
            )
            self.assertLess(
                result.index("cluster ColorControl = 768"),
                result.index("endpoint 2"),
            )
            self.assertGreater(
                result.index("server cluster LevelControl"),
                result.index("endpoint 2"),
            )
            self.assertGreater(
                result.index("server cluster ColorControl"),
                result.index("endpoint 2"),
            )
            self.assertGreater(
                result.index("server cluster Thermostat"),
                result.index("endpoint 2"),
            )
            self.assertGreater(
                result.index("server cluster TemperatureMeasurement"),
                result.index("endpoint 2"),
            )
            self.assertIn(
                "device type ma_thermostat = 769, version 4;",
                result,
            )

    def test_rejects_duplicate_light_cluster_definition(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp_path = Path(temp_dir)
            bridge_path = temp_path / "bridge.matter"
            dimmable_path = temp_path / "dimmable.matter"
            tunable_white_path = temp_path / "tunable_white.matter"
            thermostat_path = temp_path / "thermostat.matter"
            temperature_sensor_path = temp_path / "temperature_sensor.matter"
            bridge_path.write_text(
                "cluster LevelControl = 8 {}\n", encoding="utf-8"
            )
            dimmable_path.write_text(
                "cluster LevelControl = 8 {}\n"
                "server cluster LevelControl {}\n",
                encoding="utf-8",
            )
            tunable_white_path.write_text(
                "cluster ColorControl = 768 {}\n"
                "server cluster ColorControl {}\n",
                encoding="utf-8",
            )
            thermostat_path.write_text(
                "cluster Thermostat = 513 {}\n"
                "server cluster Thermostat {}\n",
                encoding="utf-8",
            )
            temperature_sensor_path.write_text(
                "server cluster TemperatureMeasurement {}\n",
                encoding="utf-8",
            )

            with self.assertRaisesRegex(ValueError, "already defines"):
                generate_matter(
                    bridge_path,
                    dimmable_path,
                    tunable_white_path,
                    thermostat_path,
                    temperature_sensor_path,
                    temp_path / "output.matter",
                )


if __name__ == "__main__":
    unittest.main()
