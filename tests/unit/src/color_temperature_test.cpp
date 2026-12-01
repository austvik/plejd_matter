#include <zephyr/ztest.h>

#include "plejd/color_temperature.h"

ZTEST_SUITE(color_temperature, NULL, NULL, NULL, NULL, NULL);

ZTEST(color_temperature, test_mireds_to_kelvin)
{
	zassert_equal(plejd_mireds_to_kelvin(303U), 3300U);
	zassert_equal(plejd_mireds_to_kelvin(400U), 2500U);
}

ZTEST(color_temperature, test_kelvin_to_mireds)
{
	zassert_equal(plejd_kelvin_to_mireds(3300U), 303U);
	zassert_equal(plejd_kelvin_to_mireds(2500U), 400U);
}

ZTEST(color_temperature, test_zero_is_not_divided)
{
	zassert_equal(plejd_mireds_to_kelvin(0U), 0U);
	zassert_equal(plejd_kelvin_to_mireds(0U), 0U);
}
