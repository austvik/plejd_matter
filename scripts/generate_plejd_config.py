import argparse
import json
import os
import re
from decimal import Decimal, InvalidOperation, ROUND_HALF_UP
from pathlib import Path


CRYPTO_KEY_PATTERN = re.compile(r"(?:[0-9A-Fa-f]{2}-){15}[0-9A-Fa-f]{2}\Z")


def read_env_file(path):
    values = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("export "):
            line = line[7:].lstrip()
        if "=" not in line:
            continue
        name, value = line.split("=", 1)
        values[name.strip()] = value.strip().strip("\"'")
    return values


def c_string(value):
    encoded = value.encode("utf-8")
    if b"\0" in encoded:
        raise ValueError("Plejd strings cannot contain NUL bytes")
    return '"' + "".join(
        r"\"" if byte == 0x22 else
        r"\\" if byte == 0x5C else
        chr(byte) if 0x20 <= byte <= 0x7E else
        f"\\{byte:03o}"
        for byte in encoded
    ) + '"'


def parse_int(value):
    if isinstance(value, str):
        try:
            return int(value, 0)
        except ValueError:
            return int(value, 10)
    return int(value)


def output_mappings(data, device_id):
    outputs = data.get("outputAddress", {}).get(device_id)
    if isinstance(outputs, dict):
        entries = outputs.items()
    elif isinstance(outputs, list):
        entries = enumerate(outputs)
    elif outputs is not None:
        entries = [(0, outputs)]
    else:
        address = data.get("deviceAddress", {}).get(device_id)
        entries = [] if address is None else [(0, address)]

    mappings = []
    for output, value in entries:
        try:
            output = parse_int(output)
            address = parse_int(value)
        except (TypeError, ValueError):
            continue
        if 0 <= output <= 0xFF and 0 <= address <= 0xFF:
            mappings.append((output, address))
    return mappings


def output_endpoint_ids(data):
    addresses = set()
    for device in data.get("devices", []):
        if not isinstance(device, dict):
            continue
        device_id = device.get("deviceId")
        if device_id:
            addresses.update(
                address for _, address in output_mappings(data, device_id)
            )
    return {
        address: 3 + index
        for index, address in enumerate(sorted(addresses))
    }


def color_temperature_range(settings):
    color_temperature = settings.get("colorTemperature")
    if not isinstance(color_temperature, dict):
        return None

    try:
        min_kelvin = parse_int(color_temperature["minTemperature"])
        max_kelvin = parse_int(color_temperature["maxTemperature"])
    except (KeyError, TypeError, ValueError) as error:
        raise ValueError("Invalid Plejd color temperature range") from error

    if min_kelvin <= 0 or max_kelvin < min_kelvin:
        raise ValueError("Invalid Plejd color temperature range")

    min_mireds = round(1_000_000 / max_kelvin)
    max_mireds = round(1_000_000 / min_kelvin)
    if min_mireds == 0 or min_mireds >= max_mireds:
        raise ValueError("Plejd color temperature range is too narrow")
    return min_mireds, max_mireds


def thermostat_temperature_range(settings):
    climate_settings = settings.get("climateSettings")
    limits = (
        climate_settings.get("temperatureLimits")
        if isinstance(climate_settings, dict)
        else None
    )
    if not isinstance(limits, dict):
        return 700, 3000

    try:
        minimum = int(
            (Decimal(str(limits["minUserInputTemperature"])) * 100).quantize(
                Decimal("1"), rounding=ROUND_HALF_UP
            )
        )
        maximum = int(
            (Decimal(str(limits["maxUserInputTemperature"])) * 100).quantize(
                Decimal("1"), rounding=ROUND_HALF_UP
            )
        )
    except (KeyError, InvalidOperation, TypeError, ValueError, OverflowError) as error:
        raise ValueError("Invalid Plejd thermostat temperature limits") from error

    if minimum < -32767 or maximum > 32767 or minimum >= maximum:
        raise ValueError("Invalid Plejd thermostat temperature limits")
    return minimum, maximum


def device_map(data):
    rooms = {
        room.get("roomId"): room.get("title", "Unassigned")
        for room in data.get("rooms", [])
    }
    mapped = {}
    endpoint_ids = output_endpoint_ids(data)
    settings_by_output = {}
    for setting in data.get("outputSettings", []):
        if not isinstance(setting, dict) or not setting.get("deviceId"):
            continue
        try:
            output = parse_int(setting.get("output", 0))
        except (TypeError, ValueError):
            continue
        settings_by_output[(setting["deviceId"], output)] = setting

    for device in data.get("devices", []):
        device_id = device.get("deviceId")
        name = device.get("title")
        if not device_id or not name:
            continue

        traits = device.get("traits", 0)
        if isinstance(traits, str):
            try:
                traits = int(traits, 0)
            except ValueError as error:
                raise ValueError(f"Invalid Plejd device traits for {device_id}") from error
        if not isinstance(traits, int):
            raise ValueError(f"Invalid Plejd device traits for {device_id}")

        room = rooms.get(device.get("roomId"), "Unassigned")
        dimmable = bool(traits & 0x02)
        for output, address in output_mappings(data, device_id):
            setting = settings_by_output.get((device_id, output))
            temperature_range = None
            if traits & 0x04 and dimmable:
                if setting is not None:
                    temperature_range = color_temperature_range(setting)
            tunable_white = temperature_range is not None
            min_mireds, max_mireds = temperature_range or (0, 0)
            thermostat = bool(traits & 0x20) and not bool(traits & 0x80)
            min_heat_setpoint, max_heat_setpoint = (
                thermostat_temperature_range(setting or {})
                if thermostat
                else (0, 0)
            )
            mapped.setdefault(
                address,
                (
                    name,
                    room,
                    dimmable,
                    tunable_white,
                    min_mireds,
                    max_mireds,
                    thermostat,
                    min_heat_setpoint,
                    max_heat_setpoint,
                    endpoint_ids[address],
                ),
            )

    return sorted(
        (address, *entry)
        for address, entry in mapped.items()
    )


def scene_map(data, endpoint_base=3):
    scenes = data.get("scenes", [])
    scene_indices = data.get("sceneIndex", {})
    if not isinstance(scenes, list) or not isinstance(scene_indices, dict):
        raise ValueError("Plejd diagnostics contain invalid scene mappings")

    mapped = []
    seen_ids = set()
    seen_indices = set()
    for scene in scenes:
        if not isinstance(scene, dict) or scene.get("hiddenFromSceneList", False):
            continue

        scene_id = scene.get("sceneId")
        if not isinstance(scene_id, str) or not scene_id:
            raise ValueError("Plejd diagnostics contain a scene without an ID")
        if scene_id not in scene_indices:
            raise ValueError("Plejd diagnostics contain a scene without an index")
        try:
            index = parse_int(scene_indices[scene_id])
        except (TypeError, ValueError) as error:
            raise ValueError("Plejd diagnostics contain an invalid scene index") from error
        if not 0 <= index <= 0xFF:
            raise ValueError("Plejd scene index is out of range")
        if scene_id in seen_ids or index in seen_indices:
            raise ValueError("Plejd diagnostics contain duplicate scene mappings")

        name = scene.get("title") or "Unnamed Plejd scene"
        mapped.append((index, scene_id, name))
        seen_ids.add(scene_id)
        seen_indices.add(index)

    return [
        (index, scene_id, name, endpoint_base + position)
        for position, (index, scene_id, name) in enumerate(sorted(mapped))
    ]


def scene_button_map(data):
    input_settings = data.get("inputSettings", [])
    input_addresses = data.get("inputAddress", {})
    if not isinstance(input_settings, list) or not isinstance(input_addresses, dict):
        raise ValueError("Plejd diagnostics contain invalid input mappings")

    scene_indices = {
        scene_id: index
        for index, scene_id, _, _ in scene_map(data, endpoint_base=0)
    }
    mapped = {}
    for setting in input_settings:
        if not isinstance(setting, dict):
            continue

        scene_id = setting.get("doubleClick")
        if not isinstance(scene_id, str) or scene_id not in scene_indices:
            continue

        device_id = setting.get("deviceId")
        try:
            button = parse_int(setting.get("input"))
            address_map = input_addresses[device_id]
            if not isinstance(address_map, dict):
                raise TypeError("input address mapping must be an object")
            address = parse_int(address_map[str(button)])
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError(
                "Plejd diagnostics contain an invalid scene-button mapping"
            ) from error

        if not 0 <= button <= 0xFF or not 0 <= address <= 0xFF:
            raise ValueError("Plejd scene-button address or button is out of range")

        key = (address, button)
        scene_index = scene_indices[scene_id]
        if key in mapped and mapped[key] != scene_index:
            raise ValueError("Plejd button maps to multiple scenes")
        mapped[key] = scene_index

    return [
        (address, button, scene_index)
        for (address, button), scene_index in sorted(mapped.items())
    ]

def motion_map(data, endpoint_base=3):
    sensors = data.get("motionSensors", [])
    input_addresses = data.get("inputAddress", {})
    devices = {
        device.get("deviceId"): device
        for device in data.get("devices", [])
        if isinstance(device, dict) and device.get("deviceId")
    }
    rooms = {
        room.get("roomId"): room.get("title", "Unassigned")
        for room in data.get("rooms", [])
    }
    if not isinstance(sensors, list) or not isinstance(input_addresses, dict):
        raise ValueError("Plejd diagnostics contain invalid motion mappings")

    mapped = []
    seen_addresses = set()
    for sensor in sensors:
        if not isinstance(sensor, dict) or not sensor.get("active", False):
            continue
        device_id = sensor.get("deviceId")
        device = devices.get(device_id)
        if device is None:
            raise ValueError("Plejd motion sensor is missing device metadata")
        try:
            input_number = parse_int(sensor.get("input"))
            address_map = input_addresses[device_id]
            if not isinstance(address_map, dict):
                raise TypeError("input address mapping must be an object")
            address = parse_int(address_map[str(input_number)])
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError(
                "Plejd diagnostics contain an invalid motion input mapping"
            ) from error
        if address == 0 or not 0 <= address <= 0xFF or not 0 <= input_number <= 0xFF:
            raise ValueError("Plejd motion sensor address or input is out of range")
        if address in seen_addresses:
            raise ValueError("Plejd motion sensor addresses must be unique")
        seen_addresses.add(address)
        room = rooms.get(device.get("roomId"), "Unassigned")
        name = device.get("title") or room
        name = f"{name} motion"
        infer_from_output = address in {
            output_address for _, output_address in output_mappings(data, device_id)
        }
        mapped.append(
            (address, input_number, name, room, infer_from_output)
        )

    return [
        (*entry, endpoint_base + position)
        for position, entry in enumerate(sorted(mapped))
    ]


def generate_config(env_path, diagnostics_path, config_header, config_source,
                    device_map_header):
    env_values = read_env_file(env_path)
    crypto_key = env_values.get("PLEJD_CRYPTO_KEY", "")
    if not CRYPTO_KEY_PATTERN.fullmatch(crypto_key):
        raise ValueError("PLEJD_CRYPTO_KEY must contain 16 hyphen-separated hex bytes")

    diagnostics = json.loads(diagnostics_path.read_text(encoding="utf-8"))
    data = diagnostics.get("data")
    if not isinstance(data, dict):
        raise ValueError("Plejd diagnostics must contain a data object")

    mappings = device_map(data)
    scenes = scene_map(data, 3 + len(output_endpoint_ids(data)))
    motions = motion_map(data, 3 + len(output_endpoint_ids(data)) + len(scenes))
    scene_buttons = scene_button_map(data)
    if not mappings:
        raise ValueError("Plejd diagnostics contain no output address mappings")

    key_bytes = bytes.fromhex(crypto_key.replace("-", ""))
    header_lines = [
        "#pragma once",
        "",
        "#include <array>",
        "#include <stdint.h>",
        "",
        "namespace PlejdBridge::Config {",
        "",
        "extern const std::array<uint8_t, 16> kCryptoKey;",
        "",
        "} // namespace PlejdBridge::Config",
        "",
    ]
    source_lines = [
        '#include "plejd_config.h"',
        "",
        "namespace PlejdBridge::Config {",
        "",
        "const std::array<uint8_t, 16> kCryptoKey = {",
        "\t" + ", ".join(f"0x{byte:02x}" for byte in key_bytes),
        "};",
        "",
        "} // namespace PlejdBridge::Config",
        "",
    ]
    map_lines = [
        "#pragma once",
        "",
        "#include <array>",
        '#include "device_map.h"',
        "",
        "namespace PlejdBridge::DeviceMap::Generated {",
        "",
        f"inline constexpr std::array<Device, {len(mappings)}> kDevices = {{{{",
    ]
    for (
        address,
        name,
        room,
        dimmable,
        tunable_white,
        min_mireds,
        max_mireds,
        thermostat,
        min_heat_setpoint,
        max_heat_setpoint,
        endpoint_id,
    ) in mappings:
        map_lines.append(
            f"\t{{ {address}, {c_string(name)}, {c_string(room)}, "
            f"{1 if dimmable else 0}, {1 if tunable_white else 0}, "
            f"{min_mireds}, {max_mireds}, {1 if thermostat else 0}, "
            f"{min_heat_setpoint}, {max_heat_setpoint}, {endpoint_id} }},"
        )
    map_lines.extend(["}};", ""])
    map_lines.extend([
        f"inline constexpr std::array<Motion, {len(motions)}> kMotions = {{{{",
    ])
    map_lines.extend(
        f"\t{{ {address}, {input_number}, {c_string(name)}, "
        f"{c_string(room)}, {1 if infer_from_output else 0}, {endpoint_id} }},"
        for address, input_number, name, room, infer_from_output, endpoint_id in motions
    )
    map_lines.extend(["}};", ""])
    map_lines.extend([
        f"inline constexpr std::array<Scene, {len(scenes)}> kScenes = {{{{",
    ])
    map_lines.extend(
        f"\t{{ {index}, {c_string(scene_id)}, {c_string(name)}, {endpoint_id} }},"
        for index, scene_id, name, endpoint_id in scenes
    )
    map_lines.extend(["}};", ""])
    map_lines.extend([
        f"inline constexpr std::array<SceneButton, {len(scene_buttons)}> kSceneButtons = {{{{",
    ])
    map_lines.extend(
        f"\t{{ {address}, {button}, {scene_index} }},"
        for address, button, scene_index in scene_buttons
    )
    map_lines.extend(["}};", "", "} // namespace PlejdBridge::DeviceMap::Generated", ""])

    for output_path, lines in (
        (config_header, header_lines),
        (config_source, source_lines),
        (device_map_header, map_lines),
    ):
        output_path.parent.mkdir(parents=True, exist_ok=True)
        output_path.write_text("\n".join(lines), encoding="utf-8")
        os.chmod(output_path, 0o600)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--env-file", type=Path, required=True)
    parser.add_argument("--diagnostics", type=Path, required=True)
    parser.add_argument("--config-header", type=Path, required=True)
    parser.add_argument("--config-source", type=Path, required=True)
    parser.add_argument("--device-map", type=Path, required=True)
    args = parser.parse_args()

    try:
        generate_config(
            args.env_file,
            args.diagnostics,
            args.config_header,
            args.config_source,
            args.device_map,
        )
    except (OSError, json.JSONDecodeError, ValueError) as error:
        raise SystemExit(str(error)) from error


if __name__ == "__main__":
    main()
