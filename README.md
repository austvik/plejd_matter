# Plejd Matter Gateway

A gateway that reads device state from a Plejd Bluetooth Mesh and exposes it to
Matter. The initial focus is a read-only bridge for lights; thermostats and
write support are planned for later phases.

## Target hardware

- Nordic nRF54LM20-DK
- nRF7002-EBII
- Nordic Connect SDK (NCS) v3.4.2

## Development plan

1. Set up and verify the NCS development project for the target hardware.
2. Discover Plejd devices over BLE and read light state using pyplejd's
   BLE-protocol reference (without its cloud code).
3. Expose mapped lights and their on/off state through a read-only Matter bridge.
4. Add thermostat support and Matter-to-Plejd write control.

The firmware scans for BLE advertisers named `P mesh`, trying another device
if a connection attempt fails. It authenticates with `PLEJD_CRYPTO_KEY`,
subscribes to light-level and LastData notifications, and requests light states
every five seconds. It decrypts LastData state and button events, maps output
addresses to device and room names from Home Assistant diagnostics, and logs
state changes plus button press/release events. Two presses within 500 ms are
marked as a double-click heuristic. Matter now creates a bridged On/Off light
endpoint for every mapped output, reports state changes and Plejd connection
reachability, and supports Wi-Fi commissioning through the nRF7002. The Matter
endpoints are read-only: the firmware does not send light control commands.
Matter commissioning and live state reporting have been verified on hardware
with `chip-tool` and Apple Home. Apple Home discovered 34 bridged accessories,
and a physical Plejd switch update was reflected in the app. Thermostats, write
support, and mapping button sources to configured actions remain future work.
Unrelated BLE advertisers are ignored.

## Firmware modules

`discovery.c` scans for Plejd advertisers and discovers GATT characteristics.
`auth.c` handles the challenge-response handshake, while `plejd.c` contains
Plejd UUIDs and LastData cryptography. `device_map.c` exposes the generated
device and room mapping. `monitor.c` handles polling, subscriptions, and state
events; `plejd_matter.cpp` initializes Matter and adds dynamic bridged endpoints.
`main.c` initializes the crypto module and starts the Matter event loop. The
build generates the crypto key and device map as separate files from local
configuration.

## Home Assistant diagnostics

To download Plejd configuration details such as room and device IDs, open
**Settings > Devices & services > Plejd > Hub > Download diagnostics** in Home
Assistant. The resulting `config_entry-plejd.json` is ignored by Git because
diagnostics may contain secrets and private identifiers.

To include the otherwise-redacted keys, use Home Assistant's File Editor to
open `custom_components/plejd/diagnostics.py`. Under `REDACT_KEYS`, change
`plejdMeshId`, `meshKey`, and `cryptoKey` from `True` to `False`, then restart
Home Assistant and download the diagnostics from the Plejd Hub as above.
Restore those entries to `True` and restart Home Assistant again.
Keep the resulting file local; never commit or share it without removing
secrets and private identifiers.

## Build setup

The SDK submodule is pinned to NCS v3.4.2, which supports the nRF54LM20 DK with
the nRF7002-EB II. The build reads `PLEJD_CRYPTO_KEY` from the ignored
`.env.local` file and device/room mappings from the ignored
`config_entry-plejd.json`. The key is embedded in the firmware image; do not
share build artifacts containing it. `PLEJD_CRYPTO_KEY` must be 16
hyphen-separated hex bytes. The mesh key and mesh ID are not currently used by
the BLE authentication path. Matter factory data currently uses the NCS
development credentials and must be replaced before production deployment.
The Wi-Fi interface uses `plejd-matter-bridge` as its DHCP hostname; Matter
DNS-SD continues to use its MAC-derived hostname, so some routers may still
display the MAC address.

```sh
git submodule update --init nrf
west init -l nrf  # once per checkout
west update
nrfutil install toolchain-manager
nrfutil toolchain-manager install --ncs-version v3.4.2
python3 -m pip install --target build/zephyr-python-packages \
  -r modules/lib/matter/scripts/setup/requirements.nrfconnect.txt \
  modules/lib/matter/scripts/py_matter_idl
PYTHONPATH="$PWD/build/zephyr-python-packages" \
nrfutil toolchain-manager launch --ncs-version v3.4.2 -- \
  west build -b nrf54lm20dk/nrf54lm20a/cpuapp --shield nrf7002eb2 . -- \
  -DPython3_EXECUTABLE=/usr/bin/python3 -DPYTHON_EXECUTABLE=/usr/bin/python3
```

## Testing with chip-tool

`chip-tool` is a Matter controller command-line utility. Run it on a Linux host
with a Bluetooth adapter; the host and gateway must be able to join the same
Wi-Fi network. Install or build `chip-tool` separately and check the syntax for
your version with `chip-tool pairing ble-wifi --help`.

At startup, check the UART log for `SetupQRCode` or `Manual pairing code`. If
the log provides a QR payload, decode it with
`chip-tool payload parse-setup-payload '<payload>'` to find the setup PIN and
long discriminator. These values belong to that device's current firmware
onboarding data; do not assume they are the same across devices or builds.

**Safety note:** Plejd lights have been observed toggling during earlier
commissioning experiments. Initial commissioning and Apple Home multi-admin
setup have since succeeded, with live state reporting verified. The cause of
the earlier toggling is unknown; avoid factory-resetting or repeating
commissioning unnecessarily.

When it is safe to commission, use the gateway's current Matter setup PIN and
discriminator from its onboarding payload. Replace the example values below
with the gateway's actual values and your Wi-Fi credentials:

```sh
chip-tool pairing ble-wifi 1234 "YOUR_WIFI_SSID" "YOUR_WIFI_PASSWORD" \
  YOUR_SETUP_PIN YOUR_DISCRIMINATOR
```

When adding this development device to Apple Home, it may be marked
**Uncertified** because the firmware uses Nordic's development Matter
credentials. For this trusted test DK, choose **Add Anyway** to continue. This
does not make the device certified; do not use these credentials for production.

`1234` is the Matter node ID assigned to the gateway during commissioning;
choose a different unused ID if needed. After commissioning, you do not need
to pair again for reads. Continue using the same target node ID (`1234`). Read
the gateway's vendor name to verify connectivity, then inspect the aggregator
endpoint's parts list (`1`) to find bridged endpoints:

```sh
chip-tool basicinformation read vendor-name 1234 0
chip-tool descriptor read parts-list 1234 1
chip-tool onoff read on-off 1234 ENDPOINT_ID
```

In the current build, bridged light endpoints start at ID `3`; the successful
test `chip-tool onoff read on-off 1234 3` returned `OnOff: TRUE`. Endpoint IDs
can change if the mapped devices or endpoint configuration changes, so use the
parts list rather than assuming an ID. These are read commands. The bridged
lights are read-only; do not use `chip-tool onoff on` or `chip-tool onoff off`
to control Plejd outputs.

### Apple Home multi-admin test

To add an already-commissioned gateway to Apple Home without removing its
`chip-tool` fabric, open a basic commissioning window from `chip-tool`:

```sh
chip-tool pairing open-commissioning-window 1234 0 300 1000 3840
```

The window remains open for five minutes and uses the original setup QR code.
Scan it in Apple Home while the window is open. The development firmware may be
marked **Uncertified** because it uses Nordic development Matter credentials;
for a trusted test DK, choose **Add Anyway**. Apple Home discovered 34
accessories in the verified test, and changing a physical Plejd switch updated
the corresponding state in Apple Home. Matter write control is not implemented.

## References

- [NCS Bluetooth Mesh light-dimmer sample](https://github.com/nrfconnect/sdk-nrf/tree/main/samples/bluetooth/mesh/light_dimmer)
- [pyplejd](https://github.com/thomasloven/)
- [NCS Matter bridge sample](https://github.com/nrfconnect/ncs-matter/blob/main/samples/bridge/README.rst)
