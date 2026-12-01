/*
 * Builds discovery.cpp and exposes its
 * file-local state and Bluetooth callbacks to the C++ tests.
 */
#include <sys/types.h>

#include "plejd/discovery.cpp"

PlejdBridge::Discovery &test_discovery()
{
	static PlejdBridge::Discovery discovery;
	return discovery;
}

namespace PlejdBridge {
struct DiscoveryTestAccess {
	static void Reset()
	{
		auto &discovery = test_discovery();
		for (auto &device : discovery.mDevices) {
			device = {};
		}
		discovery.mDeviceCount = 0;
		discovery.mLimitLogged = false;
		discovery.mConn = nullptr;
		discovery.mDiscoverParams = {};
		discovery.mGattHandles = {};
		discovery.mReadyCallback = nullptr;
		discovery.mDisconnectedCallback = nullptr;
		discovery.mCallbackContext = nullptr;
		Discovery::sActive = nullptr;
	}
};
} // namespace PlejdBridge

extern "C" void test_discovery_reset(void)
{
	PlejdBridge::DiscoveryTestAccess::Reset();
}

extern "C" void test_conn_connected(struct bt_conn *conn, uint8_t err)
{
	bt_conn_cb_conn_callbacks.connected(conn, err);
}

extern "C" void test_conn_disconnected(struct bt_conn *conn, uint8_t reason)
{
	bt_conn_cb_conn_callbacks.disconnected(conn, reason);
}
