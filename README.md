# Plejd Matter Gateway

A gateway that reads and controls Plejd Bluetooth Mesh lights, supported
non-PWM thermostats, and configured motion sensors through Matter. Mapped
lights support On/Off; outputs
marked dimmable by Plejd also expose brightness control. Tunable-white outputs
expose Matter color-temperature control when their Plejd diagnostics include
the `TEMP` trait and range.

## Apple Home

The bridge exposes light dimming, color temperature, scenes, thermostats, and
motion occupancy in Apple Home:

<img src="images/AppleHomeDimmer.PNG" alt="Apple Home light brightness control" width="160">
<img src="images/AppleHomeColorTemp.PNG" alt="Apple Home light color temperature control" width="160">
<img src="images/AppleHomeScene.PNG" alt="Apple Home scene accessory" width="160">
<img src="images/AppleHomeTermostat.PNG" alt="Apple Home thermostat control" width="160">
<img src="images/AppleHomeDeviceInfo.PNG" alt="Apple Home bridged device information" width="160">
<img src="images/AppleHomeOccupancy.PNG" alt="Apple Home occupancy sensors" width="160">

To find the motion sensors in Apple Home, tap the three-dot menu, select
**Default Room**, and open **Occupancy**. They also appear as automation
triggers.

## Target hardware

- Nordic nRF54LM20-DK
- nRF7002-EBII
- Nordic Connect SDK (NCS) v3.4.2

## Development plan

1. Set up and verify the NCS development project for the target hardware.
2. Discover Plejd devices over BLE and read light state using pyplejd's
   BLE-protocol reference (without its cloud code).
3. Expose mapped light state and Plejd connection reachability through Matter.
4. Implement and hardware-verify Matter On/Off, brightness, and tunable-white
   color-temperature control for mapped light outputs.
5. [x] Expose supported Plejd thermostats through Matter and verify their state
   and controls on hardware.

The firmware scans for BLE advertisers named `P mesh`, trying another device
if a connection attempt fails. It authenticates with `PLEJD_CRYPTO_KEY`,
subscribes to light-level and LastData notifications, and requests light states
every five seconds. It decrypts LastData state and button events, maps output
addresses to device and room names from Home Assistant diagnostics, and logs
state changes plus button press/release events. Device records without a title
are ignored when generating the output map while their address slots remain
reserved, preserving the Matter endpoint IDs of titled devices and scenes.
Two presses within 500 ms are
marked as a double-click heuristic. Matter creates a bridged light endpoint for
each mapped light and a thermostat endpoint for each supported non-PWM climate
output. Plejd scenes are bridged as On/Off Light devices (Matter device type
`0x0100`), so Apple Home presents them as lights rather than power outlets. The
On command activates the mapped Plejd scene, and incoming Plejd LastData scene
events and configured button double-clicks briefly update the endpoint state.
Matter On commands for Nede and NedeAv are hardware-verified. The bridge
reports state changes and Plejd connection reachability, and supports Wi-Fi
commissioning through the nRF7002.
Outputs with Plejd's `DIM` trait expose Matter Level Control. Outputs
with both Plejd's `DIM` and
`TEMP` traits and color-temperature settings also expose Matter Color Control;
other outputs remain On/Off-only. Every light exposes the required Matter
Groups cluster without persisting memberships: `NameSupport` and `FeatureMap`
are zero; membership reports capacity zero and an empty list; `AddGroup` returns
`ResourceExhausted`; `ViewGroup` and `RemoveGroup` return `NotFound`; and
`RemoveAllGroups` succeeds. `AddGroupIfIdentifying` returns
`ResourceExhausted` only while identifying.
Thermostats expose Matter Thermostat and Temperature Measurement clusters,
using Plejd's packed state for local temperature, heating setpoint, operating
mode, and heating state. Setpoint and Off/Heat writes are sent through Plejd's
thermostat commands. Their Groups cluster uses the same zero-membership
behavior as lights. PWM-regulated climate outputs are not yet supported.
Bridged endpoints report Plejd Matter Bridge as the vendor, a type-specific product name,
and the stable bridge ID as the serial number; diagnostics do not include the
physical product model or serial number.
Light commissioning, state reporting, and controls have been verified on
hardware with `chip-tool` and Apple Home. Thermostat endpoints appear in Apple
Home, and setpoint changes are reflected on the wall thermostat. Apple Home
previously discovered
34 bridged light accessories,
and a physical Plejd switch update was reflected in the app. On/Off works in
both directions. After initializing dynamic
Level Control server state, Apple Home slider requests now reach Plejd with
their brightness values preserved, and dimming works on hardware. Tunable-white
control converts Matter mireds to the Kelvin expected by Plejd's white-balance
command. Apple Home hardware testing confirms color-temperature changes now
work without turning the light off. On connection, the bridge requests the
initial tunable-white temperature from each `TEMP` output. The startup query was
tested with the tunable-white light at Plejd address 29. The disabled bridge
placeholder uses Matter light types so the generated command dispatcher
includes Level Control and Color Control;
Apple Home's `MoveToLevelWithOnOff` command was previously rejected as an unknown Level
Control cluster. The generated ZAP model includes light and thermostat types
so their dynamic clusters are dispatched. Dynamic endpoint Descriptor lists
are bounded by the generated Matter attribute buffer size to prevent endpoint
registration failures.
Unrelated BLE advertisers are ignored.

## Unsupported device types and protocol features

The following pyplejd capabilities are not exposed by this bridge:

- **Covers and blinds:** Plejd window-control position, direction, stop, and
  tilt mini-packages are not implemented. This installation currently reports
  no coverable devices.
- **PWM-regulated thermostats:** only non-PWM temperature regulation is
  supported. PWM duty commands and limits are deliberately not generated for
  the current installation, which has no PWM thermostats.
- **Ambient light as a sensor:** pyplejd can receive a bright/dark threshold
  from a motion-sensor event, but no numeric lux value is reliably available
  through the implemented path.
- **Contact sensors:** the current pyplejd model has no Plejd door/window
  contact-sensor device class, and none are present in the current
  diagnostics.

The current installation contains one active WMS-01 and one active CCL-01
motion input. WMS-01 emits motion-source LastData mini-packages, while CCL-01
uses the state of its attached output to indicate activity. Both are exposed as
Matter Occupancy Sensing endpoints. Occupancy clears when an attached CCL-01
output turns off, or after 75 seconds without a new motion event. The
bright/dark threshold and raw battery value are not exposed because their
values cannot be mapped reliably to Matter illuminance or battery percentage.
These events are received through the connected powered mesh node, so the
motion devices do not need to be BLE connection targets or have Plejd power
adapters.

GWY-01 is not a distinct Plejd protocol device in pyplejd. “Gateway” there
means whichever powered mesh node the BLE client selected as its connection
point. The Matter bridge therefore does not expose a GWY-01 endpoint or obtain
special telemetry from it.

The bridge polls Plejd light level every five seconds and disconnects when a
queued poll fails, so this already acts as a stronger connectivity heartbeat
than pyplejd's three-minute ping. A dedicated ping can verify challenge/ping
characteristic responsiveness, but is redundant for normal liveness while the
state poll succeeds and would add BLE traffic. Plejd time synchronization is
not implemented.

## Firmware modules

`plejd/discovery.cpp` scans for Plejd advertisers and discovers GATT characteristics.
`plejd/auth.cpp` handles the challenge-response handshake, while `plejd/crypto.cpp` contains
LastData cryptography and `plejd/uuids.h` the Plejd UUIDs. `device_map.cpp` exposes the generated
device and room mapping. `scripts/generate_plejd_config.py` generates the C++
configuration source and device-map header from local Plejd data.
`plejd/plejd_state.cpp` decodes light-level and LastData
notifications, tracks per-device state and forwards changes to Matter.
`plejd/monitor.cpp` handles polling, subscriptions, and queued encrypted light and
thermostat controls;
`plejd/plejd_thermostat.cpp` decodes thermostat state;
`matter/plejd_matter.cpp` initializes Matter and adds dynamic bridged endpoints;
`matter/plejd_matter_startup.h` coordinates bridge, monitor and discovery startup;
Mapped devices and scenes validate their own configuration. Thermostat setpoint calculations live in
`matter/plejd_thermostat_setpoint.h`. The Matter
device classes live under `matter/` in `plejd_light_device.h`, `plejd_scene_device.h` and
`plejd_thermostat_device.h`, and their endpoint definitions in
`plejd_matter_endpoints.h/.cpp`. Their providers live in
`plejd_light_provider.h`, `plejd_scene_provider.h` and
`plejd_thermostat_provider.h`. `plejd_matter_updates.h` schedules and routes
state updates to those providers. Groups and thermostat commands are handled
in `plejd_groups_handler.h` and `plejd_thermostat_handler.h`.
`watchdog.cpp` runs a hardware-backed task watchdog (30 s timeout) that resets
the SoC if the system work queue or the Matter thread stops responding.
`main.cpp` initializes the crypto module and starts the Matter event loop. The
build generates the crypto key and device map as separate files from local
configuration.

## Backlog

- Add persistent Matter Groups support, including group creation and storage.
- Add more firmware unit tests: endpoint creation and Matter server integration
  in `matter/plejd_matter.cpp` need the Matter stack and are not unit tested.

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

## Local environment settings

The ignored `.env.local` file can contain these settings:

| Setting | Use |
| --- | --- |
| `PLEJD_CRYPTO_KEY` | Required by the firmware build for Plejd authentication: 16 hyphen-separated hexadecimal bytes. |
| `PLEJD_MESH_KEY` | Not used by the current firmware build. |
| `PLEJD_MESH_ID` | Not used by the current firmware build. |
| `WIFI_SSID` | Not used by the current firmware build; Wi-Fi is configured during Matter commissioning. |
| `WIFI_PASSWORD` | Not used by the current firmware build; Wi-Fi is configured during Matter commissioning. |

Keep this file private. The crypto key is embedded in the firmware image, so
do not share build artifacts containing it.

## Build setup

The SDK submodule is pinned to NCS v3.4.2, which supports the nRF54LM20 DK with
the nRF7002-EB II. The build reads local environment settings as described
above and device/room mappings from the ignored `config_entry-plejd.json`.
Matter factory data currently uses the NCS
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
  modules/lib/matter/scripts/py_matter_idl wget
PYTHONPATH="$PWD/build/zephyr-python-packages" \
  python3 modules/lib/matter/scripts/setup/nrfconnect/get_zap.py \
  --location build/tools
PYTHONPATH="$PWD/build/zephyr-python-packages" \
ZAP_INSTALL_PATH="$PWD/build/tools/zap-linux-x64" \
nrfutil toolchain-manager launch --ncs-version v3.4.2 -- \
  west build -b nrf54lm20dk/nrf54lm20a/cpuapp --shield nrf7002eb2 .
```

Run the focused configuration and Matter model-generation tests with:

```sh
python3 scripts/test_generate_plejd_config.py
python3 scripts/test_generate_plejd_zap.py
```

Run the firmware unit tests (Ztest, C++, on `native_sim`) with:

```sh
ZEPHYR_BASE=$PWD/zephyr nrfutil toolchain-manager launch --ncs-version v3.4.2 -- \
  west twister -T tests/unit -p native_sim/native/64
```

The tests need the west workspace to be initialised (`west init -l nrf` and
`west update`) but no hardware and no local Plejd configuration. They use the
synthetic fixtures in `tests/unit/fixtures/` instead of the generated headers.
Results and build output go to `twister-out/`. Add `-v` for per-test output.

To measure code coverage (gcov), add `--coverage --coverage-tool gcovr
--coverage-basedir $PWD` to the twister command, then print a summary for
the firmware sources only:

```sh
nrfutil toolchain-manager launch --ncs-version v3.4.2 -- \
  gcovr -r $PWD --filter 'src/' \
  --object-directory twister-out/native_sim_native_64/host_gnu/tests/unit/plejd.unit \
  --txt
```

Only sources compiled into the test app are listed, so files that have no
tests (`matter/plejd_matter.cpp`, `main.cpp`) do not show up as 0 %.

The Matter device classes and providers are tested against stubs in
`tests/unit/stubs/` for the bridge and Matter interfaces, because the real
Matter headers need a full C++ standard library that the `native_sim` test
build does not have. The cluster and attribute IDs and cluster enums are the
real Matter headers.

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
are based on sorted Plejd output addresses, with slots reserved for untitled
outputs; use the parts list rather than assuming an ID when configuration
changes. On/Off commands control the real Plejd
output. Brightness control is available only on outputs whose diagnostics
include Plejd's `DIM` trait; test commands with care because they change the
physical lights. Tunable-white outputs with Plejd's `TEMP` trait and configured
color-temperature ranges expose Matter color-temperature control.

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
the corresponding state in Apple Home. On/Off works in both directions.
Brightness control works after adding dynamic Level Control initialization.
Tunable-white control changes the physical light correctly in Apple Home.

## References

- [NCS Bluetooth Mesh light-dimmer sample](https://github.com/nrfconnect/sdk-nrf/tree/main/samples/bluetooth/mesh/light_dimmer)
- [pyplejd](https://github.com/thomasloven/)
- [NCS Matter bridge sample](https://github.com/nrfconnect/ncs-matter/blob/main/samples/bridge/README.rst)
