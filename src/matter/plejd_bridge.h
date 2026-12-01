#pragma once

namespace Plejd::Bridge {

enum class Error {
	Ok,
	IncorrectState,
	Unsupported,
	NotFound,
	NoMemory,
	InvalidArgument,
	Internal,
};

Error MapMonitorError(int error);
} // namespace Plejd::Bridge
