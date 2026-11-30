#pragma once

#include <stdint.h>
#include <lib/core/CHIPError.h>

namespace chip::DeviceLayer {

class PlatformManager {
public:
	CHIP_ERROR ScheduleWork(void (*callback)(intptr_t), intptr_t context);
};

PlatformManager &PlatformMgr();

} // namespace chip::DeviceLayer
