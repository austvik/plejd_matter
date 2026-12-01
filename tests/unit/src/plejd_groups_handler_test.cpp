#include <zephyr/ztest.h>

#include "matter/plejd_groups_handler.h"

using namespace PlejdMatter;
using Status = chip::Protocols::InteractionModel::Status;
using chip::app::CommandHandler;
using chip::app::CommandHandlerInterface;
using chip::app::ConcreteCommandPath;

namespace {

chip::app::Clusters::IdentifyCluster *identify;
chip::EndpointId requestedEndpoint;

void before(void *)
{
	identify = nullptr;
	requestedEndpoint = 0;
	auto &registry = chip::app::CommandHandlerInterfaceRegistry::Instance();
	registry.lastHandler = nullptr;
	registry.result = CHIP_NO_ERROR;
}

template <typename Request>
void invoke(PlejdGroupsCommandHandler &handler, CommandHandler &result, const Request &request,
	    chip::EndpointId endpoint = 12)
{
	ConcreteCommandPath path{ endpoint, Request::GetClusterId(), Request::GetCommandId() };
	CommandHandlerInterface::HandlerContext context{ result, path, &request };
	handler.InvokeCommand(context);
	zassert_true(context.mCommandHandled);
	zassert_equal(result.responsePath.mEndpointId, endpoint);
	zassert_equal(result.responsePath.mClusterId, path.mClusterId);
	zassert_equal(result.responsePath.mCommandId, path.mCommandId);
}

} // namespace

chip::app::Clusters::IdentifyCluster *FindIdentifyClusterOnEndpoint(chip::EndpointId endpoint)
{
	requestedEndpoint = endpoint;
	return identify;
}

ZTEST_SUITE(plejd_groups_handler, NULL, NULL, before, NULL, NULL);

ZTEST(plejd_groups_handler, test_registration_targets_endpoint_and_propagates_error)
{
	PlejdGroupsCommandHandler handler(12);
	auto &registry = chip::app::CommandHandlerInterfaceRegistry::Instance();
	registry.result = CHIP_ERROR_INCORRECT_STATE;
	zassert_true(handler.Init() == CHIP_ERROR_INCORRECT_STATE);
	zassert_equal(registry.lastHandler, &handler);
	zassert_true(handler.Matches(12, Groups::Id));
	zassert_false(handler.Matches(13, Groups::Id));
	zassert_false(handler.Matches(12, Thermostat::Id));
	registry.result = CHIP_NO_ERROR;
	zassert_true(handler.Init() == CHIP_NO_ERROR);
}

ZTEST(plejd_groups_handler, test_add_view_and_remove_return_group_specific_responses)
{
	PlejdGroupsCommandHandler handler(12);
	CommandHandler add;
	Groups::Commands::AddGroup::DecodableType addRequest{};
	addRequest.groupID = 0x1234;
	invoke(handler, add, addRequest);
	zassert_equal(add.responseCount, 1);
	zassert_equal(add.statusCount, 0);
	zassert_equal(add.responseCommand, Groups::Commands::AddGroupResponse::Id);
	zassert_equal(add.responseStatus, chip::to_underlying(Status::ResourceExhausted));
	zassert_equal(add.responseGroup, 0x1234);

	CommandHandler view;
	Groups::Commands::ViewGroup::DecodableType viewRequest{};
	viewRequest.groupID = 0x5678;
	invoke(handler, view, viewRequest);
	zassert_equal(view.responseCount, 1);
	zassert_equal(view.responseCommand, Groups::Commands::ViewGroupResponse::Id);
	zassert_equal(view.responseStatus, chip::to_underlying(Status::NotFound));
	zassert_equal(view.responseGroup, 0x5678);

	CommandHandler remove;
	Groups::Commands::RemoveGroup::DecodableType removeRequest{};
	removeRequest.groupID = 0xabcd;
	invoke(handler, remove, removeRequest);
	zassert_equal(remove.responseCount, 1);
	zassert_equal(remove.responseCommand, Groups::Commands::RemoveGroupResponse::Id);
	zassert_equal(remove.responseStatus, chip::to_underlying(Status::NotFound));
	zassert_equal(remove.responseGroup, 0xabcd);
}

ZTEST(plejd_groups_handler, test_membership_is_empty_and_capacity_zero)
{
	PlejdGroupsCommandHandler handler(12);
	CommandHandler result;
	Groups::Commands::GetGroupMembership::DecodableType request{};
	invoke(handler, result, request);
	zassert_equal(result.responseCount, 1);
	zassert_equal(result.responseCommand, Groups::Commands::GetGroupMembershipResponse::Id);
	zassert_false(result.capacityIsNull);
	zassert_equal(result.capacity, 0);
	zassert_equal(result.groupCount, 0);
}

ZTEST(plejd_groups_handler, test_remove_all_succeeds)
{
	PlejdGroupsCommandHandler handler(12);
	CommandHandler result;
	Groups::Commands::RemoveAllGroups::DecodableType request{};
	invoke(handler, result, request);
	zassert_equal(result.statusCount, 1);
	zassert_true(result.status == Status::Success);
	zassert_equal(result.responseCount, 0);
}

ZTEST(plejd_groups_handler, test_add_if_identifying_responds_only_while_identifying)
{
	PlejdGroupsCommandHandler handler(12);
	Groups::Commands::AddGroupIfIdentifying::DecodableType request{};
	CommandHandler missing;
	ConcreteCommandPath path{ 12, Groups::Id, Groups::Commands::AddGroupIfIdentifying::Id };
	CommandHandlerInterface::HandlerContext missingContext{ missing, path, &request };
	handler.InvokeCommand(missingContext);
	zassert_true(missingContext.mCommandHandled);
	zassert_equal(requestedEndpoint, 12);
	zassert_equal(missing.statusCount, 0);
	zassert_equal(missing.responseCount, 0);

	chip::app::Clusters::IdentifyCluster cluster;
	identify = &cluster;
	CommandHandler idle;
	CommandHandlerInterface::HandlerContext idleContext{ idle, path, &request };
	handler.InvokeCommand(idleContext);
	zassert_equal(idle.statusCount, 0);

	cluster.identifyTime = 3;
	CommandHandler active;
	invoke(handler, active, request);
	zassert_equal(active.statusCount, 1);
	zassert_true(active.status == Status::ResourceExhausted);
}

ZTEST(plejd_groups_handler, test_unrelated_command_is_not_handled)
{
	PlejdGroupsCommandHandler handler(12);
	Groups::Commands::AddGroup::DecodableType request{};
	ConcreteCommandPath path{ 12, Groups::Id, 99 };
	CommandHandler result;
	CommandHandlerInterface::HandlerContext context{ result, path, &request };
	handler.InvokeCommand(context);
	zassert_false(context.mCommandHandled);
	zassert_equal(result.responseCount, 0);
	zassert_equal(result.statusCount, 0);
}
