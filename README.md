# Plejd Matter Gateway

A gateway that reads device state from a Plejd Bluetooth Mesh and exposes it to
Matter. The initial focus is a read-only bridge for lights; thermostats and
write support are planned for later phases.

## Target hardware

- Nordic nRF54LM20-DK
- nRF7002-EBII
- Nordic Connect SDK (NCS)

## Development plan

1. Set up and verify the NCS development project for the target hardware.
2. Read Plejd light state from the Bluetooth Mesh, using the NCS light-dimmer
   sample and pyplejd as references.
3. Expose discovered lights and their state through a Matter bridge.
4. Add thermostat support and Matter-to-Plejd write control.

## References

- [NCS Bluetooth Mesh light-dimmer sample](https://github.com/nrfconnect/sdk-nrf/tree/main/samples/bluetooth/mesh/light_dimmer)
- [pyplejd](https://github.com/thomasloven/)
- [NCS Matter bridge sample](https://github.com/nrfconnect/ncs-matter/blob/main/samples/bridge/README.rst)
