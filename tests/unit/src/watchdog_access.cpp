#include <sys/types.h>

#include "watchdog.cpp"

namespace PlejdBridge {
struct WatchdogTestAccess {
	static void Reset(Watchdog &watchdog)
	{
		struct k_work_sync sync;

		k_work_cancel_delayable_sync(&watchdog.mHeartbeatWork, &sync);
		watchdog.mWorkqueueChannel = -1;
		watchdog.mMatterChannel = -1;
	}

	static void SetDeviceReady(bool ready)
	{
		Watchdog::sHardwareWatchdog->state->init_res = ready ? 0 : 1;
		Watchdog::sHardwareWatchdog->state->initialized = ready;
	}
};
} // namespace PlejdBridge

void test_watchdog_reset(PlejdBridge::Watchdog &watchdog)
{
	PlejdBridge::WatchdogTestAccess::Reset(watchdog);
}

extern "C" void test_watchdog_set_device_ready(bool ready)
{
	PlejdBridge::WatchdogTestAccess::SetDeviceReady(ready);
}
