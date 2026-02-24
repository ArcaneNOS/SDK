#pragma once
#include "AddressId.h"
#include <cstdint>

struct PatternDef {
	const char* bytes;
	const char* mask;
	uint32_t offset;
	AddressId startAfter;  // AddressId::_COUNT means no dependency
};

struct PatternRegistryEntry {
	AddressId id;
	const char* name;
	bool required;
	PatternDef pattern;
	uint8_t derefDepth;    // 0=raw, 1=*(T*), 2=**(T**), 3=***(T***)
};
