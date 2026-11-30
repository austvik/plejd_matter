#pragma once

#include <app/CommandHandlerInterface.h>
#include <app/CommandHandlerInterfaceRegistry.h>
#include <clusters/Thermostat/Commands.h>

#include "plejd_thermostat_provider.h"

namespace PlejdMatter {

class PlejdThermostatCommandHandler final :
	public chip::app::CommandHandlerInterface {
public:
	PlejdThermostatCommandHandler(chip::EndpointId endpointId,
				      PlejdThermostatProvider *provider)
		: CommandHandlerInterface(chip::MakeOptional(endpointId),
					  Thermostat::Id),
		  mProvider(provider)
	{
	}

	CHIP_ERROR Init()
	{
		return chip::app::CommandHandlerInterfaceRegistry::Instance()
			.RegisterCommandHandler(this);
	}

	void InvokeCommand(HandlerContext &ctx) override
	{
		HandleCommand<Thermostat::Commands::SetpointRaiseLower::DecodableType>(
			ctx, [this](HandlerContext &commandContext,
				    const auto &request) {
				auto status =
					request.mode == Thermostat::SetpointRaiseLowerModeEnum::kHeat ?
					mProvider->AdjustSetpoint(request.amount) :
					chip::Protocols::InteractionModel::Status::UnsupportedCommand;
				commandContext.mCommandHandler.AddStatus(
					commandContext.mRequestPath, status);
			});
	}

private:
	PlejdThermostatProvider *mProvider;
};

} // namespace PlejdMatter
