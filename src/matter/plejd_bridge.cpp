#include "plejd_bridge.h"

#include <errno.h>

namespace Plejd::Bridge {

Error MapMonitorError(int error)
{
	switch (error) {
	case 0:
		return Error::Ok;
	case -ENOTCONN:
		return Error::IncorrectState;
	case -ENOTSUP:
		return Error::Unsupported;
	case -ENOENT:
		return Error::NotFound;
	case -ENOBUFS:
		return Error::NoMemory;
	case -EINVAL:
		return Error::InvalidArgument;
	default:
		return Error::Internal;
	}
}

} // namespace Plejd::Bridge
