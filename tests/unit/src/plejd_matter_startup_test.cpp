#include <errno.h>
#include <sys/types.h>

#include <zephyr/logging/log.h>
#include <zephyr/ztest.h>

LOG_MODULE_REGISTER(plejd_startup_test, LOG_LEVEL_INF);

#include "matter/plejd_matter_startup.h"

namespace {

struct Fake {
	CHIP_ERROR bridgeResult{ CHIP_NO_ERROR };
	int monitorResult{};
	int discoveryInitResult{};
	int discoveryStartResult{};
	bool commissioned{};
	int calls[5]{};
	int count{};
	PlejdBridge::Discovery::ReadyCallback ready{};
	PlejdBridge::Discovery::DisconnectedCallback disconnected{};
	void *context{};
	int connectedCalls{};
	int disconnectedCalls{};
};

Fake fake;

enum { kBridge = 1, kMonitor, kDiscoveryInit, kDiscoveryStart };

CHIP_ERROR InitBridge()
{
	fake.calls[fake.count++] = kBridge;
	return fake.bridgeResult;
}

bool IsCommissioned()
{
	return fake.commissioned;
}

struct FakeMonitor {
	int Init()
	{
		fake.calls[fake.count++] = kMonitor;
		return fake.monitorResult;
	}
	void Connected(bt_conn *, const PlejdBridge::GattHandles *) { ++fake.connectedCalls; }
	void Disconnected(bt_conn *, uint8_t) { ++fake.disconnectedCalls; }
};

struct FakeDiscovery {
	int Init(PlejdBridge::Discovery::ReadyCallback ready,
		 PlejdBridge::Discovery::DisconnectedCallback disconnected, void *context)
	{
		fake.calls[fake.count++] = kDiscoveryInit;
		fake.ready = ready;
		fake.disconnected = disconnected;
		fake.context = context;
		return fake.discoveryInitResult;
	}

	int Start()
	{
		fake.calls[fake.count++] = kDiscoveryStart;
		return fake.discoveryStartResult;
	}
};

using Startup = PlejdMatter::Startup<FakeMonitor, FakeDiscovery>;

void Before(void *)
{
	fake = {};
}

} // namespace

ZTEST_SUITE(plejd_matter_startup, NULL, NULL, Before, NULL, NULL);

ZTEST(plejd_matter_startup, test_commissioned_startup_initializes_in_order)
{
	FakeMonitor monitor;
	FakeDiscovery discovery;
	Startup startup(monitor, discovery, InitBridge, IsCommissioned);
	fake.commissioned = true;

	zassert_true(startup.Init() == CHIP_NO_ERROR);
	zassert_equal(fake.count, 4);
	zassert_equal(fake.calls[0], kBridge);
	zassert_equal(fake.calls[1], kMonitor);
	zassert_equal(fake.calls[2], kDiscoveryInit);
	zassert_equal(fake.calls[3], kDiscoveryStart);
	zassert_equal(fake.context, &monitor);
	fake.ready(fake.context, nullptr, nullptr);
	fake.disconnected(fake.context, nullptr, 0);
	zassert_equal(fake.connectedCalls, 1);
	zassert_equal(fake.disconnectedCalls, 1);
	startup.AdvertisingStarted();
	zassert_equal(fake.count, 4);
}

ZTEST(plejd_matter_startup, test_uncommissioned_waits_for_advertising)
{
	FakeMonitor monitor;
	FakeDiscovery discovery;
	Startup startup(monitor, discovery, InitBridge, IsCommissioned);

	zassert_true(startup.Init() == CHIP_NO_ERROR);
	zassert_equal(fake.count, 3);
	startup.AdvertisingStarted();
	startup.AdvertisingStarted();
	zassert_equal(fake.count, 4);
	zassert_equal(fake.calls[3], kDiscoveryStart);
}

ZTEST(plejd_matter_startup, test_advertising_before_initialization_is_not_lost)
{
	FakeMonitor monitor;
	FakeDiscovery discovery;
	Startup startup(monitor, discovery, InitBridge, IsCommissioned);

	startup.AdvertisingStarted();
	zassert_equal(fake.count, 0);
	zassert_true(startup.Init() == CHIP_NO_ERROR);
	zassert_equal(fake.count, 4);
	zassert_equal(fake.calls[3], kDiscoveryStart);
}

ZTEST(plejd_matter_startup, test_initialization_errors_stop_later_steps)
{
	FakeMonitor monitor;
	FakeDiscovery discovery;
	Startup startup(monitor, discovery, InitBridge, IsCommissioned);
	fake.bridgeResult = CHIP_ERROR_NO_MEMORY;
	zassert_true(startup.Init() == CHIP_ERROR_NO_MEMORY);
	zassert_equal(fake.count, 1);

	fake = {};
	fake.monitorResult = -EIO;
	zassert_true(startup.Init() == CHIP_ERROR_INTERNAL);
	zassert_equal(fake.count, 2);

	fake = {};
	fake.discoveryInitResult = -EIO;
	zassert_true(startup.Init() == CHIP_ERROR_INTERNAL);
	zassert_equal(fake.count, 3);
	startup.AdvertisingStarted();
	zassert_equal(fake.count, 3);
}

ZTEST(plejd_matter_startup, test_failed_discovery_start_is_reported_and_retried)
{
	FakeMonitor monitor;
	FakeDiscovery discovery;
	Startup startup(monitor, discovery, InitBridge, IsCommissioned);
	fake.commissioned = true;
	fake.discoveryStartResult = -EIO;
	zassert_true(startup.Init() == CHIP_ERROR_INTERNAL);
	zassert_equal(fake.count, 4);
	fake.discoveryStartResult = 0;
	startup.AdvertisingStarted();
	zassert_equal(fake.count, 5);
	zassert_equal(fake.calls[4], kDiscoveryStart);
}
