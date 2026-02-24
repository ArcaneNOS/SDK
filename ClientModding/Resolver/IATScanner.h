#pragma once
#include <cstdint>
#include <vector>
#include <Windows.h>
#include <Psapi.h>
#include "../Utils/Logger.h"

// ============================================================================
// Walks PE import descriptors to find IAT slots and their xrefs in code.
// Used to locate packet send/recv wrappers by tracing from WinSock imports.
// ============================================================================

class IATScanner
{
public:
	// Find the address of the IAT slot for a given DLL + function name.
	// Returns the address of the IAT entry (not the value it contains).
	static uintptr_t FindIATSlot(const char* dllName, const char* funcName)
	{
		HMODULE hModule = GetModuleHandle(nullptr);
		if (!hModule)
			return 0;

		auto base = reinterpret_cast<uintptr_t>(hModule);
		auto dosHeader = reinterpret_cast<PIMAGE_DOS_HEADER>(hModule);
		auto ntHeaders = reinterpret_cast<PIMAGE_NT_HEADERS>(base + dosHeader->e_lfanew);

		auto& importDir = ntHeaders->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
		if (importDir.VirtualAddress == 0)
			return 0;

		auto importDesc = reinterpret_cast<PIMAGE_IMPORT_DESCRIPTOR>(base + importDir.VirtualAddress);

		for (; importDesc->Name != 0; importDesc++)
		{
			auto currentDll = reinterpret_cast<const char*>(base + importDesc->Name);
			if (_stricmp(currentDll, dllName) != 0)
				continue;

			auto thunkOrig = reinterpret_cast<PIMAGE_THUNK_DATA>(
				base + (importDesc->OriginalFirstThunk ? importDesc->OriginalFirstThunk : importDesc->FirstThunk));
			auto thunkIAT = reinterpret_cast<PIMAGE_THUNK_DATA>(base + importDesc->FirstThunk);

			for (; thunkOrig->u1.AddressOfData != 0; thunkOrig++, thunkIAT++)
			{
				if (thunkOrig->u1.Ordinal & IMAGE_ORDINAL_FLAG)
					continue;

				auto importByName = reinterpret_cast<PIMAGE_IMPORT_BY_NAME>(
					base + thunkOrig->u1.AddressOfData);

				if (strcmp(importByName->Name, funcName) == 0)
					return reinterpret_cast<uintptr_t>(&thunkIAT->u1.Function);
			}
		}

		return 0;
	}

	// Scan the .text section for CALL [iatSlot] (FF 15) and JMP [iatSlot] (FF 25)
	// instructions referencing the given IAT slot address.
	static std::vector<uintptr_t> FindXrefsToIAT(uintptr_t iatSlotAddr)
	{
		std::vector<uintptr_t> results;

		if (iatSlotAddr == 0)
			return results;

		HMODULE hModule = GetModuleHandle(nullptr);
		if (!hModule)
			return results;

		auto base = reinterpret_cast<uintptr_t>(hModule);
		auto dosHeader = reinterpret_cast<PIMAGE_DOS_HEADER>(hModule);
		auto ntHeaders = reinterpret_cast<PIMAGE_NT_HEADERS>(base + dosHeader->e_lfanew);

		auto section = IMAGE_FIRST_SECTION(ntHeaders);
		uint16_t sectionCount = ntHeaders->FileHeader.NumberOfSections;

		for (uint16_t i = 0; i < sectionCount; i++, section++)
		{
			// Only scan executable sections
			if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE))
				continue;

			uintptr_t secStart = base + section->VirtualAddress;
			uintptr_t secEnd = secStart + section->Misc.VirtualSize;

			for (uintptr_t addr = secStart; addr + 6 <= secEnd; addr++)
			{
				uint8_t b0 = *reinterpret_cast<uint8_t*>(addr);
				uint8_t b1 = *reinterpret_cast<uint8_t*>(addr + 1);

				// FF 15 xx xx xx xx = CALL [imm32]
				// FF 25 xx xx xx xx = JMP  [imm32]
				if (b0 == 0xFF && (b1 == 0x15 || b1 == 0x25))
				{
					uint32_t operand = *reinterpret_cast<uint32_t*>(addr + 2);
					if (operand == static_cast<uint32_t>(iatSlotAddr))
						results.push_back(addr);
				}
			}
		}

		return results;
	}

	// Walk backwards from a code address to find the function prologue.
	// Looks for common Delphi/x86 prologue patterns:
	//   55 8B EC       push ebp; mov ebp, esp
	//   53              push ebx (standalone function start)
	//   55 8B EC 83     push ebp; mov ebp, esp; sub esp/add esp
	static uintptr_t FindFunctionStart(uintptr_t codeAddr, uint32_t maxSearchBack = 0x1000)
	{
		if (codeAddr == 0)
			return 0;

		uintptr_t minAddr = (codeAddr > maxSearchBack) ? (codeAddr - maxSearchBack) : 0;

		for (uintptr_t addr = codeAddr - 1; addr >= minAddr; addr--)
		{
			if (IsBadReadPtr(reinterpret_cast<void*>(addr), 3))
				break;

			uint8_t b0 = *reinterpret_cast<uint8_t*>(addr);
			uint8_t b1 = *reinterpret_cast<uint8_t*>(addr + 1);
			uint8_t b2 = *reinterpret_cast<uint8_t*>(addr + 2);

			// push ebp; mov ebp, esp
			if (b0 == 0x55 && b1 == 0x8B && b2 == 0xEC)
				return addr;

			// Check for ret/int3 boundary (previous function end)
			// then the next non-padding byte is our function start
			if (b0 == 0xC3 || b0 == 0xC2 || b0 == 0xCC)
			{
				uintptr_t candidate = addr + 1;
				// Skip alignment padding (CC or 90)
				while (candidate < codeAddr)
				{
					uint8_t pad = *reinterpret_cast<uint8_t*>(candidate);
					if (pad != 0xCC && pad != 0x90)
						break;
					candidate++;
				}
				if (candidate < codeAddr)
					return candidate;
			}
		}

		return 0;
	}
};
