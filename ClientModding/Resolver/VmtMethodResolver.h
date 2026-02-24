#pragma once
#include "../Api/DelphiClasses/ClassSearcher.h"
#include <cstdint>

// ============================================================================
// Resolves hook points by VMT method index + offset from method start.
// More stable than byte patterns: VMT layout changes less often than
// instruction sequences within methods.
//
// Delphi 32-bit VMT layout:
//   VMT + 0x00 : first user virtual method (index 0)
//   VMT + 0x04 : second method (index 1)
//   ...
// ============================================================================

class VmtMethodResolver
{
public:
	// Get the address of a virtual method by class name and VMT index.
	static uintptr_t GetMethodAddress(const char* className, uint16_t vmtIndex)
	{
		const auto& info = ClassSearcher::GetClassInfoFromName(className);
		uintptr_t vmt = info.GetVTable();
		if (vmt == 0)
			return 0;

		uintptr_t slot = vmt + vmtIndex * sizeof(uintptr_t);
		if (IsBadReadPtr(reinterpret_cast<void*>(slot), sizeof(uintptr_t)))
			return 0;

		return *reinterpret_cast<uintptr_t*>(slot);
	}

	// Resolve a hook point: method address + offset.
	static uintptr_t ResolveHookPoint(const char* className, uint16_t vmtIndex, int32_t offset)
	{
		uintptr_t method = GetMethodAddress(className, vmtIndex);
		return method ? method + offset : 0;
	}
};
