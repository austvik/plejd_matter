#include <assert.h>
#include <stdint.h>

#include "plejd_color_temperature.h"

int main(void)
{
	assert(plejd_mireds_to_kelvin(303U) == 3300U);
	assert(plejd_mireds_to_kelvin(400U) == 2500U);
	assert(plejd_kelvin_to_mireds(3300U) == 303U);
	assert(plejd_kelvin_to_mireds(2500U) == 400U);
	assert(plejd_mireds_to_kelvin(0U) == 0U);
	assert(plejd_kelvin_to_mireds(0U) == 0U);

	return 0;
}
