import json
import tempfile
import unittest
from pathlib import Path

from generate_plejd_zap import generate_matter, generate_zap


class GeneratePlejdMatterTest(unittest.TestCase):
    def test_zap_placeholder_uses_dimmable_light_type(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp_path = Path(temp_dir)
            bridge_path = temp_path / "bridge.zap"
            dimmable_path = temp_path / "dimmable.zap"
            tunable_white_path = temp_path / "tunable_white.zap"
            output_path = temp_path / "generated" / "bridge.zap"
            bridge_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-rootdevice"},'
                '{"id": 2, "deviceTypeName": "MA-aggregator"},'
                '{"id": 3, "deviceTypeName": "MA-onofflight"}'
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
                '"clusters": [{"name": "Level Control"}]}]}',
                encoding="utf-8",
            )
            tunable_white_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-colortemperaturelight", '
                '"clusters": [{"name": "Color Control"}]}]}',
                encoding="utf-8",
            )

            generate_zap(
                bridge_path, dimmable_path, tunable_white_path, output_path
            )

            result = json.loads(output_path.read_text(encoding="utf-8"))
            placeholder = next(
                endpoint
                for endpoint in result["endpoints"]
                if endpoint["endpointId"] == 2
            )
            self.assertEqual(
                placeholder["endpointTypeName"], "MA-colortemperaturelight"
            )
            self.assertEqual(
                result["endpointTypes"][3]["clusters"][0]["name"],
                "Level Control",
            )
            self.assertEqual(
                placeholder["endpointTypeIndex"], 4
            )
            self.assertEqual(
                result["endpointTypes"][4]["clusters"][0]["name"],
                "Color Control",
            )

    def test_adds_light_clusters_and_server_definitions(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp_path = Path(temp_dir)
            bridge_path = temp_path / "bridge.matter"
            dimmable_path = temp_path / "dimmable.matter"
            tunable_white_path = temp_path / "tunable_white.matter"
            output_path = temp_path / "generated" / "bridge.matter"
            bridge_path.write_text(
                "cluster OnOff = 6 {\n  command On(): DefaultSuccess = 1;\n}\n"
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

            generate_matter(
                bridge_path, dimmable_path, tunable_white_path, output_path
            )

            result = output_path.read_text(encoding="utf-8")
            self.assertIn("server cluster OnOff", result)
            self.assertIn("cluster LevelControl = 8", result)
            self.assertIn("server cluster LevelControl", result)
            self.assertIn("cluster ColorControl = 768", result)
            self.assertIn("server cluster ColorControl", result)
            self.assertEqual(result.count("server cluster LevelControl"), 1)
            self.assertEqual(result.count("server cluster ColorControl"), 1)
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
            self.assertIn(
                "device type ma_colortemperaturelight = 268, version 1;",
                result,
            )

    def test_rejects_duplicate_light_cluster_definition(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp_path = Path(temp_dir)
            bridge_path = temp_path / "bridge.matter"
            dimmable_path = temp_path / "dimmable.matter"
            tunable_white_path = temp_path / "tunable_white.matter"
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

            with self.assertRaisesRegex(ValueError, "already defines"):
                generate_matter(
                    bridge_path,
                    dimmable_path,
                    tunable_white_path,
                    temp_path / "output.matter",
                )


if __name__ == "__main__":
    unittest.main()
