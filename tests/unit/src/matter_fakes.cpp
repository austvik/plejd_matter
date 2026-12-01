#include <stdlib.h>

#include "matter_fakes.h"

namespace {
bool failAlloc;
int liveAllocations;
} // namespace

namespace chip {
namespace Platform {

void *MemoryAlloc(size_t size)
{
	if (failAlloc) {
		return nullptr;
	}
	liveAllocations++;
	return malloc(size);
}

void *MemoryCalloc(size_t count, size_t size)
{
	if (failAlloc) {
		return nullptr;
	}
	void *memory = calloc(count, size);
	if (memory != nullptr) {
		liveAllocations++;
	}
	return memory;
}

void MemoryFree(void *ptr)
{
	if (ptr != nullptr) {
		liveAllocations--;
		free(ptr);
	}
}

} // namespace Platform
} // namespace chip

namespace PlejdMatter {

EmberAfEndpointType bridgedLightEndpoint;
EmberAfEndpointType bridgedDimmableLightEndpoint;
EmberAfEndpointType bridgedTunableWhiteLightEndpoint;
EmberAfEndpointType bridgedSceneEndpoint;
EmberAfEndpointType bridgedThermostatEndpoint;
EmberAfEndpointType bridgedOccupancyEndpoint;

const size_t kLightDataVersionSize = 4;
const size_t kDimmableLightDataVersionSize = 5;
const size_t kTunableWhiteLightDataVersionSize = 6;
const size_t kThermostatDataVersionSize = 7;
const size_t kSceneDataVersionSize = 8;
const size_t kOccupancyDataVersionSize = 9;

} // namespace PlejdMatter

void matter_fake_reset(void)
{
	failAlloc = false;
	liveAllocations = 0;
}

void matter_fake_fail_alloc(bool fail)
{
	failAlloc = fail;
}

int matter_fake_live_allocations(void)
{
	return liveAllocations;
}
