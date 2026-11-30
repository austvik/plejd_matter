#pragma once

#include <stddef.h>

inline void *operator new(size_t, void *memory) noexcept { return memory; }

namespace chip {
namespace Platform {

void *MemoryAlloc(size_t size);
void MemoryFree(void *ptr);

template <typename T>
T *New(const T &value)
{
	void *memory = MemoryAlloc(sizeof(T));
	return memory == nullptr ? nullptr : new (memory) T(value);
}

template <typename T>
void Delete(T *ptr)
{
	if (ptr != nullptr) {
		ptr->~T();
		MemoryFree(ptr);
	}
}

} // namespace Platform
} // namespace chip
