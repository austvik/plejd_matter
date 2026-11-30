#pragma once

#include <stddef.h>
#include <stdint.h>

#include <lib/core/CHIPError.h>
#include <lib/core/DataModelTypes.h>
#include <protocols/interaction_model/StatusCode.h>

namespace chip {

template <typename T>
constexpr T MakeOptional(T value) { return value; }

template <typename T>
constexpr auto to_underlying(T value)
{
	using Underlying = __underlying_type(T);
	return static_cast<Underlying>(value);
}

namespace app {

struct ConcreteCommandPath {
	EndpointId mEndpointId;
	ClusterId mClusterId;
	CommandId mCommandId;
};

class CommandHandler {
public:
	using Status = Protocols::InteractionModel::Status;

	template <typename T>
	void AddResponse(const ConcreteCommandPath &path, const T &response)
	{
		++responseCount;
		responsePath = path;
		response.Store(*this);
	}

	void AddStatus(const ConcreteCommandPath &path, Status value)
	{
		++statusCount;
		responsePath = path;
		status = value;
	}

	unsigned responseCount = 0;
	unsigned statusCount = 0;
	ConcreteCommandPath responsePath{};
	Status status = Status::Success;
	CommandId responseCommand = 0;
	uint8_t responseStatus = 0;
	GroupId responseGroup = 0;
	bool capacityIsNull = true;
	uint8_t capacity = 0;
	size_t groupCount = 0;
};

class CommandHandlerInterface {
public:
	struct HandlerContext {
		CommandHandler &mCommandHandler;
		const ConcreteCommandPath &mRequestPath;
		const void *payload;
		bool decodeOk = true;
		bool mCommandHandled = false;
	};

	CommandHandlerInterface(EndpointId endpoint, ClusterId cluster)
		: mEndpoint(endpoint), mCluster(cluster) {}
	virtual ~CommandHandlerInterface() = default;
	virtual void InvokeCommand(HandlerContext &ctx) = 0;

	bool Matches(EndpointId endpoint, ClusterId cluster) const
	{
		return mEndpoint == endpoint && mCluster == cluster;
	}

protected:
	template <typename Request, typename Callback>
	void HandleCommand(HandlerContext &ctx, Callback callback)
	{
		if (ctx.mCommandHandled || ctx.mRequestPath.mClusterId != Request::GetClusterId() ||
		    ctx.mRequestPath.mCommandId != Request::GetCommandId()) {
			return;
		}
		ctx.mCommandHandled = true;
		if (!ctx.decodeOk) {
			ctx.mCommandHandler.AddStatus(ctx.mRequestPath,
						      Protocols::InteractionModel::Status::InvalidCommand);
			return;
		}
		callback(ctx, *static_cast<const Request *>(ctx.payload));
	}

private:
	EndpointId mEndpoint;
	ClusterId mCluster;
};

namespace DataModel {
template <typename T> struct List { size_t size = 0; };
template <typename T> struct Nullable {
	bool isNull = true;
	T value{};
	void SetNonNull(T v) { isNull = false; value = v; }
};
}

} // namespace app
} // namespace chip
