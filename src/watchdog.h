#ifndef PLEJD_WATCHDOG_H
#define PLEJD_WATCHDOG_H

#ifdef __cplusplus
extern "C" {
#endif

/* Starts the hardware-backed task watchdog and its periodic heartbeat. */
int plejd_watchdog_start(void);

/* Called from the Matter thread to prove it is still processing work. */
void plejd_watchdog_matter_alive(void);

#ifdef __cplusplus
}
#endif

#endif
