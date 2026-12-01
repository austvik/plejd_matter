import argparse
import copy
import json
import re
from pathlib import Path


def generate_zap(
    bridge_path,
    dimmable_light_path,
    tunable_white_light_path,
    thermostat_path,
    temperature_sensor_path,
    output_path,
    occupancy_path=None,
):
    bridge = json.loads(bridge_path.read_text(encoding="utf-8"))
    dimmable_light = json.loads(
        dimmable_light_path.read_text(encoding="utf-8")
    )
    tunable_white_light = json.loads(
        tunable_white_light_path.read_text(encoding="utf-8")
    )
    thermostat = json.loads(thermostat_path.read_text(encoding="utf-8"))
    temperature_sensor = json.loads(
        temperature_sensor_path.read_text(encoding="utf-8")
    )
    occupancy = (
        json.loads(occupancy_path.read_text(encoding="utf-8"))
        if occupancy_path is not None
        else None
    )
    endpoint_types = bridge.get("endpointTypes")
    if not isinstance(endpoint_types, list):
        raise ValueError("Matter bridge ZAP file has no endpointTypes list")
    if any(
        endpoint_type.get("deviceTypeName")
        in ("MA-dimmablelight", "MA-colortemperaturelight", "MA-thermostat")
        for endpoint_type in endpoint_types
    ):
        raise ValueError("Matter bridge ZAP already defines a Plejd endpoint type")

    placeholder = next(
        (
            endpoint
            for endpoint in bridge.get("endpoints", [])
            if endpoint.get("endpointId") == 2
        ),
        None,
    )
    if (
        placeholder is None
        or placeholder.get("endpointTypeName") != "MA-onofflight"
    ):
        raise ValueError(
            "Matter bridge ZAP has no On/Off light placeholder endpoint"
        )
    onoff_light_type = next(
        (
            endpoint_type
            for endpoint_type in endpoint_types
            if endpoint_type.get("deviceTypeName") == "MA-onofflight"
        ),
        None,
    )
    if onoff_light_type is None:
        raise ValueError("Matter bridge ZAP has no MA-onofflight type")
    onoff_server_cluster = next(
        (
            cluster
            for cluster in onoff_light_type.get("clusters", [])
            if cluster.get("name") == "On/Off"
            and cluster.get("side") == "server"
        ),
        None,
    )
    if onoff_server_cluster is None:
        raise ValueError("Matter bridge ZAP has no server On/Off cluster")

    onoff_light_index = endpoint_types.index(onoff_light_type)
    if any(
        endpoint is not placeholder
        and endpoint.get("endpointTypeName") == "MA-onofflight"
        for endpoint in bridge.get("endpoints", [])
    ):
        raise ValueError("Matter bridge ZAP has additional On/Off light endpoints")
    endpoint_types.pop(onoff_light_index)
    for endpoint in bridge.get("endpoints", []):
        if endpoint is not placeholder:
            endpoint_type_index = endpoint.get("endpointTypeIndex")
            if isinstance(endpoint_type_index, int) and endpoint_type_index > onoff_light_index:
                endpoint["endpointTypeIndex"] = endpoint_type_index - 1

    light_types = (
        (
            dimmable_light,
            "MA-dimmablelight",
            "Matter dimmable light ZAP has no MA-dimmablelight type",
        ),
        (
            tunable_white_light,
            "MA-colortemperaturelight",
            "Matter tunable white ZAP has no MA-colortemperaturelight type",
        ),
    )
    light_clusters = {}
    for light_model, type_name, error in light_types:
        light_type = next(
            (
                endpoint_type
                for endpoint_type in light_model.get("endpointTypes", [])
                if endpoint_type.get("deviceTypeName") == type_name
            ),
            None,
        )
        if light_type is None:
            raise ValueError(error)

        cluster_name = (
            "Level Control" if type_name == "MA-dimmablelight" else "Color Control"
        )
        cluster = next(
            (
                cluster
                for cluster in light_type.get("clusters", [])
                if cluster.get("name") == cluster_name
                and cluster.get("side") == "server"
                and cluster.get("enabled")
            ),
            None,
        )
        if cluster is None:
            raise ValueError(f"{type_name} has no enabled server {cluster_name} cluster")
        light_clusters[cluster_name] = cluster

        light_type = copy.deepcopy(light_type)
        light_type["id"] = max(
            endpoint_type["id"] for endpoint_type in endpoint_types
        ) + 1
        endpoint_types.append(light_type)

    thermostat_type = next(
        (
            endpoint_type
            for endpoint_type in thermostat.get("endpointTypes", [])
            if endpoint_type.get("deviceTypeName") == "MA-thermostat"
        ),
        None,
    )
    if thermostat_type is None:
        raise ValueError("Matter thermostat ZAP has no MA-thermostat type")
    thermostat_type = copy.deepcopy(thermostat_type)
    temperature_sensor_type = next(
        (
            endpoint_type
            for endpoint_type in temperature_sensor.get("endpointTypes", [])
            if endpoint_type.get("deviceTypeName") == "MA-tempsensor"
        ),
        None,
    )
    if temperature_sensor_type is None:
        raise ValueError("Matter temperature sensor ZAP has no sensor type")
    temperature_measurement = next(
        (
            cluster
            for cluster in temperature_sensor_type.get("clusters", [])
            if cluster.get("name") == "Temperature Measurement"
            and cluster.get("side") == "server"
        ),
        None,
    )
    if temperature_measurement is None:
        raise ValueError(
            "Matter temperature sensor ZAP has no server Temperature Measurement cluster"
        )
    thermostat_type["clusters"].append(copy.deepcopy(temperature_measurement))
    thermostat_type["clusters"].append(copy.deepcopy(onoff_server_cluster))
    if occupancy is not None:
        occupancy_type = next(
            (
                endpoint_type
                for endpoint_type in occupancy.get("endpointTypes", [])
                if endpoint_type.get("deviceTypeName") == "MA-occupancysensor"
            ),
            None,
        )
        if occupancy_type is None:
            raise ValueError("Matter occupancy ZAP has no MA-occupancysensor type")
        occupancy_cluster = next(
            (
                cluster
                for cluster in occupancy_type.get("clusters", [])
                if cluster.get("name") == "Occupancy Sensing"
                and cluster.get("side") == "server"
                and cluster.get("enabled")
            ),
            None,
        )
        if occupancy_cluster is None:
            raise ValueError(
                "Matter occupancy ZAP has no enabled server Occupancy Sensing cluster"
            )
        thermostat_type["clusters"].append(copy.deepcopy(occupancy_cluster))
    # ZAP generates command dispatch only for clusters on assigned endpoints.
    thermostat_type["clusters"].extend(
        copy.deepcopy(cluster) for cluster in light_clusters.values()
    )
    thermostat_type["id"] = max(
        endpoint_type["id"] for endpoint_type in endpoint_types
    ) + 1
    endpoint_types.append(thermostat_type)

    placeholder["endpointTypeName"] = "MA-thermostat"
    placeholder["endpointTypeIndex"] = len(endpoint_types) - 1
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


def generate_matter(
    bridge_path,
    dimmable_light_path,
    tunable_white_light_path,
    thermostat_path,
    temperature_sensor_path,
    output_path,
    occupancy_path=None,
):
    bridge = bridge_path.read_text(encoding="utf-8")
    dimmable_light = dimmable_light_path.read_text(encoding="utf-8")
    tunable_white_light = tunable_white_light_path.read_text(encoding="utf-8")
    thermostat = thermostat_path.read_text(encoding="utf-8")
    temperature_sensor = temperature_sensor_path.read_text(encoding="utf-8")
    occupancy = (
        occupancy_path.read_text(encoding="utf-8")
        if occupancy_path is not None
        else None
    )
    cluster_markers = (
        ("cluster LevelControl = 8", "server cluster LevelControl"),
        ("cluster ColorControl = 768", "server cluster ColorControl"),
        ("cluster Thermostat = 513", "server cluster Thermostat"),
        ("cluster OccupancySensing = 1030", "server cluster OccupancySensing"),
    )

    if any(
        marker in bridge
        for cluster_marker_pair in cluster_markers
        for marker in cluster_marker_pair
    ):
        raise ValueError("Matter bridge IDL already defines a Plejd cluster")

    cluster_definitions = [
        extract_idl_block(dimmable_light, cluster_markers[0][0]),
        extract_idl_block(tunable_white_light, cluster_markers[1][0]),
        extract_idl_block(thermostat, cluster_markers[2][0]),
    ]
    server_definitions = [
        extract_idl_block(dimmable_light, cluster_markers[0][1]),
        extract_idl_block(tunable_white_light, cluster_markers[1][1]),
        extract_idl_block(thermostat, cluster_markers[2][1]),
        extract_idl_block(
            temperature_sensor, "server cluster TemperatureMeasurement"
        ),
    ]
    if occupancy is not None:
        cluster_definitions.append(
            extract_idl_block(occupancy, cluster_markers[3][0])
        )
        server_definitions.append(
            extract_idl_block(occupancy, cluster_markers[3][1])
        )
    if "server cluster Switch" in bridge:
        switch_server = extract_idl_block(bridge, "server cluster Switch")
        bridge = bridge.replace(switch_server, "", 1)

    first_endpoint = re.search(r"(?m)^[ \t]*endpoint\s+\d+\s*\{", bridge)
    if first_endpoint is None:
        raise ValueError("Matter bridge IDL has no endpoint definitions")
    endpoint_block = extract_idl_block(bridge, "endpoint 2")
    if any(marker in endpoint_block for _, marker in cluster_markers):
        raise ValueError("Matter bridge endpoint 2 already defines a light cluster")

    declarations = bridge[: first_endpoint.start()].rstrip()
    endpoints = bridge[first_endpoint.start() :].rstrip()
    original_endpoint_block = extract_idl_block(endpoints, "endpoint 2")
    endpoint_block, replacements = re.subn(
        r"(?m)^([ \t]*)device type ma_onofflight = 256, version 3;$",
        r"\1device type ma_thermostat = 769, version 4;",
        original_endpoint_block,
        count=1,
    )
    if replacements != 1:
        raise ValueError("Matter bridge endpoint 2 is not an On/Off light")

    endpoint_body = endpoint_block[:-1].rstrip()
    indented_server_definitions = [
        "  " + server_definition.replace("\n", "\n  ")
        for server_definition in server_definitions
    ]
    updated_endpoint = endpoint_body + "\n\n" + "\n\n".join(
        indented_server_definitions
    ) + "\n}"
    endpoints = endpoints.replace(original_endpoint_block, updated_endpoint, 1)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(
        declarations
        + "\n\n"
        + "\n\n".join(cluster_definitions)
        + "\n\n"
        + endpoints
        + "\n",
        encoding="utf-8",
    )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--bridge-zap", type=Path, required=True)
    parser.add_argument("--dimmable-light-zap", type=Path, required=True)
    parser.add_argument("--tunable-white-light-zap", type=Path, required=True)
    parser.add_argument("--thermostat-zap", type=Path, required=True)
    parser.add_argument("--temperature-sensor-zap", type=Path, required=True)
    parser.add_argument("--occupancy-zap", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--bridge-matter", type=Path, required=True)
    parser.add_argument("--dimmable-light-matter", type=Path, required=True)
    parser.add_argument("--tunable-white-light-matter", type=Path, required=True)
    parser.add_argument("--thermostat-matter", type=Path, required=True)
    parser.add_argument("--temperature-sensor-matter", type=Path, required=True)
    parser.add_argument("--occupancy-matter", type=Path, required=True)
    parser.add_argument("--output-matter", type=Path, required=True)
    args = parser.parse_args()
    generate_zap(
        args.bridge_zap,
        args.dimmable_light_zap,
        args.tunable_white_light_zap,
        args.thermostat_zap,
        args.temperature_sensor_zap,
        args.output,
        args.occupancy_zap,
    )
    generate_matter(
        args.bridge_matter,
        args.dimmable_light_matter,
        args.tunable_white_light_matter,
        args.thermostat_matter,
        args.temperature_sensor_matter,
        args.output_matter,
        args.occupancy_matter,
    )


if __name__ == "__main__":
    main()
