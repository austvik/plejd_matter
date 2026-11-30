#pragma once

#include <stddef.h>

namespace chip {
namespace Platform {

void *MemoryAlloc(size_t size);
void MemoryFree(void *ptr);

} // namespace Platform
} // namespace chip
