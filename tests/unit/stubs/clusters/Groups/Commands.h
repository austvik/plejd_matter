#pragma once

#include <app/CommandHandlerInterface.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <clusters/Groups/CommandIds.h>

namespace chip::app::Clusters::Groups::Commands {

#define GROUP_REQUEST(name) \
	namespace name { \
	struct DecodableType { \
		static constexpr ClusterId GetClusterId() { return Groups::Id; } \
		static constexpr CommandId GetCommandId() { return name::Id; } \
		GroupId groupID = 0; \
	}; \
	}

GROUP_REQUEST(AddGroup)
GROUP_REQUEST(ViewGroup)
GROUP_REQUEST(GetGroupMembership)
GROUP_REQUEST(RemoveGroup)
GROUP_REQUEST(RemoveAllGroups)
GROUP_REQUEST(AddGroupIfIdentifying)
#undef GROUP_REQUEST

template <CommandId command>
struct GroupResponse {
	uint8_t status = 0;
	GroupId groupID = 0;
	void Store(chip::app::CommandHandler &handler) const
	{
		handler.responseCommand = command;
		handler.responseStatus = status;
		handler.responseGroup = groupID;
	}
};

namespace AddGroupResponse { using Type = GroupResponse<Id>; }
namespace ViewGroupResponse { using Type = GroupResponse<Id>; }
namespace RemoveGroupResponse { using Type = GroupResponse<Id>; }

namespace GetGroupMembershipResponse {
struct Type {
	DataModel::Nullable<uint8_t> capacity;
	DataModel::List<const GroupId> groupList;
	void Store(chip::app::CommandHandler &handler) const
	{
		handler.responseCommand = Id;
		handler.capacityIsNull = capacity.isNull;
		handler.capacity = capacity.value;
		handler.groupCount = groupList.size;
	}
};
}

} // namespace chip::app::Clusters::Groups::Commands
