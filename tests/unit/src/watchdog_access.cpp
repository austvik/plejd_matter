#include <sys/types.h>

#include "watchdog.cpp"

namespace Plejd {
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
} // namespace Plejd

void test_watchdog_reset(Plejd::Watchdog &watchdog)
{
	Plejd::WatchdogTestAccess::Reset(watchdog);
}

extern "C" void test_watchdog_set_device_ready(bool ready)
{
	Plejd::WatchdogTestAccess::SetDeviceReady(ready);
}
