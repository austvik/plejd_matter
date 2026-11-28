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
3. Expose discovered lights and their state through a Matter bridge.
4. Add thermostat support and Matter-to-Plejd write control.

The current bring-up firmware scans for nearby BLE advertisers and logs their
addresses, names when available, and signal strength. This is discovery only;
authenticated Plejd state reporting is a later step.

## Build setup

The SDK submodule is pinned to NCS v3.4.2, which supports the nRF54LM20 DK with
the nRF7002-EB II.

```sh
git submodule update --init nrf
west init -l nrf  # once per checkout
west update
nrfutil install toolchain-manager
nrfutil toolchain-manager install --ncs-version v3.4.2
nrfutil toolchain-manager launch --ncs-version v3.4.2 -- \
  west build -b nrf54lm20dk/nrf54lm20a/cpuapp --shield nrf7002eb2 .
```

## References

- [NCS Bluetooth Mesh light-dimmer sample](https://github.com/nrfconnect/sdk-nrf/tree/main/samples/bluetooth/mesh/light_dimmer)
- [pyplejd](https://github.com/thomasloven/)
- [NCS Matter bridge sample](https://github.com/nrfconnect/ncs-matter/blob/main/samples/bridge/README.rst)
