#pragma once

#include "Logger.h"

#include <cstddef>
#include <cstdint>
#include <Windows.h>

class GameModalOverlay
{
public:
	static void Show(int layer = 500, uint8_t red = 0x30, uint8_t green = 0x20, uint8_t blue = 0x00, uint8_t alpha = 0x3F)
	{
		auto& api = getApi();
		if (!api.isValid())
			return;

		// Copy everything to plain locals so the __asm block never
		// accesses through the C++ reference (MSVC inline asm may use
		// a scratch register for the indirection, clobbering values
		// we already set up in eax/ecx/edx).
		const uintptr_t fnMakeColor = api.makeColorFn;
		const uintptr_t fnShow = api.showFn;
		const uintptr_t slotPtr = reinterpret_cast<uintptr_t>(api.overlaySlot);
		const int layerLocal = layer;
		const int alphaLocal = alpha;
		const uint8_t redLocal = red;
		const uint8_t greenLocal = green;
		const uint8_t blueLocal = blue;

		__try
		{
			// Delphi register calling convention (confirmed via Ghidra):
			//   makeColor(al=blue, dl=green, cl=red, [stack]=alpha) -> ret 4
			//   show(eax=slot, edx=color, ecx=layer, [stk+0]=byte, [stk+4]=dword) -> ret 8
			// The two push 0 before makeColor are pre-pushed stack params for show;
			// makeColor's ret 4 cleans only its own alpha param, leaving those for show.
			__asm
			{
				push esi
				push 0              // show stack param2 (dword, obj->0x7C)
				push 0              // show stack param1 (byte param)
				mov eax, alphaLocal
				push eax            // makeColor stack param (alpha) - cleaned by ret 4
				xor eax, eax
				mov al, blueLocal
				mov cl, redLocal
				mov dl, greenLocal
				mov esi, fnMakeColor
				call esi            // -> ret 4; stack now has show's 2 params
				mov edx, eax        // edx = packed color
				mov eax, slotPtr    // eax = overlay slot pointer
				mov ecx, layerLocal // ecx = layer
				mov esi, fnShow
				call esi            // -> ret 8; cleans show's 2 stack params
				pop esi
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Logger::Error("GameModalOverlay: exception while calling show");
		}
	}

	static void Hide()
	{
		auto& api = getApi();
		if (!api.isValid())
			return;

		const uintptr_t fnHide = api.hideFn;
		const uintptr_t slotPtr = reinterpret_cast<uintptr_t>(api.overlaySlot);

		__try
		{
			// hide(eax=slot, edx=state) -> ret 0  (plain ret, no stack params)
			__asm
			{
				push esi
				mov eax, slotPtr
				xor edx, edx
				mov esi, fnHide
				call esi
				pop esi
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Logger::Error("GameModalOverlay: exception while calling hide");
		}
	}

private:
	struct AddressRange
	{
		uintptr_t start{ 0 };
		uintptr_t end{ 0 };
	};

	struct OverlayApi
	{
		uintptr_t makeColorFn{ 0 };
		uintptr_t showFn{ 0 };
		uintptr_t hideFn{ 0 };
		int* overlaySlot{ nullptr };
		uintptr_t showSite{ 0 };
		uintptr_t hideSite{ 0 };
		bool resolved{ false };

		bool isValid() const
		{
			return makeColorFn != 0 && showFn != 0 && hideFn != 0 && overlaySlot != nullptr;
		}
	};

	static bool isInRange(const AddressRange& range, uintptr_t addr, uintptr_t size = 1)
	{
		if (range.start == 0 || range.end <= range.start || addr < range.start)
			return false;
		const uintptr_t end = addr + size;
		return end >= addr && end <= range.end;
	}

	static uintptr_t absDistance(uintptr_t a, uintptr_t b)
	{
		return (a >= b) ? (a - b) : (b - a);
	}

	static uintptr_t decodeRelativeCallTarget(const uint8_t* callOp)
	{
		if (callOp == nullptr || callOp[0] != 0xE8)
			return 0;
		const int32_t rel = *reinterpret_cast<const int32_t*>(callOp + 1);
		const uintptr_t next = reinterpret_cast<uintptr_t>(callOp + 5);
		return next + static_cast<intptr_t>(rel);
	}

	static bool getModuleAndCodeRange(AddressRange& module, AddressRange& code)
	{
		HMODULE hModule = GetModuleHandle(nullptr);
		if (hModule == nullptr)
			return false;

		const auto base = reinterpret_cast<uintptr_t>(hModule);
		const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(hModule);
		if (dos->e_magic != IMAGE_DOS_SIGNATURE)
			return false;

		const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE)
			return false;

		module.start = base;
		module.end = base + nt->OptionalHeader.SizeOfImage;

		const auto* sections = IMAGE_FIRST_SECTION(nt);
		for (uint16_t i = 0; i < nt->FileHeader.NumberOfSections; i++)
		{
			const auto& s = sections[i];
			if ((s.Characteristics & IMAGE_SCN_CNT_CODE) == 0)
				continue;

			const uintptr_t secStart = base + s.VirtualAddress;
			const uintptr_t secSize = (s.Misc.VirtualSize != 0) ? s.Misc.VirtualSize : s.SizeOfRawData;
			const uintptr_t secEnd = secStart + secSize;

			if (code.start == 0 || secStart < code.start)
				code.start = secStart;
			if (secEnd > code.end)
				code.end = secEnd;
		}

		return code.start != 0 && code.end > code.start;
	}

	static const uint8_t* findMaskedPattern(const AddressRange& range, const uint8_t* pattern, const char* mask)
	{
		if (range.start == 0 || range.end <= range.start || pattern == nullptr || mask == nullptr)
			return nullptr;

		std::size_t patternLen = 0;
		while (mask[patternLen] != '\0')
			patternLen++;

		if (patternLen == 0)
			return nullptr;

		const auto* bytes = reinterpret_cast<const uint8_t*>(range.start);
		const std::size_t rangeSize = static_cast<std::size_t>(range.end - range.start);
		if (rangeSize < patternLen)
			return nullptr;

		for (std::size_t i = 0; i <= rangeSize - patternLen; i++)
		{
			bool matched = true;
			for (std::size_t j = 0; j < patternLen; j++)
			{
				if (mask[j] != '?' && bytes[i + j] != pattern[j])
				{
					matched = false;
					break;
				}
			}

			if (matched)
				return bytes + i;
		}

		return nullptr;
	}

	static bool looksLikeMakeColorFn(uintptr_t fn)
	{
		if (fn == 0 || IsBadReadPtr(reinterpret_cast<void*>(fn), 6))
			return false;
		const auto* b = reinterpret_cast<const uint8_t*>(fn);
		return b[0] == 0x55 && b[1] == 0x8B && b[2] == 0xEC && b[3] == 0x51;
	}

	static bool looksLikeShowFn(uintptr_t fn)
	{
		if (fn == 0 || IsBadReadPtr(reinterpret_cast<void*>(fn), 8))
			return false;
		const auto* b = reinterpret_cast<const uint8_t*>(fn);
		return b[0] == 0x55 && b[1] == 0x8B && b[2] == 0xEC &&
			b[3] == 0x51 && b[4] == 0x53 && b[5] == 0x56;
	}

	static bool looksLikeHideFn(uintptr_t fn)
	{
		if (fn == 0 || IsBadReadPtr(reinterpret_cast<void*>(fn), 6))
			return false;
		const auto* b = reinterpret_cast<const uint8_t*>(fn);
		return b[0] == 0x53 && b[1] == 0x8B && b[2] == 0xD8 && b[3] == 0x83 && b[4] == 0x3B;
	}

	static bool resolve(OverlayApi& api)
	{
		if (api.resolved)
			return api.isValid();

		AddressRange module{};
		AddressRange code{};
		if (!getModuleAndCodeRange(module, code))
		{
			api.resolved = true;
			Logger::Error("GameModalOverlay: failed to read module layout");
			return false;
		}

		// NPC overlay show sequence in game code:
		// push 0 / push 0 / push 0x3F / mov cl,0x30 / mov dl,0x20 / xor eax,eax / call makeColor
		// mov edx,eax / mov eax,slot / mov ecx,500 / call show
		static const uint8_t kShowPattern[] = {
			0x6A, 0x00, 0x6A, 0x00, 0x6A, 0x3F, 0xB1, 0x30, 0xB2, 0x20, 0x33, 0xC0, 0xE8,
			0x00, 0x00, 0x00, 0x00, 0x8B, 0xD0, 0xB8, 0x00, 0x00, 0x00, 0x00, 0xB9, 0xF4, 0x01, 0x00, 0x00, 0xE8,
			0x00, 0x00, 0x00, 0x00
		};
		static const char* kShowMask = "xxxxxxxxxxxxx????xxx????xxxxxx????";

		const auto* showBytes = findMaskedPattern(code, kShowPattern, kShowMask);
		if (showBytes == nullptr)
		{
			api.resolved = true;
			Logger::Error("GameModalOverlay: NPC show pattern not found");
			return false;
		}

		const uintptr_t makeColorFn = decodeRelativeCallTarget(showBytes + 12);
		const uintptr_t showFn = decodeRelativeCallTarget(showBytes + 29);
		const uintptr_t slotImm = static_cast<uintptr_t>(*reinterpret_cast<const uint32_t*>(showBytes + 20));

		if (!isInRange(code, makeColorFn) || !looksLikeMakeColorFn(makeColorFn) ||
			!isInRange(code, showFn) || !looksLikeShowFn(showFn) ||
			!isInRange(module, slotImm, sizeof(int)) || IsBadReadPtr(reinterpret_cast<void*>(slotImm), sizeof(int)))
		{
			api.resolved = true;
			Logger::Error(
				"GameModalOverlay: invalid show decode (site=%p makeColor=%p show=%p slot=%p)",
				reinterpret_cast<const void*>(showBytes),
				reinterpret_cast<const void*>(makeColorFn),
				reinterpret_cast<const void*>(showFn),
				reinterpret_cast<const void*>(slotImm));
			return false;
		}

		// Hide sequence:
		// mov eax,slot / xor edx,edx / call hide
		const auto* codeBytes = reinterpret_cast<const uint8_t*>(code.start);
		const std::size_t codeSize = static_cast<std::size_t>(code.end - code.start);
		uintptr_t hideFn = 0;
		uintptr_t hideSite = 0;
		uintptr_t bestDistance = static_cast<uintptr_t>(-1);

		for (std::size_t i = 0; i + 12 <= codeSize; i++)
		{
			if (codeBytes[i] != 0xB8 || codeBytes[i + 5] != 0x33 || codeBytes[i + 6] != 0xD2 || codeBytes[i + 7] != 0xE8)
				continue;

			const uintptr_t candidateSlot = static_cast<uintptr_t>(*reinterpret_cast<const uint32_t*>(codeBytes + i + 1));
			if (candidateSlot != slotImm)
				continue;

			const uintptr_t candidateFn = decodeRelativeCallTarget(codeBytes + i + 7);
			if (!isInRange(code, candidateFn) || !looksLikeHideFn(candidateFn))
				continue;

			const uintptr_t site = code.start + i;
			const uintptr_t distance = absDistance(site, reinterpret_cast<uintptr_t>(showBytes));
			if (distance < bestDistance)
			{
				bestDistance = distance;
				hideFn = candidateFn;
				hideSite = site;
			}
		}

		api.resolved = true;
		if (hideFn == 0)
		{
			Logger::Error("GameModalOverlay: matching hide pattern not found (slot=%p)", reinterpret_cast<void*>(slotImm));
			return false;
		}

		api.makeColorFn = makeColorFn;
		api.showFn = showFn;
		api.hideFn = hideFn;
		api.overlaySlot = reinterpret_cast<int*>(slotImm);
		api.showSite = reinterpret_cast<uintptr_t>(showBytes);
		api.hideSite = hideSite;

		Logger::Log(
			"GameModalOverlay: resolved from NPC flow (showSite=%p hideSite=%p makeColor=%p show=%p hide=%p slot=%p)",
			reinterpret_cast<void*>(api.showSite),
			reinterpret_cast<void*>(api.hideSite),
			reinterpret_cast<void*>(api.makeColorFn),
			reinterpret_cast<void*>(api.showFn),
			reinterpret_cast<void*>(api.hideFn),
			reinterpret_cast<void*>(api.overlaySlot));
		return true;
	}

	static OverlayApi& getApi()
	{
		static OverlayApi api{};
		resolve(api);
		return api;
	}
};
