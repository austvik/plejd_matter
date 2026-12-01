#pragma once

#include <optional>
#include <stdint.h>

namespace PlejdBridge {

class ColorTemperature {
public:
	static constexpr std::optional<ColorTemperature> FromKelvin(uint16_t kelvin)
	{
		const auto mireds = Convert(kelvin);
		if (!mireds) {
			return std::nullopt;
		}
		return ColorTemperature(kelvin, *mireds);
	}

	static constexpr std::optional<ColorTemperature> FromMireds(uint16_t mireds)
	{
		const auto kelvin = Convert(mireds);
		if (!kelvin) {
			return std::nullopt;
		}
		return ColorTemperature(*kelvin, mireds);
	}

	constexpr uint16_t ToKelvin() const { return mKelvin; }
	constexpr uint16_t ToMireds() const { return mMireds; }

private:
	constexpr ColorTemperature(uint16_t kelvin, uint16_t mireds) :
		mKelvin(kelvin), mMireds(mireds)
	{
	}

	static constexpr std::optional<uint16_t> Convert(uint16_t value)
	{
		if (value == 0U) {
			return 0U;
		}
		const uint32_t converted = (1'000'000U + static_cast<uint32_t>(value) / 2U) /
					   value;
		if (converted > UINT16_MAX) {
			return std::nullopt;
		}
		return static_cast<uint16_t>(converted);
	}

	uint16_t mKelvin;
	uint16_t mMireds;
};

} // namespace PlejdBridge
