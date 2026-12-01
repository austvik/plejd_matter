#include <errno.h>
#include <string.h>

#include <zephyr/ztest.h>

#include "watchdog.h"

extern "C" {
void test_watchdog_reset(void);
void test_watchdog_set_device_ready(bool ready);

int task_wdt_init(const struct device *hw_wdt);
int task_wdt_add(uint32_t reload_period, void (*callback)(int, void *), void *user_data);
int task_wdt_feed(int channel_id);
void plejd_matter_heartbeat(void);
}

#define HEARTBEAT_PERIOD_MS 5000
#define WATCHDOG_TIMEOUT_MS 30000

static struct {
	int init_calls;
	int init_result;
	int add_calls;
	int next_channel;
	int add_fail_at;
	uint32_t add_timeout;
	void (*add_callback)(int, void *);
	int feed_calls[4];
	int matter_heartbeats;
} fake;

extern "C" int task_wdt_init(const struct device *hw_wdt)
{
	(void)hw_wdt;
	fake.init_calls++;
	return fake.init_result;
}

extern "C" int task_wdt_add(uint32_t reload_period, void (*callback)(int, void *), void *user_data)
{
	(void)user_data;
	fake.add_calls++;
	fake.add_timeout = reload_period;
	fake.add_callback = callback;
	if (fake.add_fail_at == fake.add_calls) {
		return -ENOMEM;
	}
	return fake.next_channel++;
}

extern "C" int task_wdt_feed(int channel_id)
{
	if (channel_id >= 0 && channel_id < 4) {
		fake.feed_calls[channel_id]++;
	}
	return 0;
}

extern "C" void plejd_matter_heartbeat(void)
{
	fake.matter_heartbeats++;
}

static void before(void *unused)
{
	ARG_UNUSED(unused);
	test_watchdog_reset();
	test_watchdog_set_device_ready(true);
	memset(&fake, 0, sizeof(fake));
	fake.next_channel = 1;
}

ZTEST_SUITE(watchdog, NULL, NULL, before, NULL, NULL);

ZTEST(watchdog, test_start_fails_when_hardware_watchdog_not_ready)
{
	test_watchdog_set_device_ready(false);

	zassert_equal(Plejd::Watchdog::Instance().Start(), -ENODEV);
	zassert_equal(fake.init_calls, 0);
	zassert_equal(fake.add_calls, 0);
}

ZTEST(watchdog, test_start_propagates_init_failure)
{
	fake.init_result = -EIO;

	zassert_equal(Plejd::Watchdog::Instance().Start(), -EIO);
	zassert_equal(fake.add_calls, 0);
}

ZTEST(watchdog, test_start_registers_two_channels_that_reset_the_soc)
{
	zassert_equal(Plejd::Watchdog::Instance().Start(), 0);

	zassert_equal(fake.init_calls, 1);
	zassert_equal(fake.add_calls, 2);
	zassert_equal(fake.add_timeout, WATCHDOG_TIMEOUT_MS);
	/* A NULL callback means an expired channel resets the SoC. */
	zassert_is_null(fake.add_callback);
}

ZTEST(watchdog, test_start_fails_when_a_channel_cannot_be_added)
{
	fake.add_fail_at = 1;
	zassert_equal(Plejd::Watchdog::Instance().Start(), -ENOMEM);

	before(NULL);
	fake.add_fail_at = 2;
	zassert_equal(Plejd::Watchdog::Instance().Start(), -ENOMEM);

	/* No heartbeat may be scheduled when setup failed. */
	k_msleep(HEARTBEAT_PERIOD_MS * 2);
	zassert_equal(fake.matter_heartbeats, 0);
}

ZTEST(watchdog, test_heartbeat_runs_immediately_and_periodically)
{
	zassert_equal(Plejd::Watchdog::Instance().Start(), 0);

	k_msleep(100);
	zassert_equal(fake.matter_heartbeats, 1);
	zassert_equal(fake.feed_calls[1], 1);

	k_msleep(HEARTBEAT_PERIOD_MS);
	zassert_equal(fake.matter_heartbeats, 2);
	zassert_equal(fake.feed_calls[1], 2);

	k_msleep(HEARTBEAT_PERIOD_MS);
	zassert_equal(fake.matter_heartbeats, 3);
	zassert_equal(fake.feed_calls[1], 3);
}

ZTEST(watchdog, test_heartbeat_does_not_feed_the_matter_channel)
{
	zassert_equal(Plejd::Watchdog::Instance().Start(), 0);
	k_msleep(HEARTBEAT_PERIOD_MS * 2);

	/* Only the Matter thread may feed its channel, through matter_alive. */
	zassert_equal(fake.feed_calls[2], 0);
}

ZTEST(watchdog, test_matter_alive_is_ignored_before_start)
{
	Plejd::Watchdog::Instance().MatterAlive();

	zassert_equal(fake.feed_calls[1], 0);
	zassert_equal(fake.feed_calls[2], 0);
}

ZTEST(watchdog, test_matter_alive_feeds_the_matter_channel)
{
	zassert_equal(Plejd::Watchdog::Instance().Start(), 0);

	Plejd::Watchdog::Instance().MatterAlive();
	Plejd::Watchdog::Instance().MatterAlive();

	zassert_equal(fake.feed_calls[2], 2);
}
