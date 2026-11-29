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
            light_path = temp_path / "light_bulb.zap"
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
            light_path.write_text(
                '{"endpointTypes": ['
                '{"id": 1, "deviceTypeName": "MA-dimmablelight", '
                '"clusters": [{"name": "Level Control"}]}]}',
                encoding="utf-8",
            )

            generate_zap(bridge_path, light_path, output_path)

            result = json.loads(output_path.read_text(encoding="utf-8"))
            placeholder = next(
                endpoint
                for endpoint in result["endpoints"]
                if endpoint["endpointId"] == 2
            )
            self.assertEqual(
                placeholder["endpointTypeName"], "MA-dimmablelight"
            )
            self.assertEqual(placeholder["endpointTypeIndex"], 3)
            self.assertEqual(
                result["endpointTypes"][3]["clusters"][0]["name"],
                "Level Control",
            )

    def test_adds_level_control_cluster_and_server_definition(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp_path = Path(temp_dir)
            bridge_path = temp_path / "bridge.matter"
            light_path = temp_path / "light_bulb.matter"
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
            light_path.write_text(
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

            generate_matter(bridge_path, light_path, output_path)

            result = output_path.read_text(encoding="utf-8")
            self.assertIn("server cluster OnOff", result)
            self.assertIn("cluster LevelControl = 8", result)
            self.assertIn("server cluster LevelControl", result)
            self.assertEqual(result.count("server cluster LevelControl"), 1)
            self.assertLess(
                result.index("cluster LevelControl = 8"),
                result.index("endpoint 2"),
            )
            self.assertGreater(
                result.index("server cluster LevelControl"),
                result.index("endpoint 2"),
            )
            self.assertIn(
                "device type ma_dimmablelight = 257, version 3;",
                result,
            )

    def test_rejects_duplicate_level_control_definition(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp_path = Path(temp_dir)
            bridge_path = temp_path / "bridge.matter"
            light_path = temp_path / "light_bulb.matter"
            bridge_path.write_text(
                "cluster LevelControl = 8 {}\n", encoding="utf-8"
            )
            light_path.write_text(
                "cluster LevelControl = 8 {}\n"
                "server cluster LevelControl {}\n",
                encoding="utf-8",
            )

            with self.assertRaisesRegex(ValueError, "already defines"):
                generate_matter(
                    bridge_path, light_path, temp_path / "output.matter"
                )


if __name__ == "__main__":
    unittest.main()
