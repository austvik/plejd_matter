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
    return json.dumps(value, ensure_ascii=True)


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
        if not device_id:
            continue

        traits = device.get("traits", 0)
        if isinstance(traits, str):
            try:
                traits = int(traits, 0)
            except ValueError as error:
                raise ValueError(f"Invalid Plejd device traits for {device_id}") from error
        if not isinstance(traits, int):
            raise ValueError(f"Invalid Plejd device traits for {device_id}")

        name = device.get("title") or "Unnamed Plejd device"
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
                ),
            )

    return sorted(
        (address, *entry)
        for address, entry in mapped.items()
    )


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
    if not mappings:
        raise ValueError("Plejd diagnostics contain no output address mappings")

    key_bytes = bytes.fromhex(crypto_key.replace("-", ""))
    header_lines = [
        "#pragma once",
        "",
        "#include <stdint.h>",
        "",
        "extern const uint8_t plejd_crypto_key[16];",
        "",
    ]
    source_lines = [
        '#include "plejd_config.h"',
        "",
        "const uint8_t plejd_crypto_key[16] = {",
        "\t" + ", ".join(f"0x{byte:02x}" for byte in key_bytes),
        "};",
        "",
    ]
    map_lines = [
        "#pragma once",
        "",
        f"#define PLEJD_DEVICE_MAP_COUNT {len(mappings)}",
        "static const struct plejd_device_map_entry plejd_device_map[] = {",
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
    ) in mappings:
        map_lines.append(
            f"\t{{ {address}, {c_string(name)}, {c_string(room)}, "
            f"{1 if dimmable else 0}, {1 if tunable_white else 0}, "
            f"{min_mireds}, {max_mireds}, {1 if thermostat else 0}, "
            f"{min_heat_setpoint}, {max_heat_setpoint} }},"
        )
    map_lines.extend(["};", ""])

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
