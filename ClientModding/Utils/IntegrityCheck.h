#pragma once

#include <windows.h>
#include <cstdint>
#include <cstring>

namespace IntegrityCheck
{
	static uintptr_t g_textBase = 0;
	static size_t    g_textSize = 0;
	static uint32_t  g_baseline = 0;

	static uint32_t HashFNV1a(const uint8_t* data, size_t len)
	{
		uint32_t hash = 0x811C9DC5u;
		for (size_t i = 0; i < len; ++i)
		{
			hash ^= data[i];
			hash *= 0x01000193u;
		}
		return hash;
	}

	static bool CaptureBaseline(HMODULE hMod)
	{
		auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(hMod);
		if (dos->e_magic != IMAGE_DOS_SIGNATURE)
			return false;

		auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(
			reinterpret_cast<uint8_t*>(hMod) + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE)
			return false;

		auto* section = IMAGE_FIRST_SECTION(nt);
		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
		{
			if (memcmp(section[i].Name, ".text", 5) == 0)
			{
				g_textBase = reinterpret_cast<uintptr_t>(hMod) + section[i].VirtualAddress;
				g_textSize = section[i].Misc.VirtualSize;
				g_baseline = HashFNV1a(
					reinterpret_cast<const uint8_t*>(g_textBase), g_textSize);
				return true;
			}
		}
		return false;
	}

	static bool Verify()
	{
		if (!g_textBase || !g_textSize)
			return true;

		uint32_t current = HashFNV1a(
			reinterpret_cast<const uint8_t*>(g_textBase), g_textSize);

		if (current != g_baseline)
		{
			ExitProcess(0);
			return false;
		}
		return true;
	}
}
