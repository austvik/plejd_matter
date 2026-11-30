#pragma once

#include <app/CommandHandlerInterface.h>

namespace chip::app {

class CommandHandlerInterfaceRegistry {
public:
	static CommandHandlerInterfaceRegistry &Instance()
	{
		static CommandHandlerInterfaceRegistry registry;
		return registry;
	}

	CHIP_ERROR RegisterCommandHandler(CommandHandlerInterface *handler)
	{
		lastHandler = handler;
		return result;
	}

	CommandHandlerInterface *lastHandler = nullptr;
	CHIP_ERROR result = CHIP_NO_ERROR;
};

} // namespace chip::app
