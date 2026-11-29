import argparse
import copy
import json
import re
from pathlib import Path


def generate_zap(bridge_path, dimmable_light_path, output_path):
    bridge = json.loads(bridge_path.read_text(encoding="utf-8"))
    dimmable_light = json.loads(
        dimmable_light_path.read_text(encoding="utf-8")
    )
    endpoint_types = bridge.get("endpointTypes")
    if not isinstance(endpoint_types, list):
        raise ValueError("Matter bridge ZAP file has no endpointTypes list")
    if any(
        endpoint_type.get("deviceTypeName") == "MA-dimmablelight"
        for endpoint_type in endpoint_types
    ):
        raise ValueError("Matter bridge ZAP already defines MA-dimmablelight")

    dimmable_type = next(
        (
            endpoint_type
            for endpoint_type in dimmable_light.get("endpointTypes", [])
            if endpoint_type.get("deviceTypeName") == "MA-dimmablelight"
        ),
        None,
    )
    if dimmable_type is None:
        raise ValueError("Matter light bulb ZAP has no MA-dimmablelight type")

    dimmable_type = copy.deepcopy(dimmable_type)
    dimmable_type["id"] = max(
        endpoint_type["id"] for endpoint_type in endpoint_types
    ) + 1
    placeholder = next(
        (
            endpoint
            for endpoint in bridge.get("endpoints", [])
            if endpoint.get("endpointId") == 2
        ),
        None,
    )
    if placeholder is None or placeholder.get("endpointTypeName") != "MA-onofflight":
        raise ValueError("Matter bridge ZAP has no On/Off light placeholder endpoint")

    placeholder["endpointTypeName"] = "MA-dimmablelight"
    placeholder["endpointTypeIndex"] = len(endpoint_types)
    endpoint_types.append(dimmable_type)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(
        json.dumps(bridge, indent=2) + "\n", encoding="utf-8"
    )


def extract_idl_block(source, marker):
    start = source.find(marker)
    if start < 0:
        raise ValueError(f"Matter IDL is missing {marker!r}")

    opening_brace = source.find("{", start)
    if opening_brace < 0:
        raise ValueError(f"Matter IDL block {marker!r} has no opening brace")

    depth = 0
    for index in range(opening_brace, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[start : index + 1]

    raise ValueError(f"Matter IDL block {marker!r} is not closed")


def generate_matter(bridge_path, dimmable_light_path, output_path):
    bridge = bridge_path.read_text(encoding="utf-8")
    dimmable_light = dimmable_light_path.read_text(encoding="utf-8")
    markers = ("cluster LevelControl = 8", "server cluster LevelControl")

    if any(marker in bridge for marker in markers):
        raise ValueError("Matter bridge IDL already defines LevelControl")

    cluster_definition = extract_idl_block(dimmable_light, markers[0])
    server_definition = extract_idl_block(dimmable_light, markers[1])
    first_endpoint = re.search(r"(?m)^[ \t]*endpoint\s+\d+\s*\{", bridge)
    if first_endpoint is None:
        raise ValueError("Matter bridge IDL has no endpoint definitions")
    endpoint_block = extract_idl_block(bridge, "endpoint 2")
    if markers[1] in endpoint_block:
        raise ValueError("Matter bridge endpoint 2 already defines LevelControl")

    declarations = bridge[: first_endpoint.start()].rstrip()
    endpoints = bridge[first_endpoint.start() :].rstrip()
    original_endpoint_block = extract_idl_block(endpoints, "endpoint 2")
    endpoint_block, replacements = re.subn(
        r"(?m)^([ \t]*)device type ma_onofflight = 256, version 3;$",
        r"\1device type ma_dimmablelight = 257, version 3;",
        original_endpoint_block,
        count=1,
    )
    if replacements != 1:
        raise ValueError("Matter bridge endpoint 2 is not an On/Off light")

    endpoint_body = endpoint_block[:-1].rstrip()
    indented_server_definition = "  " + server_definition.replace(
        "\n", "\n  "
    )
    updated_endpoint = (
        endpoint_body + "\n\n" + indented_server_definition + "\n}"
    )
    endpoints = endpoints.replace(original_endpoint_block, updated_endpoint, 1)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(
        declarations
        + "\n\n"
        + cluster_definition
        + "\n\n"
        + endpoints
        + "\n",
        encoding="utf-8",
    )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--bridge-zap", type=Path, required=True)
    parser.add_argument("--dimmable-light-zap", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--bridge-matter", type=Path, required=True)
    parser.add_argument("--dimmable-light-matter", type=Path, required=True)
    parser.add_argument("--output-matter", type=Path, required=True)
    args = parser.parse_args()
    generate_zap(args.bridge_zap, args.dimmable_light_zap, args.output)
    generate_matter(
        args.bridge_matter, args.dimmable_light_matter, args.output_matter
    )


if __name__ == "__main__":
    main()
