#pragma once

#include <stdint.h>

namespace Plejd {

class ColorTemperature {
public:
	static constexpr ColorTemperature FromKelvin(uint16_t kelvin)
	{
		return ColorTemperature(kelvin, Convert(kelvin));
	}

	static constexpr ColorTemperature FromMireds(uint16_t mireds)
	{
		return ColorTemperature(Convert(mireds), mireds);
	}

	constexpr uint16_t ToKelvin() const { return mKelvin; }
	constexpr uint16_t ToMireds() const { return mMireds; }

private:
	constexpr ColorTemperature(uint16_t kelvin, uint16_t mireds) :
		mKelvin(kelvin), mMireds(mireds)
	{
	}

	static constexpr uint16_t Convert(uint16_t value)
	{
		return value == 0U ? 0U :
			static_cast<uint16_t>((1000000U + static_cast<uint32_t>(value) / 2U) /
					      value);
	}

	uint16_t mKelvin;
	uint16_t mMireds;
};

} // namespace Plejd
