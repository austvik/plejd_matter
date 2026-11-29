#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int plejd_matter_start(void);
void plejd_matter_update_output(uint8_t address, bool on, uint8_t level,
				bool update_level);
void plejd_matter_update_color_temperature(uint8_t address, uint16_t mireds);
void plejd_matter_set_reachable(bool reachable);

#ifdef __cplusplus
}
#endif
