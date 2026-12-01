#pragma once

#include <stdint.h>

namespace PlejdMatter {

class ThermostatSetpoint {
public:
	ThermostatSetpoint(int16_t minCenti, int16_t maxCenti)
		: mMinCenti(minCenti), mMaxCenti(maxCenti) {}

	int16_t Min() const { return mMinCenti; }
	int16_t Max() const { return mMaxCenti; }

	int16_t Initial() const
	{
		constexpr int16_t kDefaultCenti = 2000;
		if (mMinCenti > kDefaultCenti) {
			return mMinCenti;
		}
		if (mMaxCenti < kDefaultCenti) {
			return mMaxCenti;
		}
		return kDefaultCenti;
	}

	bool InRange(int16_t setpointCenti) const
	{
		return setpointCenti >= mMinCenti && setpointCenti <= mMaxCenti;
	}

	int16_t Adjust(int16_t currentCenti, int8_t amount) const
	{
		int32_t setpoint = static_cast<int32_t>(currentCenti) +
				   static_cast<int32_t>(amount) * 10;
		if (setpoint < mMinCenti) {
			setpoint = mMinCenti;
		}
		if (setpoint > mMaxCenti) {
			setpoint = mMaxCenti;
		}
		return static_cast<int16_t>(setpoint);
	}

private:
	int16_t mMinCenti;
	int16_t mMaxCenti;
};

} // namespace PlejdMatter
