#include <zephyr/ztest.h>

#include "plejd/color_temperature.h"

ZTEST_SUITE(color_temperature, NULL, NULL, NULL, NULL, NULL);

ZTEST(color_temperature, test_mireds_to_kelvin)
{
	zassert_equal(PlejdBridge::ColorTemperature::FromMireds(303U)->ToKelvin(), 3300U);
	zassert_equal(PlejdBridge::ColorTemperature::FromMireds(400U)->ToKelvin(), 2500U);
}

ZTEST(color_temperature, test_kelvin_to_mireds)
{
	zassert_equal(PlejdBridge::ColorTemperature::FromKelvin(3300U)->ToMireds(), 303U);
	zassert_equal(PlejdBridge::ColorTemperature::FromKelvin(2500U)->ToMireds(), 400U);
}

ZTEST(color_temperature, test_zero_is_not_divided)
{
	const auto from_mireds = PlejdBridge::ColorTemperature::FromMireds(0U);
	const auto from_kelvin = PlejdBridge::ColorTemperature::FromKelvin(0U);
	zassert_true(from_mireds.has_value());
	zassert_true(from_kelvin.has_value());
	zassert_equal(from_mireds->ToKelvin(), 0U);
	zassert_equal(from_mireds->ToMireds(), 0U);
	zassert_equal(from_kelvin->ToKelvin(), 0U);
	zassert_equal(from_kelvin->ToMireds(), 0U);
}

ZTEST(color_temperature, test_original_value_is_preserved)
{
	const auto from_kelvin = PlejdBridge::ColorTemperature::FromKelvin(5001U);
	zassert_true(from_kelvin.has_value());
	zassert_equal(from_kelvin->ToKelvin(), 5001U);
	zassert_equal(from_kelvin->ToMireds(), 200U);

	const auto from_mireds = PlejdBridge::ColorTemperature::FromMireds(65'535U);
	zassert_true(from_mireds.has_value());
	zassert_equal(from_mireds->ToMireds(), 65'535U);
	zassert_equal(from_mireds->ToKelvin(), 15U);
}

ZTEST(color_temperature, test_unrepresentable_conversions_are_rejected)
{
	zassert_equal(PlejdBridge::ColorTemperature::FromKelvin(16U)->ToMireds(), 62'500U);
	zassert_equal(PlejdBridge::ColorTemperature::FromMireds(16U)->ToKelvin(), 62'500U);
	zassert_false(PlejdBridge::ColorTemperature::FromKelvin(15U).has_value());
	zassert_false(PlejdBridge::ColorTemperature::FromMireds(15U).has_value());
	zassert_false(PlejdBridge::ColorTemperature::FromKelvin(1U).has_value());
	zassert_false(PlejdBridge::ColorTemperature::FromMireds(1U).has_value());
}
