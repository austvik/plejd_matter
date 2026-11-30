#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Decodes Plejd notifications, remembers the last known state per device and
 * forwards changes to Matter. Both handlers return 0 on success, -EMSGSIZE for
 * a malformed length and -EPROTO for an unknown protocol version.
 */

/* Handles one or more 10-byte records from the light-level characteristic. */
int plejd_state_handle_lightlevel(const uint8_t *data, uint16_t length);

/*
 * Handles a decrypted LastData packet. Sets *button_event when the packet was
 * a button event, so the caller can request the next one.
 */
int plejd_state_handle_lastdata(const uint8_t *decoded, uint16_t length,
				bool *button_event);

#ifdef __cplusplus
}
#endif
