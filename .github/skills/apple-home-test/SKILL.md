---
name: apple-home-test
description: Guide a user through bidirectional hardware testing of Plejd Matter bridge controls in Apple Home and the Plejd app.
---

# Apple Home hardware test

Guide the user through the checks below; the agent cannot observe the apps or
physical devices directly. Ask the user to select safe devices and scenes, and
perform each action themselves. Do not control real devices automatically,
recommission the bridge, or erase its settings. Record the original light and
thermostat settings so the user can restore them afterward.

Use the already-commissioned bridge and connected Plejd network. Choose a
dimmable tunable-white light, a supported thermostat, and a scene whose effects
are safe. If a capability or device is unavailable, mark its checks skipped.
Allow time for updates, and ask the user to report the actual result rather
than assuming success from logs.

| Feature | Apple Home to Plejd | Plejd app to Apple Home |
| --- | --- | --- |
| Light on/off | Turn off and on; confirm the physical light responds. | Turn off and on; confirm Apple Home updates. |
| Dimming | Change between distinct brightness levels; confirm the light changes and the slider stays at the new level. | Change brightness; confirm Apple Home reflects it. |
| Color temperature | Change between two supported white temperatures; confirm the light changes and Apple Home retains the selection. | Change color temperature; confirm Apple Home reflects it. |
| Thermostat mode | Switch off and heat; confirm the thermostat or Plejd app reflects each mode. | Switch off and heat; confirm Apple Home reflects each mode. |
| Thermostat setpoint | Set a safe, supported temperature; confirm it on the thermostat or Plejd app. | Set a different safe temperature; confirm Apple Home reflects it. |
| Motion occupancy | Trigger each mapped CCL-01/WMS-01 input; confirm its Apple Home accessory becomes occupied. | Same as the left-hand check; then wait without another trigger and confirm it clears after about 75 seconds. |
| Scene | Activate the scene from its bridged Apple Home accessory; confirm its expected effects. | Activate it in Plejd; confirm its expected effects and look for the brief scene accessory update in Apple Home. |

Scene accessories are presented as lights and represent triggers, not durable
scene state; their update may be brief. Verify the effects even if the brief
indicator is missed.

Ask for results in manageable batches. Summarize each direction as passed,
failed, or skipped, including observed values and delays for failures. If
diagnosing a failure, inspect an existing UART capture when available; do not
take over a serial port already in use or expose pairing codes or credentials.
Do not claim a hardware check passed without user confirmation.
