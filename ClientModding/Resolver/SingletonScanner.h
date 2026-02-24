#pragma once
#include <cstdint>
#include <Windows.h>
#include <Psapi.h>
#include "../Utils/Logger.h"

// ============================================================================
// Scans the .data/.bss sections for global variables pointing to objects
// whose vTable matches a known VMT address from ClassSearcher.
// ============================================================================

class SingletonScanner
{
public:
	// Find the address of the global variable G in .data that ultimately
	// points to an object with the given VMT.
	// indirection=1: *G = instance, instance.vTable == vmt
	// indirection=2: *G = ptr, *ptr = instance, instance.vTable == vmt
	static uintptr_t FindGlobalForVmt(uintptr_t vmt, uint8_t indirection)
	{
		if (vmt == 0 || indirection == 0)
			return 0;

		HMODULE hModule = GetModuleHandle(nullptr);
		if (!hModule)
			return 0;

		auto dosHeader = reinterpret_cast<PIMAGE_DOS_HEADER>(hModule);
		auto ntHeaders = reinterpret_cast<PIMAGE_NT_HEADERS>(
			reinterpret_cast<uintptr_t>(hModule) + dosHeader->e_lfanew);

		auto section = IMAGE_FIRST_SECTION(ntHeaders);
		uint16_t sectionCount = ntHeaders->FileHeader.NumberOfSections;
		uintptr_t base = reinterpret_cast<uintptr_t>(hModule);

		for (uint16_t i = 0; i < sectionCount; i++, section++)
		{
			// Only scan writable, non-executable sections (.data, .bss)
			if (!(section->Characteristics & IMAGE_SCN_MEM_WRITE))
				continue;
			if (section->Characteristics & IMAGE_SCN_MEM_EXECUTE)
				continue;

			uintptr_t secStart = base + section->VirtualAddress;
			uintptr_t secEnd = secStart + section->Misc.VirtualSize;

			// Align to DWORD boundary
			secStart = (secStart + 3) & ~3;

			uintptr_t result = ScanSection(secStart, secEnd, vmt, indirection);
			if (result != 0)
				return result;
		}

		return 0;
	}

private:
	static uintptr_t ScanSection(uintptr_t start, uintptr_t end, uintptr_t vmt, uint8_t indirection)
	{
		for (uintptr_t addr = start; addr + sizeof(uintptr_t) <= end; addr += sizeof(uintptr_t))
		{
			uintptr_t ptr = addr;

			bool valid = true;
			for (uint8_t level = 0; level < indirection; level++)
			{
				if (IsBadReadPtr(reinterpret_cast<void*>(ptr), sizeof(uintptr_t)))
				{
					valid = false;
					break;
				}
				ptr = *reinterpret_cast<uintptr_t*>(ptr);
				if (ptr == 0)
				{
					valid = false;
					break;
				}
			}

			if (!valid)
				continue;

			// ptr should now be the instance - check its vTable (first DWORD)
			if (IsBadReadPtr(reinterpret_cast<void*>(ptr), sizeof(uintptr_t)))
				continue;

			uintptr_t instanceVmt = *reinterpret_cast<uintptr_t*>(ptr);
			if (instanceVmt == vmt)
				return addr;
		}

		return 0;
	}
};
