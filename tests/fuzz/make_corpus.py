"""Generate synthetic seed inputs for the Plejd parser fuzzer."""

import argparse
from pathlib import Path


SEEDS = {
    "lastdata-light": bytes.fromhex("00 0b 01 00 00 c8 01 00 80"),
    "lastdata-white": bytes.fromhex("00 1d 01 00 04 20 11 0b b8"),
    "lastdata-scene": bytes.fromhex("00 00 01 00 00 21 03"),
    "lastdata-button": bytes.fromhex("00 00 01 00 00 16 1f 02 01"),
    "lastdata-motion": bytes.fromhex("00 2e 01 00 04 20 03 03"),
    "lastdata-thermostat": bytes.fromhex("00 24 01 00 00 c8 01 23 45 80"),
    "lightlevel": bytes.fromhex("01 0b 01 00 00 00 fe ff 00 00 00"),
    "thermostat": bytes.fromhex("02 01 23 45 80"),
    "auth-challenge": bytes.fromhex(
        "03 00 10 00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f"
    ),
    "decrypt-lastdata": bytes.fromhex("04 00 0b 01 00 00 c8 01 00 80"),
    "network-light-level": bytes.fromhex("05 08 00 00 00 00 80"),
    "sequence": bytes.fromhex(
        "03 00 08 0b 01 00 00 c8 01 00 ff "
        "01 0a 0b 01 00 00 00 fe ff 00 00 00"
    ),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    directory = parser.parse_args().directory
    directory.mkdir(parents=True, exist_ok=True)
    for name, data in SEEDS.items():
        (directory / name).write_bytes(data)


if __name__ == "__main__":
    main()
