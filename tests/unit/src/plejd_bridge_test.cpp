#include <errno.h>

#include <zephyr/ztest.h>

#include "matter/plejd_bridge.h"

ZTEST_SUITE(plejd_bridge, NULL, NULL, NULL, NULL, NULL);

ZTEST(plejd_bridge, test_monitor_errors_are_mapped)
{
	zassert_equal(Plejd::Bridge::MapMonitorError(0), Plejd::Bridge::Error::Ok);
	zassert_equal(Plejd::Bridge::MapMonitorError(-ENOTCONN),
		      Plejd::Bridge::Error::IncorrectState);
	zassert_equal(Plejd::Bridge::MapMonitorError(-ENOTSUP),
		      Plejd::Bridge::Error::Unsupported);
	zassert_equal(Plejd::Bridge::MapMonitorError(-ENOENT),
		      Plejd::Bridge::Error::NotFound);
	zassert_equal(Plejd::Bridge::MapMonitorError(-ENOBUFS),
		      Plejd::Bridge::Error::NoMemory);
	zassert_equal(Plejd::Bridge::MapMonitorError(-EINVAL),
		      Plejd::Bridge::Error::InvalidArgument);
	zassert_equal(Plejd::Bridge::MapMonitorError(-EIO),
		      Plejd::Bridge::Error::Internal);
}
