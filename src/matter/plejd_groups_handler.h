#pragma once

#include <app/CommandHandlerInterface.h>
#include <app/CommandHandlerInterfaceRegistry.h>
#include <app/clusters/identify-server/CodegenIntegration.h>
#include <clusters/Groups/Commands.h>
#include <protocols/interaction_model/StatusCode.h>

namespace PlejdMatter {

using namespace chip::app::Clusters;

class PlejdGroupsCommandHandler final : public chip::app::CommandHandlerInterface {
public:
	explicit PlejdGroupsCommandHandler(chip::EndpointId endpointId)
		: CommandHandlerInterface(chip::MakeOptional(endpointId), Groups::Id)
	{
	}

	CHIP_ERROR Init()
	{
		return chip::app::CommandHandlerInterfaceRegistry::Instance()
			.RegisterCommandHandler(this);
	}

	void InvokeCommand(HandlerContext &ctx) override
	{
		using Status = chip::Protocols::InteractionModel::Status;

		HandleCommand<Groups::Commands::AddGroup::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &request) {
				Groups::Commands::AddGroupResponse::Type response;
				response.status = chip::to_underlying(Status::ResourceExhausted);
				response.groupID = request.groupID;
				commandContext.mCommandHandler.AddResponse(
					commandContext.mRequestPath, response);
			});
		HandleCommand<Groups::Commands::ViewGroup::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &request) {
				Groups::Commands::ViewGroupResponse::Type response;
				response.status = chip::to_underlying(Status::NotFound);
				response.groupID = request.groupID;
				commandContext.mCommandHandler.AddResponse(
					commandContext.mRequestPath, response);
			});
		HandleCommand<Groups::Commands::GetGroupMembership::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &) {
				Groups::Commands::GetGroupMembershipResponse::Type response;
				response.capacity.SetNonNull(0);
				response.groupList = chip::app::DataModel::List<const chip::GroupId>();
				commandContext.mCommandHandler.AddResponse(
					commandContext.mRequestPath, response);
			});
		HandleCommand<Groups::Commands::RemoveGroup::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &request) {
				Groups::Commands::RemoveGroupResponse::Type response;
				response.status = chip::to_underlying(Status::NotFound);
				response.groupID = request.groupID;
				commandContext.mCommandHandler.AddResponse(
					commandContext.mRequestPath, response);
			});
		HandleCommand<Groups::Commands::RemoveAllGroups::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &) {
				commandContext.mCommandHandler.AddStatus(
					commandContext.mRequestPath, Status::Success);
			});
		HandleCommand<Groups::Commands::AddGroupIfIdentifying::DecodableType>(
			ctx, [](HandlerContext &commandContext, const auto &) {
				auto *identify = FindIdentifyClusterOnEndpoint(
					commandContext.mRequestPath.mEndpointId);
				if (identify != nullptr && identify->GetIdentifyTime() > 0) {
					commandContext.mCommandHandler.AddStatus(
						commandContext.mRequestPath,
						Status::ResourceExhausted);
				}
			});
	}
};

} // namespace PlejdMatter
