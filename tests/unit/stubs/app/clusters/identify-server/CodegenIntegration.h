#pragma once

#include <lib/core/DataModelTypes.h>

namespace chip::app::Clusters {
class IdentifyCluster {
public:
	uint16_t identifyTime = 0;
	uint16_t GetIdentifyTime() const { return identifyTime; }
};
}

chip::app::Clusters::IdentifyCluster *FindIdentifyClusterOnEndpoint(chip::EndpointId endpoint);
