import argparse
import json
import os
import re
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


def output_addresses(data, device_id):
    outputs = data.get("outputAddress", {}).get(device_id)
    if isinstance(outputs, dict):
        values = outputs.values()
    elif isinstance(outputs, list):
        values = outputs
    elif outputs is not None:
        values = [outputs]
    else:
        address = data.get("deviceAddress", {}).get(device_id)
        values = [] if address is None else [address]

    addresses = []
    for value in values:
        try:
            address = int(value, 0) if isinstance(value, str) else int(value)
        except (TypeError, ValueError):
            continue
        if 0 <= address <= 0xFF:
            addresses.append(address)
    return addresses


def device_map(data):
    rooms = {
        room.get("roomId"): room.get("title", "Unassigned")
        for room in data.get("rooms", [])
    }
    mapped = {}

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
        for address in output_addresses(data, device_id):
            mapped.setdefault(address, (name, room, dimmable))

    return sorted(
        (address, name, room, dimmable)
        for address, (name, room, dimmable) in mapped.items()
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
    for address, name, room, dimmable in mappings:
        map_lines.append(
            f"\t{{ {address}, {c_string(name)}, {c_string(room)}, "
            f"{1 if dimmable else 0} }},"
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
