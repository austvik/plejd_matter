#pragma once

#include <app-common/zap-generated/ids/Clusters.h>
#include <clusters/Thermostat/CommandIds.h>
#include <clusters/Thermostat/Enums.h>

namespace chip::app::Clusters::Thermostat::Commands::SetpointRaiseLower {

struct DecodableType {
	static constexpr ClusterId GetClusterId() { return Thermostat::Id; }
	static constexpr CommandId GetCommandId() { return Id; }
	SetpointRaiseLowerModeEnum mode{};
	int8_t amount = 0;
};

} // namespace chip::app::Clusters::Thermostat::Commands::SetpointRaiseLower
