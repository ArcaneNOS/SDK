#pragma once
#include "PatternEntry.h"
#include "../MemoryHelper/PatternScan.h"
#include <cstdint>
#include <Windows.h>

class Resolver
{
public:
	static inline void* ResolveBytePattern(const PatternDef& def, uint32_t startOverride = 0)
	{
		return PatternScan(def.bytes, def.mask, def.offset, startOverride);
	}

	static inline uintptr_t ApplyDeref(uintptr_t addr, uint8_t depth)
	{
		for (uint8_t i = 0; i < depth; i++)
		{
			if (addr == 0 || IsBadReadPtr((void*)addr, sizeof(uintptr_t)))
				return 0;
			addr = *(uintptr_t*)addr;
		}
		return addr;
	}
};
