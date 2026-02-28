// This file contains inline __asm blocks (Delphi register-convention calls).
// Disable whole-program optimisation for this TU to prevent LTCG ICEs.
#pragma optimize("", off)

#include "ArkWidget.h"

#include "Api/DelphiClasses/ClassSearcher.h"
#include "Api/DelphiClasses/TEWGraphicButtonWidget.h"
#include "Api/Properties/Logical/String.h"
#include "MemoryHelper/HwndGetter.h"
#include "Utils/GameModalOverlay.h"
#include "Utils/Logger.h"

#include <Windows.h>
#include <string>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cstdlib>
#include <fstream>
#include <cctype>
#include <sstream>
#include <vector>

namespace
{
	ArkWidget* gArkWidgetInstance = nullptr;
	constexpr int kArkConfigResourceId = 101;
	constexpr int kMaxConfiguredUpgrade = 15;

	const wchar_t* safeWideText(const wchar_t* text)
	{
		if (text == nullptr || IsBadReadPtr(text, sizeof(wchar_t)))
			return L"(null)";
		return text;
	}

	std::string safeAnsiPreview(const char* text, size_t maxLen = 96)
	{
		if (text == nullptr || IsBadReadPtr(text, 1))
			return "(null)";

		std::string out;
		out.reserve(maxLen + 3);
		for (size_t i = 0; i < maxLen; ++i)
		{
			if (IsBadReadPtr(text + i, 1))
			{
				out += "...";
				break;
			}
			const unsigned char ch = static_cast<unsigned char>(text[i]);
			if (ch == 0)
				break;
			out.push_back(std::isprint(ch) ? static_cast<char>(ch) : '.');
		}
		return out;
	}

	std::string trimAscii(std::string value)
	{
		const char* ws = " \t\r\n";
		const size_t begin = value.find_first_not_of(ws);
		if (begin == std::string::npos)
			return "";
		const size_t end = value.find_last_not_of(ws);
		return value.substr(begin, end - begin + 1);
	}

	void setDirectChildrenVisible(TLBSWidget* parent, bool visible) noexcept
	{
		if (parent == nullptr)
			return;

		TLBSWidgetList children = parent->getChildren();
		for (uint32_t i = 0; i < children.size(); ++i)
		{
			TLBSWidget* child = children.getItem(static_cast<int>(i));
			if (child != nullptr)
				child->setVisible(visible);
		}
	}

	TLBSWidget* findFirstWidgetByVtableRecursive(TLBSWidget* root, uint32_t vtable) noexcept
	{
		if (root == nullptr)
			return nullptr;

		if (root->getVTable() == vtable)
			return root;

		TLBSWidgetList children = root->getChildren();
		for (uint32_t i = 0; i < children.size(); ++i)
		{
			TLBSWidget* child = children.getItem(static_cast<int>(i));
			if (child == nullptr)
				continue;

			TLBSWidget* found = findFirstWidgetByVtableRecursive(child, vtable);
			if (found != nullptr)
				return found;
		}

		return nullptr;
	}

	void collectWidgetsByVtableRecursive(TLBSWidget* root, uint32_t vtable, std::vector<TLBSWidget*>& out) noexcept
	{
		if (root == nullptr)
			return;

		if (root->getVTable() == vtable)
			out.push_back(root);

		TLBSWidgetList children = root->getChildren();
		for (uint32_t i = 0; i < children.size(); ++i)
		{
			TLBSWidget* child = children.getItem(static_cast<int>(i));
			if (child != nullptr)
				collectWidgetsByVtableRecursive(child, vtable, out);
		}
	}

	void copyIconVisualStyle(TNTIconWidget* dst, TNTIconWidget* src) noexcept
	{
		if (dst == nullptr || src == nullptr)
			return;

		// Copy TEWControlWidget image setup (sheet + views pointer) from native widget.
		dst->setImageData(src->getImageData());

		// Mirror visual flags used by native icon widgets (without touching callbacks/item payload).
		auto* d = reinterpret_cast<uint8_t*>(dst);
		auto* s = reinterpret_cast<uint8_t*>(src);
		*reinterpret_cast<Bgra*>(d + 0x41) = *reinterpret_cast<Bgra*>(s + 0x41); // widgetBgra
		d[0x78] = s[0x78]; // showEdgesInblue
		d[0x8C] = s[0x8C]; // keepTransparency
		d[0x8D] = s[0x8D]; // resized
		d[0xA8] = s[0xA8]; // imageIf
		d[0xA9] = s[0xA9]; // edge/filter flags
		d[0xAA] = s[0xAA];
		d[0xAB] = s[0xAB];
	}

	// --- Diagnostic Delphi callbacks for the equipment drop slot ---
	// Delphi method pointer convention: EAX = context, EDX = sender.
	// These naked thunks convert to __cdecl so we can call Logger safely.

	// Delphi drop callback: the caller may pass additional args on the stack.
	// We log register params (EAX=ctx, EDX=sender) plus inspect the stack
	// for extra args to determine the correct cleanup (ret N).
	//
	// Probing approach: save ESP on entry, log stack slots, and try ret 4
	// (the most common Delphi event convention with one stack arg).

	static void __cdecl onDropImpl(void* ctx, void* sender,
		uint32_t retAddr, uint32_t stk0, uint32_t stk1, uint32_t stk2) noexcept
	{
		Logger::Log(
			"ArkWidget: DROP cb ctx=%p sender=%p retAddr=%08X stk[0]=%08X stk[1]=%08X stk[2]=%08X",
			ctx, sender, retAddr, stk0, stk1, stk2);

		if (gArkWidgetInstance == nullptr || sender == nullptr)
			return;

		// The sender is the inventory icon widget being dragged onto our slot.
		auto* senderWidget = reinterpret_cast<TNTIconWidget*>(sender);
		IconProperties* srcIcon = senderWidget->getIconProperties();
		if (srcIcon == nullptr)
		{
			Logger::Log("ArkWidget: DROP sender has no icon — ignoring");
			return;
		}

		// Read item info for logging
		const auto* raw = reinterpret_cast<const uint8_t*>(srcIcon);
		const int16_t vnum = *reinterpret_cast<const int16_t*>(raw + 0x0C);
		const int8_t upgrade = *reinterpret_cast<const int8_t*>(raw + 0x23);
		const int8_t rarity = *reinterpret_cast<const int8_t*>(raw + 0x22);
		Logger::Log("ArkWidget: DROP item vnum=%d upgrade=%d rarity=%d",
			static_cast<int>(vnum), static_cast<int>(upgrade), static_cast<int>(rarity));

		// Get our equipment slot
		TNTIconWidget* equipSlot = gArkWidgetInstance->GetMainSlot(0);
		if (equipSlot == nullptr)
		{
			Logger::Log("ArkWidget: DROP equip slot is null — ignoring");
			return;
		}

		// Deep-copy the sender's IconProperties so our slot gets a fully populated icon
		// (including ItemDataProperties*, image data, etc.) rather than a minimal stub.
		auto* newIcon = new IconProperties();
		std::memcpy(newIcon, srcIcon, sizeof(IconProperties));
		equipSlot->setIconProperties(newIcon);

		Logger::Log("ArkWidget: DROP icon copied to equipment slot successfully");
	}

	static __declspec(naked) void onDropThunk() noexcept
	{
		__asm
		{
			// On entry: EAX=ctx, EDX=sender, [ESP]=retAddr, [ESP+4..]=stack args
			// Push everything so onDropImpl can inspect the full stack layout
			push [esp+12]   // stk2
			push [esp+12]   // stk1 (shifted by our push)
			push [esp+12]   // stk0 (shifted by 2 pushes)
			push [esp+12]   // retAddr (shifted by 3 pushes)
			push edx        // sender
			push eax        // ctx
			call onDropImpl
			add esp, 24     // clean 6 args
			ret 4            // clean one stack param (Delphi stdcall convention)
		}
	}

	static void __cdecl onClickImpl(void* ctx, void* sender) noexcept
	{
		Logger::Log("ArkWidget: CLICK callback fired ctx=%p sender=%p", ctx, sender);
	}

	static __declspec(naked) void onClickThunk() noexcept
	{
		__asm
		{
			push edx
			push eax
			call onClickImpl
			add esp, 8
			ret
		}
	}

	// Native TNTDragIconWidget constructor (Delphi register calling convention).
	//
	// The Ghidra DB may be from a different binary build than the running game.
	// Instead of hardcoding the constructor address, we find it dynamically by
	// scanning call sites.  Delphi emits:
	//     MOV EAX, [vmtSelfPtrAddr]    ; A1 <addr32>  — load class reference
	//     CALL ctorAddr                ; E8 <rel32>   — call constructor
	// vmtSelfPtrAddr = ClassSearcher::GetAddressPtrVTable("TNTDragIconWidget").
	//
	// We pass ECX=0 (null parent) because our C++ TEWCustomPanelWidget uses a
	// C++ children list, not a native Delphi TList.  Every ctor in the chain
	// null-checks the parent before accessing it.

	// Populated by findNativeDragIconCtor().  Non-const so it has an address
	// for indirect CALL in the naked asm thunk.
	static uintptr_t sFnTNTDragIconWidgetCtor = 0;

	// Find the constructor at runtime by scanning for call sites that load the
	// TNTDragIconWidget class reference.  Separated from the SEH caller to
	// avoid C2712 (can't use __try with C++ objects needing unwinding).
	static uintptr_t findNativeDragIconCtor() noexcept
	{
		const auto& ci = ClassSearcher::GetClassInfoFromName("TNTDragIconWidget");
		const uintptr_t classRefAddr = ci.GetAddressPtrVTable();
		if (classRefAddr == 0)
		{
			Logger::Error("ArkWidget: no class ref address for TNTDragIconWidget");
			return 0;
		}

		MODULEINFO mInfo{};
		HMODULE hExe = GetModuleHandle(nullptr);
		if (!hExe || !GetModuleInformation(GetCurrentProcess(), hExe, &mInfo, sizeof(mInfo)))
		{
			Logger::Error("ArkWidget: GetModuleInformation failed");
			return 0;
		}

		const auto* base = static_cast<const uint8_t*>(mInfo.lpBaseOfDll);
		const size_t size = mInfo.SizeOfImage;

		// Pattern: A1 <classRefAddr_LE>  (MOV EAX, [classRefAddr])
		uint8_t pat[5];
		pat[0] = 0xA1;
		std::memcpy(&pat[1], &classRefAddr, 4);

		for (size_t i = 0; i + 10 <= size; ++i)
		{
			if (std::memcmp(base + i, pat, 5) != 0)
				continue;

			// Found MOV EAX,[classRefAddr].  Look for E8 (CALL rel32) within
			// the next 12 bytes (gap for MOV DL / MOV ECX between).
			for (size_t j = 5; j <= 12 && i + j + 5 <= size; ++j)
			{
				if (base[i + j] != 0xE8)
					continue;

				int32_t rel;
				std::memcpy(&rel, &base[i + j + 1], 4);
				uintptr_t target = reinterpret_cast<uintptr_t>(&base[i + j]) + 5 + rel;

				// Sanity: target must be within the module
				uintptr_t modBase = reinterpret_cast<uintptr_t>(base);
				if (target < modBase || target >= modBase + size)
					continue;

				Logger::Log(
					"ArkWidget: found ctor @%08X (callsite @%08X classRef @%08X)",
					target, reinterpret_cast<uintptr_t>(&base[i + j]), classRefAddr);

				// Dump first 8 bytes at ctor entry for verification
				const auto* p = reinterpret_cast<const uint8_t*>(target);
				Logger::Log(
					"ArkWidget: ctor prologue: %02X %02X %02X %02X %02X %02X %02X %02X",
					p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);

				return target;
			}
		}

		Logger::Error("ArkWidget: scan found no TNTDragIconWidget ctor (classRefAddr=%08X)", classRefAddr);
		return 0;
	}

	// Pure asm thunk — calls the Delphi constructor with DL=1 (full alloc + init).
	// No MSVC prologue/epilogue/SEH, so no interference with the Delphi ctor's own SEH.
	static __declspec(naked) TNTDragIconWidget* __cdecl rawDelphiCtorCall(void* /*klass*/) noexcept
	{
		__asm
		{
			mov eax, [esp+4]                  // EAX = klass (class reference)
			xor edx, edx
			mov dl, 1                         // DL  = 1  (allocate new instance)
			xor ecx, ecx                      // ECX = 0  (null parent)
			call [sFnTNTDragIconWidgetCtor]    // Delphi register-call ctor
			ret                               // EAX = new instance
		}
	}

	// VEH crash logger — fires before SEH, logs the exception address, then continues.
	static LONG CALLBACK ctorCrashLogger(EXCEPTION_POINTERS* ep) noexcept
	{
		if (ep && ep->ExceptionRecord && ep->ContextRecord)
		{
			Logger::Error(
				"ArkWidget VEH: code=0x%08X addr=%p EAX=%08X EBX=%08X ECX=%08X EDX=%08X ESI=%08X EDI=%08X EBP=%08X ESP=%08X",
				ep->ExceptionRecord->ExceptionCode,
				ep->ExceptionRecord->ExceptionAddress,
				ep->ContextRecord->Eax, ep->ContextRecord->Ebx,
				ep->ContextRecord->Ecx, ep->ContextRecord->Edx,
				ep->ContextRecord->Esi, ep->ContextRecord->Edi,
				ep->ContextRecord->Ebp, ep->ContextRecord->Esp);
		}
		return EXCEPTION_CONTINUE_SEARCH;
	}

	// Resolve VMT and ctor address.  Separated from the __try function to
	// avoid C2712 (ClassInfo contains std::string which needs unwinding).
	static uintptr_t resolveNativeDragIconVmt() noexcept
	{
		const auto& ci = ClassSearcher::GetClassInfoFromName("TNTDragIconWidget");
		return ci.GetVTable();
	}

	static void ensureCtorResolved() noexcept
	{
		if (sFnTNTDragIconWidgetCtor == 0)
			sFnTNTDragIconWidgetCtor = findNativeDragIconCtor();
	}

	static __declspec(noinline) TNTDragIconWidget* delphiCreateNativeDragIconWidget() noexcept
	{
		// --- Resolve VMT (class reference) ---
		uintptr_t vmtPtr = resolveNativeDragIconVmt();
		if (vmtPtr == 0)
		{
			Logger::Error("ArkWidget: ClassSearcher has no VMT for TNTDragIconWidget");
			return nullptr;
		}

		// --- Find constructor address (once) ---
		ensureCtorResolved();
		if (sFnTNTDragIconWidgetCtor == 0)
			return nullptr;

		void* klass = reinterpret_cast<void*>(vmtPtr);
		Logger::Log("ArkWidget: native ctor calling rawDelphiCtorCall klass=%p ctor=%08X",
			klass, sFnTNTDragIconWidgetCtor);

		PVOID veh = AddVectoredExceptionHandler(1, ctorCrashLogger);

		TNTDragIconWidget* result = nullptr;
		__try
		{
			result = rawDelphiCtorCall(klass);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Logger::Error("ArkWidget: native ctor crashed (klass=%p ctor=%08X)", klass, sFnTNTDragIconWidgetCtor);
			result = nullptr;
		}

		if (veh) RemoveVectoredExceptionHandler(veh);

		if (result != nullptr)
			Logger::Log("ArkWidget: native TNTDragIconWidget constructed at %p", result);

		return result;
	}

	int clampInt(int value, int minValue, int maxValue)
	{
		if (value < minValue)
			return minValue;
		if (value > maxValue)
			return maxValue;
		return value;
	}

	int16_t clampVnum(int value)
	{
		return static_cast<int16_t>(clampInt(value, 0, 0x7FFF));
	}

	HMODULE getCurrentModuleHandle()
	{
		HMODULE module = nullptr;
		if (!GetModuleHandleExA(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(&getCurrentModuleHandle),
			&module))
			return nullptr;
		return module;
	}

	bool loadEmbeddedArkConfig(std::string& output)
	{
		__try
		{
			HMODULE module = getCurrentModuleHandle();
			if (module == nullptr)
				return false;

			HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(kArkConfigResourceId), RT_RCDATA);
			if (resource == nullptr)
				return false;

			const DWORD size = SizeofResource(module, resource);
			if (size == 0 || size > 1024 * 1024)
				return false;

			HGLOBAL loaded = LoadResource(module, resource);
			if (loaded == nullptr)
				return false;

			const void* data = LockResource(loaded);
			if (data == nullptr)
				return false;

			output.assign(reinterpret_cast<const char*>(data), reinterpret_cast<const char*>(data) + size);
			return true;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return false;
		}
	}

	bool readTextFileUtf8OrAnsi(const std::string& path, std::string& output)
	{
		output.clear();
		std::ifstream file(path, std::ios::binary);
		if (!file.is_open())
			return false;

		file.seekg(0, std::ios::end);
		const std::streamoff size = file.tellg();
		if (size <= 0 || size > static_cast<std::streamoff>(1024 * 1024))
			return false;
		file.seekg(0, std::ios::beg);

		output.resize(static_cast<size_t>(size));
		file.read(&output[0], size);
		if (!file.good() && !file.eof())
			return false;

		// Strip UTF-8 BOM if present.
		if (output.size() >= 3 &&
			static_cast<unsigned char>(output[0]) == 0xEF &&
			static_cast<unsigned char>(output[1]) == 0xBB &&
			static_cast<unsigned char>(output[2]) == 0xBF)
		{
			output.erase(0, 3);
		}
		return true;
	}

	bool loadExternalArkConfig(std::string& output, std::string* sourcePath = nullptr)
	{
		char modulePath[MAX_PATH] = {};
		const HMODULE module = getCurrentModuleHandle();
		if (module == nullptr || GetModuleFileNameA(module, modulePath, MAX_PATH) == 0)
			return false;

		// Resolve module directory.
		char* slash = std::strrchr(modulePath, '\\');
		if (slash != nullptr)
			*(slash + 1) = '\0';

		std::vector<std::string> candidates;
		candidates.emplace_back(std::string(modulePath) + "ArkWidgetUpgradeConfig.ini");

		char cwd[MAX_PATH] = {};
		if (GetCurrentDirectoryA(MAX_PATH, cwd) != 0)
		{
			candidates.emplace_back(std::string(cwd) + "\\ArkWidgetUpgradeConfig.ini");
			candidates.emplace_back(std::string(cwd) + "\\ClientModding\\ArkWidgetUpgradeConfig.ini");
		}

		for (const auto& candidate : candidates)
		{
			if (!readTextFileUtf8OrAnsi(candidate, output))
				continue;
			if (sourcePath != nullptr)
				*sourcePath = candidate;
			return true;
		}
		return false;
	}

	using IniValues = std::unordered_map<std::string, std::unordered_map<std::string, int>>;

	bool parseArkConfigText(const std::string& text, IniValues& outValues)
	{
		outValues.clear();
		std::istringstream stream(text);
		std::string line;
		std::string section = "default";

		while (std::getline(stream, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();

			line = trimAscii(line);
			if (line.empty() || line[0] == ';' || line[0] == '#')
				continue;

			if (line.front() == '[' && line.back() == ']')
			{
				section = trimAscii(line.substr(1, line.size() - 2));
				continue;
			}

			const size_t eq = line.find('=');
			if (eq == std::string::npos)
				continue;

			std::string key = trimAscii(line.substr(0, eq));
			std::string valueStr = trimAscii(line.substr(eq + 1));
			const size_t commentPos = valueStr.find(';');
			if (commentPos != std::string::npos)
				valueStr = trimAscii(valueStr.substr(0, commentPos));

			if (key.empty() || valueStr.empty())
				continue;

			char* endPtr = nullptr;
			const long parsed = std::strtol(valueStr.c_str(), &endPtr, 10);
			if (endPtr == valueStr.c_str() || *endPtr != '\0')
				continue;

			outValues[section][key] = static_cast<int>(parsed);
		}

		return !outValues.empty();
	}

	int getIniInt(const IniValues& values, const char* section, const char* key, int defaultValue)
	{
		const auto itSection = values.find(section);
		if (itSection == values.end())
			return defaultValue;
		const auto itKey = itSection->second.find(key);
		if (itKey == itSection->second.end())
			return defaultValue;
		return itKey->second;
	}

	std::wstring formatRateLine(const wchar_t* label, int perMille)
	{
		wchar_t buffer[64] = { 0 };
		if (perMille % 10 == 0)
			swprintf(buffer, 64, L"%ls : %d%%", label, perMille / 10);
		else
			swprintf(buffer, 64, L"%ls : %.1f%%", label, static_cast<double>(perMille) / 10.0);
		return std::wstring(buffer);
	}

	void __fastcall onArkWidgetCloseClicked()
	{
		if (gArkWidgetInstance != nullptr)
			gArkWidgetInstance->Hide();
	}

	void __fastcall onArkWidgetReinforceClicked()
	{
		if (gArkWidgetInstance != nullptr)
			gArkWidgetInstance->Reinforce();
	}

	// Calls the game's item-database lookup (FUN_004d26e8, Delphi register conv: EAX=db EDX=vnum).
	// Returns the raw item prototype pointer for the given vnum, or nullptr if not found.
	// The prototype layout starts with a 4-byte id, then fields matching ItemDataProperties:
	//   +0x4a = item type (uint16), +0x5c = item sub-type (uint16), +0x38 = name (char*).
	void* getItemPrototype(uint32_t vnum) noexcept
	{
		static constexpr uintptr_t kItemDBGlobal = 0x00787a34; // *(void**) here = item list object
		static constexpr uintptr_t kFnGetProto   = 0x004d26e8; // FUN_004d26e8

		if (vnum == 0)
			return nullptr;

		void* itemDB = *reinterpret_cast<void**>(kItemDBGlobal);
		if (itemDB == nullptr || IsBadReadPtr(itemDB, 4))
			return nullptr;

		void* result = nullptr;
		__try
		{
			uintptr_t fn = kFnGetProto;
			__asm
			{
				push ebx
				push esi
				push edi
				mov eax, itemDB
				mov edx, vnum
				call fn
				mov result, eax
				pop edi
				pop esi
				pop ebx
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = nullptr;
		}
		return result;
	}

	constexpr uintptr_t kItemProtoNotFound = 0x00781890;

	bool isValidItemPrototype(void* proto) noexcept
	{
		if (proto == nullptr)
			return false;
		const uintptr_t p = reinterpret_cast<uintptr_t>(proto);
		if (p == kItemProtoNotFound)
			return false;
		return !IsBadReadPtr(proto, 0x60);
	}

	uint16_t getItemImageIdFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return 0;
		uint16_t result = 0;
		__try
		{
			result = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x48);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = 0;
		}
		return result;
	}

	uint16_t getItemTypeRawFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return 0;
		uint16_t result = 0;
		__try
		{
			result = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x4A);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = 0;
		}
		return result;
	}

	uint16_t getItemSubTypeFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return 0;
		uint16_t result = 0;
		__try
		{
			result = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x5C);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = 0;
		}
		return result;
	}

	int32_t getItemRuntimeIdFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return -1;
		int32_t result = -1;
		__try
		{
			result = *reinterpret_cast<const int32_t*>(proto);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = -1;
		}
		return result;
	}

	const char* getItemNamePtrFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return nullptr;
		const char* result = nullptr;
		__try
		{
			result = *reinterpret_cast<const char* const*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x38);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = nullptr;
		}
		return result;
	}

	void logMaterialProtoSnapshot(
		const char* phase,
		int index,
		uint32_t configuredId,
		uint32_t resolvedVnum,
		void* proto) noexcept
	{
		const int32_t runtimeId = getItemRuntimeIdFromProto(proto);
		const uint16_t imageId = getItemImageIdFromProto(proto);
		const uint16_t itemType = getItemTypeRawFromProto(proto);
		const uint16_t subType = getItemSubTypeFromProto(proto);
		const std::string name = safeAnsiPreview(getItemNamePtrFromProto(proto));

		Logger::Log(
			"ArkWidget: %s material[%d] configured=%u resolved=%u proto=%p id=%d imageId=%u type=%u subType=%u name='%s'",
			phase,
			index,
			configuredId,
			resolvedVnum,
			proto,
			runtimeId,
			imageId,
			itemType,
			subType,
			name.c_str());
	}

	void logMaterialIconSnapshot(const char* phase, int index, IconProperties* icon) noexcept
	{
		if (icon == nullptr)
		{
			Logger::Log("ArkWidget: %s material[%d] icon=null", phase, index);
			return;
		}

		const auto* raw = reinterpret_cast<const uint8_t*>(icon);
		void* itemProp = nullptr;
		int16_t imageId = 0;
		int8_t type = 0;
		int8_t rarity = 0;
		int16_t upgrade16 = 0;
		__try
		{
			itemProp = *reinterpret_cast<void* const*>(raw + 0x08);
			imageId = *reinterpret_cast<const int16_t*>(raw + 0x0C);
			type = *reinterpret_cast<const int8_t*>(raw + 0x10);
			rarity = *reinterpret_cast<const int8_t*>(raw + 0x1C);
			upgrade16 = *reinterpret_cast<const int16_t*>(raw + 0x1E);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Logger::Error("ArkWidget: %s material[%d] icon=%p payload read exception", phase, index, icon);
			return;
		}

		Logger::Log(
			"ArkWidget: %s material[%d] icon=%p itemProp=%p imageId=%d type=%d rarity=%d upgrade=%d",
			phase,
			index,
			icon,
			itemProp,
			static_cast<int>(imageId),
			static_cast<int>(type),
			static_cast<int>(rarity),
			static_cast<int>(upgrade16));

		if (isValidItemPrototype(itemProp))
		{
			logMaterialProtoSnapshot(
				"icon-itemProp",
				index,
				static_cast<uint32_t>(imageId),
				static_cast<uint32_t>(getItemRuntimeIdFromProto(itemProp)),
				itemProp);
		}
	}

	void logEInfoLookupSnapshot(uint32_t vnum, void* proto, uint16_t itemType) noexcept
	{
		const std::string name = safeAnsiPreview(getItemNamePtrFromProto(proto));
		Logger::Log(
			"ArkWidget: showEInfoPanel vnum=%u proto=%p id=%d imageId=%u type=%u name='%s'",
			vnum,
			proto,
			getItemRuntimeIdFromProto(proto),
			getItemImageIdFromProto(proto),
			itemType,
			name.c_str());
	}

	// Some configs/users provide an image id while game APIs expect an item vnum.
	// Resolve configured id -> best matching item vnum by imageId when needed.
	uint32_t resolveConfiguredMaterialToVnum(uint32_t configuredId) noexcept
	{
		static std::unordered_map<uint32_t, uint32_t> cache;

		if (configuredId == 0)
			return 0;

		const auto it = cache.find(configuredId);
		if (it != cache.end())
			return it->second;

		uint32_t resolved = configuredId;
		void* directProto = getItemPrototype(configuredId);
		if (!isValidItemPrototype(directProto) || getItemImageIdFromProto(directProto) != configuredId)
		{
			uint32_t firstMatch = 0;
			for (uint32_t v = 1; v <= 0x7FFF; ++v)
			{
				void* proto = getItemPrototype(v);
				if (!isValidItemPrototype(proto))
					continue;
				if (getItemImageIdFromProto(proto) != configuredId)
					continue;

				firstMatch = v;
				break;
			}
			if (firstMatch != 0)
				resolved = firstMatch;
		}

		cache[configuredId] = resolved;
		if (resolved != configuredId)
			Logger::Log("ArkWidget: resolved configured material id %u -> item vnum %u",
				configuredId, resolved);
		return resolved;
	}

	// Build/refresh a widget icon payload via the game's native path (FUN_004ce8b0).
	// This updates all tooltip-relevant fields, not only image id.
	static __declspec(noinline) IconProperties* delphiBuildWidgetIconPayload(
		TNTIconWidget* widget,
		void* itemProto) noexcept
	{
		static constexpr uintptr_t kIconBuilderGlobal = 0x004cbc98;
		static constexpr uintptr_t kFnBuildIconPayload = 0x004ce8b0;

		if (widget == nullptr || itemProto == nullptr)
			return nullptr;

		IconProperties* result = nullptr;
		__try
		{
			int slotImageFieldAddr = reinterpret_cast<int>(reinterpret_cast<uint8_t*>(widget) + 0xB0);
			int builderSelf = *reinterpret_cast<int*>(kIconBuilderGlobal);
			const uint16_t imageId = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(itemProto) + 0x4A);
			const int16_t itemSubType = *reinterpret_cast<const int16_t*>(
				reinterpret_cast<const uint8_t*>(itemProto) + 0x5C);
			uintptr_t fn = kFnBuildIconPayload;

			// Native widget code mirrors subtype at widget+0xB6 before building the payload.
			*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(widget) + 0xB6) = itemSubType;

			__asm
			{
				push ebx
				push esi
				push edi
				push imageId
				mov eax, builderSelf
				mov edx, slotImageFieldAddr
				mov ecx, itemProto
				call fn
				pop edi
				pop esi
				pop ebx
			}

			result = *reinterpret_cast<IconProperties**>(slotImageFieldAddr);
			if (result != nullptr)
				*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(result) + 0x20) = -1;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = nullptr;
		}
		return result;
	}

	static IconProperties* buildMaterialIconFromVnum(
		TNTIconWidget* widget,
		uint32_t vnum,
		uint32_t* resolvedVnumOut = nullptr,
		void** resolvedProtoOut = nullptr) noexcept
	{
		if (widget == nullptr || vnum == 0)
			return nullptr;

		const uint32_t resolvedVnum = resolveConfiguredMaterialToVnum(vnum);
		if (resolvedVnumOut != nullptr)
			*resolvedVnumOut = resolvedVnum;

		void* proto = getItemPrototype(resolvedVnum);
		if (resolvedProtoOut != nullptr)
			*resolvedProtoOut = proto;
		if (!isValidItemPrototype(proto))
			return nullptr;

		IconProperties* icon = delphiBuildWidgetIconPayload(widget, proto);
		// Preserve configured icon id even when we resolved via image-id -> vnum mapping.
		if (icon != nullptr && resolvedVnum != vnum)
			icon->setImageId(static_cast<int16_t>(vnum));
		return icon;
	}

	// Reads the item type field (proto+0x4a) from a prototype returned by getItemPrototype.
	// Lives in its own function so __try/__except doesn't conflict with C++ objects in callers.
	uint16_t getItemTypeFromProto(void* proto) noexcept
	{
		if (proto == nullptr)
			return 10;
		uint16_t result = 10;
		__try
		{
			result = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x4a);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = 10;
		}
		return result;
	}

	// Delphi register-convention helpers (noinline = no SEH in these frames).
	// MSVC prohibits inline __asm inside __try blocks with LTCG; extract calls here.

	// SetField(self, index, str): EAX=self, EDX=index, ECX=AnsiString char*
	// vtable+0x20 is the SetField slot (confirmed from FUN_004db4a8 disasm).
	static __declspec(noinline) void delphiSetField(int fieldSetter, int index, const char* str) noexcept
	{
		int vtable = *reinterpret_cast<int*>(fieldSetter);
		uintptr_t fn = *reinterpret_cast<uintptr_t*>(vtable + 0x20);
		__asm {
			push ebx
			push esi
			push edi
			mov eax, fieldSetter
			mov edx, index
			mov ecx, str
			call fn
			pop edi
			pop esi
			pop ebx
		}
	}

	// GetCount(self): EAX=self -> EAX=count
	// vtable+0x14 is used by FUN_004db4a8 to size/trim command fields.
	static __declspec(noinline) int delphiGetFieldCount(int fieldSetter) noexcept
	{
		int vtable = *reinterpret_cast<int*>(fieldSetter);
		uintptr_t fn = *reinterpret_cast<uintptr_t*>(vtable + 0x14);
		int result = 0;
		__asm {
			push ebx
			push esi
			push edi
			mov eax, fieldSetter
			call fn
			mov result, eax
			pop edi
			pop esi
			pop ebx
		}
		return result;
	}

	// DeleteField(self, index): EAX=self, EDX=index
	// vtable+0x48 is used by FUN_004db4a8 to clear stale trailing fields.
	static __declspec(noinline) void delphiDeleteField(int fieldSetter, int index) noexcept
	{
		int vtable = *reinterpret_cast<int*>(fieldSetter);
		uintptr_t fn = *reinterpret_cast<uintptr_t*>(vtable + 0x48);
		__asm {
			push ebx
			push esi
			push edi
			mov eax, fieldSetter
			mov edx, index
			call fn
			pop edi
			pop esi
			pop ebx
		}
	}

	// Calls FUN_0071346c (the e_info display handler) with the fieldSetter.
	// FUN_0071346c parses field 0 as TYPE and routes to FUN_0075beac (equip)
	// or FUN_0074a008 (other). Downstream readers fetch VNUM from field 1.
	// param_1 (EAX) is not used by FUN_0071346c; EDX = fieldSetter.
	static __declspec(noinline) void delphiCallEInfoHandler(int fieldSetter) noexcept
	{
		uintptr_t fn = 0x0071346c;
		__asm {
			push ebx
			push esi
			push edi
			xor eax, eax
			mov edx, fieldSetter
			call fn
			pop edi
			pop esi
			pop ebx
		}
	}

	// Shows the game's full item detail panel for a given vnum.
	//
	// Expected field layout for FUN_0071346c/FUN_0075aa58:
	//   field 0 = TYPE
	//   field 1 = VNUM
	// Any stale trailing fields must be removed, otherwise old tooltip state leaks in.
	void showEInfoPanel(uint32_t vnum) noexcept
	{
		static constexpr uintptr_t kOuterMgrPtr = 0x0078964c;

		if (vnum == 0)
			return;

		void*    proto    = getItemPrototype(vnum);
		uint16_t itemType = getItemTypeFromProto(proto);
		logEInfoLookupSnapshot(vnum, proto, itemType);

		// Build type string
		char typeStr[8] = {}; int typeLen = 0;
		{
			uint32_t t = itemType;
			if (t == 0) { typeStr[typeLen++] = '0'; }
			else { char tmp[8]; int n = 0; while (t) { tmp[n++] = static_cast<char>('0' + t % 10); t /= 10; } for (int j = n - 1; j >= 0; --j) typeStr[typeLen++] = tmp[j]; }
		}

		// Build vnum string
		char vnumStr[8] = {}; int vnumLen = 0;
		{
			uint32_t v = vnum;
			if (v == 0) { vnumStr[vnumLen++] = '0'; }
			else { char tmp[8]; int n = 0; while (v) { tmp[n++] = static_cast<char>('0' + v % 10); v /= 10; } for (int j = n - 1; j >= 0; --j) vnumStr[vnumLen++] = tmp[j]; }
		}

		// Delphi 7 AnsiString layout: [refcount=-1][length][data+NUL]
		char typeBuf[24] = {};
		*reinterpret_cast<int32_t*>(typeBuf) = -1;
		*reinterpret_cast<int32_t*>(typeBuf + 4) = typeLen;
		char* typeData = typeBuf + 8;
		for (int i = 0; i <= typeLen; ++i)
			typeData[i] = typeStr[i];

		char vnumBuf[24] = {};
		*reinterpret_cast<int32_t*>(vnumBuf) = -1;
		*reinterpret_cast<int32_t*>(vnumBuf + 4) = vnumLen;
		char* vnumData = vnumBuf + 8;
		for (int i = 0; i <= vnumLen; ++i)
			vnumData[i] = vnumStr[i];

		__try
		{
			int outerMgr = *reinterpret_cast<int*>(kOuterMgrPtr);
			if (outerMgr == 0) return;

			int innerMgr = *reinterpret_cast<int*>(outerMgr + 0x34);
			if (innerMgr == 0) return;

			int fieldSetter = *reinterpret_cast<int*>(innerMgr + 8);
			if (fieldSetter == 0) return;

			delphiSetField(fieldSetter, 0, typeData);
			delphiSetField(fieldSetter, 1, vnumData);

			// Keep the argument list clean so stale values from previous e_info usage
			// cannot override text/details for the current vnum.
			int fieldCount = delphiGetFieldCount(fieldSetter);
			while (fieldCount > 2)
			{
				--fieldCount;
				delphiDeleteField(fieldSetter, fieldCount);
			}

			delphiCallEInfoHandler(fieldSetter);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Logger::Error("ArkWidget: showEInfoPanel exception (vnum=%u)", vnum);
		}
	}

}

bool ArkWidget::Initialize(TLBSWidget* Parent, PacketManager* packetMng)
{
	if (initialized)
		return true;
	if (Parent == nullptr)
		return false;

	rootParent = Parent;
	this->packetMng = packetMng;
	gArkWidgetInstance = this;
	loadUpgradeProfiles();

	initialized = createUpgradeWidget();
	if (!initialized)
		Logger::Error("ArkWidget: failed to create custom upgrade widget");
	else
		Logger::Log("ArkWidget initialized (widget=%p parent=%p)", upgradeWidget, Parent);

	return initialized;
}

void ArkWidget::Show(ArkWidgetType type)
{
	if (!initialized || upgradeWidget == nullptr || !isValidType(type))
	{
		Logger::Error(
			"ArkWidget show rejected (initialized=%d widget=%p type=%d)",
			initialized ? 1 : 0,
			upgradeWidget,
			static_cast<int>(type));
		return;
	}

	loadUpgradeProfiles();
	currentType = type;
	currentReq = getStaticRequirements(type);
	currentEquipmentUpgrade = 0;
	applyUpgradeProfile(currentEquipmentUpgrade);
	materialsApplied = false;

	if (modalInputBlocker != nullptr)
	{
		if (rootParent != nullptr)
			modalInputBlocker->setWidgetSize(
				static_cast<int16_t>(rootParent->getWidth()),
				static_cast<int16_t>(rootParent->getHeight()));
		modalInputBlocker->setVisible(true);
	}

	showGameModalOverlay();

	if (rootParent != nullptr)
	{
		rootParent->removeWidget(upgradeWidget);
		rootParent->addWidget(upgradeWidget);
	}
	upgradeWidget->setVisible(true);
	setDirectChildrenVisible(upgradeWidget, true);
	if (reinforceLabel != nullptr)
		reinforceLabel->setVisible(true); // grandchild — must be shown explicitly
	refreshTitle();

	// Clear all slot icons so the window opens empty
	for (int i = 0; i < cachedMainSlotCount; ++i)
	{
		if (cachedMainSlots[i] != nullptr)
			cachedMainSlots[i]->setIconProperties(nullptr);
	}

	// Clear material labels
	for (int i = 0; i < 3; i++)
	{
		if (materialLabels[i] != nullptr)
			materialLabels[i]->setText((new WString(L""))->get());
	}

	showInventory();
	applyNativeSlotVisualStyleFromInventory();
	configureEquipmentDropSlot();
	observeEquipmentSlotIconChange("show");
	centerWidgets();

	Logger::Log("ArkWidget shown (type=%d)", static_cast<int>(type));
}

void ArkWidget::Hide()
{
	hideGameModalOverlay();
	hideInventory();
	previousEquipmentSlotIcon = nullptr;
	hasObservedEquipmentSlotIcon = false;
	materialsApplied = false;

	if (modalInputBlocker != nullptr)
		modalInputBlocker->setVisible(false);

	if (upgradeWidget != nullptr)
	{
		for (int i = 0; i < cachedMainSlotCount; ++i)
		{
			if (cachedMainSlots[i] != nullptr)
				cachedMainSlots[i]->setIconProperties(nullptr);
		}
		setDirectChildrenVisible(upgradeWidget, false);
		if (reinforceLabel != nullptr)
			reinforceLabel->setVisible(false); // grandchild — must be hidden explicitly
		upgradeWidget->setVisible(false);
	}
	invalidateMaterialIconCache();
}

bool ArkWidget::IsVisible() const
{
	return upgradeWidget != nullptr && upgradeWidget->isVisible();
}

void ArkWidget::SetRequirements(const UpgradeRequirements& req)
{
	currentReq = req;
	updateDisplay();
}

void ArkWidget::Reinforce()
{
	observeEquipmentSlotIconChange("reinforce-click");

	Logger::Log(
		"ArkWidget reinforce click: type=%d gold=%d cella=%d gem=%d success=%d fixed=%d fail=%d",
		static_cast<int>(currentType),
		currentReq.gold,
		currentReq.cella,
		currentReq.gem,
		currentReq.successRate,
		currentReq.fixedRate,
		currentReq.failRate);
}

void ArkWidget::Tick()
{
	if (!initialized || upgradeWidget == nullptr || !upgradeWidget->isVisible())
		return;

	observeEquipmentSlotIconChange("tick");

	// Right-click detection on material slots
	const bool isRightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
	if (isRightDown && !wasRightMouseDown && materialsApplied && cachedMainSlotCount >= 4)
	{
		POINT cursorPos;
		if (GetCursorPos(&cursorPos))
		{
			HWND gameWnd = getHwnd();
			if (gameWnd != nullptr && ScreenToClient(gameWnd, &cursorPos))
			{
				Border upgradeBorder = upgradeWidget->getBorder();
				for (int i = 0; i < 3; i++)
				{
					int slotIdx = i + 1;
					if (cachedMainSlots[slotIdx] == nullptr || materialData[i].vnum == 0)
						continue;

					Border slotBorder = cachedMainSlots[slotIdx]->getBorder();
					int absLeft = upgradeBorder.topLeftX + slotBorder.topLeftX;
					int absTop = upgradeBorder.topLeftY + slotBorder.topLeftY;
					int absRight = upgradeBorder.topLeftX + slotBorder.botRightX;
					int absBottom = upgradeBorder.topLeftY + slotBorder.botRightY;

					if (cursorPos.x >= absLeft && cursorPos.x <= absRight &&
						cursorPos.y >= absTop && cursorPos.y <= absBottom)
					{
						const uint32_t configuredId = static_cast<uint32_t>(materialData[i].vnum);
						const uint32_t resolvedVnum = resolveConfiguredMaterialToVnum(configuredId);
						Logger::Log("ArkWidget: right-click material[%d] configured=%u resolved=%u",
							i, configuredId, resolvedVnum);
						showEInfoPanel(resolvedVnum);
						break;
					}
				}
			}
		}
	}
	wasRightMouseDown = isRightDown;
}

void ArkWidget::SetMainSlotItem(int slotIndex, int16_t vnum, int8_t upgrade, int8_t rarity)
{
	if (slotIndex < 0 || slotIndex >= cachedMainSlotCount)
		return;
	auto* slot = cachedMainSlots[slotIndex];
	if (slot == nullptr)
		return;

	if (slotIndex == 0)
	{
		currentEquipmentUpgrade = static_cast<int>(upgrade);
		applyUpgradeProfile(currentEquipmentUpgrade);
	}

	auto* icon = new IconProperties();
	std::memset(icon, 0, sizeof(IconProperties));
	icon->setImageId(vnum);
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x0E) = -1;
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x20) = -1;
	*reinterpret_cast<int8_t*>(reinterpret_cast<uint8_t*>(icon) + 0x1C) = rarity;
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x1E) = upgrade;
	slot->setIconProperties(icon);
}

void ArkWidget::ClearMainSlot(int slotIndex)
{
	if (slotIndex < 0 || slotIndex >= cachedMainSlotCount)
		return;
	if (slotIndex == 0)
	{
		currentEquipmentUpgrade = 0;
		applyUpgradeProfile(currentEquipmentUpgrade);
	}
	if (cachedMainSlots[slotIndex] != nullptr)
		cachedMainSlots[slotIndex]->setIconProperties(nullptr);
}

TNTIconWidget* ArkWidget::GetMainSlot(int slotIndex) const
{
	if (slotIndex < 0 || slotIndex >= cachedMainSlotCount)
		return nullptr;
	return cachedMainSlots[slotIndex];
}

void ArkWidget::SetMaterialSlot(int index, int16_t vnum, int baseQuantity)
{
	if (index < 0 || index >= 3)
		return;

	materialData[index].vnum = vnum;
	materialData[index].baseQuantity = baseQuantity;
	invalidateMaterialIconCache();

	// If an item is already in the equipment slot, apply the icon immediately
	if (cachedMainSlotCount > 0 && cachedMainSlots[0] != nullptr
		&& cachedMainSlots[0]->getIconProperties() != nullptr)
	{
		int slotIdx = index + 1;
		if (slotIdx < cachedMainSlotCount && cachedMainSlots[slotIdx] != nullptr)
		{
			uint32_t resolvedVnum = 0;
			void* resolvedProto = nullptr;
			IconProperties* icon = buildMaterialIconFromVnum(
				cachedMainSlots[slotIdx],
				static_cast<uint32_t>(vnum),
				&resolvedVnum,
				&resolvedProto);
			logMaterialProtoSnapshot("set-slot", index, static_cast<uint32_t>(vnum), resolvedVnum, resolvedProto);
			if (icon != nullptr)
			{
				cachedMainSlots[slotIdx]->setIconProperties(icon);
				cachedMaterialIcons[index] = icon;
				logMaterialIconSnapshot("set-slot", index, icon);
			}

			auto* coverIcon = reinterpret_cast<TNTCoverIcon*>(cachedMainSlots[slotIdx]);
			coverIcon->setUseFilter(false);
		}
		updateMaterialQuantities();
	}
}

void ArkWidget::SetUpgradeLevel(int level)
{
	currentEquipmentUpgrade = level;
	applyUpgradeProfile(currentEquipmentUpgrade);
	if (cachedMainSlotCount > 0 && cachedMainSlots[0] != nullptr &&
		cachedMainSlots[0]->getIconProperties() != nullptr)
		applyMaterialIcons();
	updateMaterialQuantities();
}

void ArkWidget::applyMaterialIcons()
{
	for (int i = 0; i < 3; i++)
	{
		int slotIdx = i + 1;
		if (slotIdx >= cachedMainSlotCount || cachedMainSlots[slotIdx] == nullptr)
			continue;
		if (materialData[i].vnum == 0)
			continue;

		const uint32_t configuredId = static_cast<uint32_t>(materialData[i].vnum);
		uint32_t resolvedVnum = 0;
		void* resolvedProto = nullptr;

		IconProperties* icon = buildMaterialIconFromVnum(
			cachedMainSlots[slotIdx],
			configuredId,
			&resolvedVnum,
			&resolvedProto);
		logMaterialProtoSnapshot("apply", i, configuredId, resolvedVnum, resolvedProto);

		if (icon == nullptr)
		{
			Logger::Error("ArkWidget: material[%d] icon build failed (vnum=%d)", i, materialData[i].vnum);
			continue;
		}

		cachedMaterialIcons[i] = icon;
		logMaterialIconSnapshot("apply", i, cachedMaterialIcons[i]);

		Logger::Log("ArkWidget: material[%d] apply slot=%p icon=%p vnum=%d qty=%d",
			i,
			cachedMainSlots[slotIdx],
			cachedMaterialIcons[i],
			materialData[i].vnum,
			materialData[i].baseQuantity);
		cachedMainSlots[slotIdx]->setIconProperties(cachedMaterialIcons[i]);

		auto* coverIcon = reinterpret_cast<TNTCoverIcon*>(cachedMainSlots[slotIdx]);
		coverIcon->setUseFilter(false);
		cachedMainSlots[slotIdx]->setHandlingClick(true);
	}
	materialsApplied = true;
}

void ArkWidget::invalidateMaterialIconCache()
{
	for (int i = 0; i < 3; i++)
	{
		if (cachedMaterialIcons[i] == nullptr)
			continue;

		int slotIdx = i + 1;
		if (slotIdx < cachedMainSlotCount && cachedMainSlots[slotIdx] != nullptr &&
			cachedMainSlots[slotIdx]->getIconProperties() == cachedMaterialIcons[i])
			cachedMainSlots[slotIdx]->setIconProperties(nullptr);
		cachedMaterialIcons[i] = nullptr;
	}
	materialsApplied = false;
}

bool ArkWidget::loadUpgradeProfiles()
{
	IniValues iniValues{};
	std::string rawConfig{};
	std::string configSource{};
	bool hasExternalConfig = false;
	bool hasEmbeddedConfig = false;

	if (loadExternalArkConfig(rawConfig, &configSource))
	{
		hasExternalConfig = parseArkConfigText(rawConfig, iniValues);
		if (!hasExternalConfig)
			Logger::Error("ArkWidget: external config found but invalid (%s); falling back to embedded/default",
				configSource.c_str());
	}
	if (!hasExternalConfig)
	{
		rawConfig.clear();
		hasEmbeddedConfig = loadEmbeddedArkConfig(rawConfig) && parseArkConfigText(rawConfig, iniValues);
		if (hasEmbeddedConfig)
			configSource = "<embedded-resource>";
	}

	UpgradeProfile fallback{};
	fallback.valid = true;
	fallback.req = getStaticRequirements(ArkWidgetType::UpgradeEq);
	fallback.materials[0] = { 2810, 3 };
	fallback.materials[1] = { 2809, 10 };
	fallback.materials[2] = { 2004, 100 };

	defaultProfile = fallback;
	defaultProfile.req.gold = clampInt(getIniInt(iniValues, "default", "gold", fallback.req.gold), 0, 2000000000);
	defaultProfile.req.cella = clampInt(getIniInt(iniValues, "default", "cella", fallback.req.cella), 0, 2000000000);
	defaultProfile.req.gem = clampInt(getIniInt(iniValues, "default", "gem", fallback.req.gem), 0, 2000000000);
	defaultProfile.req.successRate = clampInt(getIniInt(iniValues, "default", "success", fallback.req.successRate), 0, 1000);
	defaultProfile.req.fixedRate = clampInt(getIniInt(iniValues, "default", "fixed", fallback.req.fixedRate), 0, 1000);
	defaultProfile.req.failRate = clampInt(getIniInt(iniValues, "default", "fail", fallback.req.failRate), 0, 1000);

	defaultProfile.materials[0].vnum = clampVnum(getIniInt(iniValues, "default", "material1_vnum", fallback.materials[0].vnum));
	defaultProfile.materials[0].baseQuantity = clampInt(getIniInt(iniValues, "default", "material1_amount", fallback.materials[0].baseQuantity), 0, 2000000000);
	defaultProfile.materials[1].vnum = clampVnum(getIniInt(iniValues, "default", "material2_vnum", fallback.materials[1].vnum));
	defaultProfile.materials[1].baseQuantity = clampInt(getIniInt(iniValues, "default", "material2_amount", fallback.materials[1].baseQuantity), 0, 2000000000);
	defaultProfile.materials[2].vnum = clampVnum(getIniInt(iniValues, "default", "material3_vnum", fallback.materials[2].vnum));
	defaultProfile.materials[2].baseQuantity = clampInt(getIniInt(iniValues, "default", "material3_amount", fallback.materials[2].baseQuantity), 0, 2000000000);
	hasDefaultProfile = true;

	upgradeProfiles.clear();
	for (int up = 0; up <= kMaxConfiguredUpgrade; ++up)
	{
		const std::string section = "upgrade_" + std::to_string(up);
		UpgradeProfile profile = defaultProfile;
		profile.valid = true;

		profile.req.gold = clampInt(getIniInt(iniValues, section.c_str(), "gold", defaultProfile.req.gold), 0, 2000000000);
		profile.req.cella = clampInt(getIniInt(iniValues, section.c_str(), "cella", defaultProfile.req.cella), 0, 2000000000);
		profile.req.gem = clampInt(getIniInt(iniValues, section.c_str(), "gem", defaultProfile.req.gem), 0, 2000000000);
		profile.req.successRate = clampInt(getIniInt(iniValues, section.c_str(), "success", defaultProfile.req.successRate), 0, 1000);
		profile.req.fixedRate = clampInt(getIniInt(iniValues, section.c_str(), "fixed", defaultProfile.req.fixedRate), 0, 1000);
		profile.req.failRate = clampInt(getIniInt(iniValues, section.c_str(), "fail", defaultProfile.req.failRate), 0, 1000);

		profile.materials[0].vnum = clampVnum(getIniInt(iniValues, section.c_str(), "material1_vnum", defaultProfile.materials[0].vnum));
		profile.materials[0].baseQuantity = clampInt(getIniInt(iniValues, section.c_str(), "material1_amount", defaultProfile.materials[0].baseQuantity), 0, 2000000000);
		profile.materials[1].vnum = clampVnum(getIniInt(iniValues, section.c_str(), "material2_vnum", defaultProfile.materials[1].vnum));
		profile.materials[1].baseQuantity = clampInt(getIniInt(iniValues, section.c_str(), "material2_amount", defaultProfile.materials[1].baseQuantity), 0, 2000000000);
		profile.materials[2].vnum = clampVnum(getIniInt(iniValues, section.c_str(), "material3_vnum", defaultProfile.materials[2].vnum));
		profile.materials[2].baseQuantity = clampInt(getIniInt(iniValues, section.c_str(), "material3_amount", defaultProfile.materials[2].baseQuantity), 0, 2000000000);

		upgradeProfiles[up] = profile;
	}

	if (!hasExternalConfig && !hasEmbeddedConfig)
		Logger::Error("ArkWidget: no valid external/embedded upgrade config found; using built-in defaults");

	Logger::Log(
		"ArkWidget: loaded upgrade config source='%s' ext=%d embed=%d resource=%d bytes=%d default: m1=%d x%d m2=%d x%d m3=%d x%d success=%d fixed=%d fail=%d)",
		configSource.c_str(),
		hasExternalConfig ? 1 : 0,
		hasEmbeddedConfig ? 1 : 0,
		kArkConfigResourceId,
		static_cast<int>(rawConfig.size()),
		defaultProfile.materials[0].vnum, defaultProfile.materials[0].baseQuantity,
		defaultProfile.materials[1].vnum, defaultProfile.materials[1].baseQuantity,
		defaultProfile.materials[2].vnum, defaultProfile.materials[2].baseQuantity,
		defaultProfile.req.successRate, defaultProfile.req.fixedRate, defaultProfile.req.failRate);
	return true;
}

void ArkWidget::applyUpgradeProfile(int upgrade)
{
	UpgradeProfile profile{};
	if (hasDefaultProfile)
		profile = defaultProfile;
	else
	{
		profile.valid = true;
		profile.req = getStaticRequirements(currentType);
		profile.materials[0] = { 2810, 3 };
		profile.materials[1] = { 2809, 10 };
		profile.materials[2] = { 2004, 100 };
	}

	const auto it = upgradeProfiles.find(upgrade);
	if (it != upgradeProfiles.end() && it->second.valid)
		profile = it->second;

	bool materialChanged = false;
	for (int i = 0; i < 3; ++i)
	{
		if (materialData[i].vnum != profile.materials[i].vnum ||
			materialData[i].baseQuantity != profile.materials[i].baseQuantity)
			materialChanged = true;
		materialData[i] = profile.materials[i];
	}
	if (materialChanged)
		invalidateMaterialIconCache();

	currentReq = profile.req;
	if (upgradeWidget != nullptr)
		updateDisplay();

	Logger::Log(
		"ArkWidget: applied upgrade profile +%d => m1=%d x%d m2=%d x%d m3=%d x%d success=%d fixed=%d fail=%d",
		upgrade,
		materialData[0].vnum, materialData[0].baseQuantity,
		materialData[1].vnum, materialData[1].baseQuantity,
		materialData[2].vnum, materialData[2].baseQuantity,
		currentReq.successRate, currentReq.fixedRate, currentReq.failRate);
}

int ArkWidget::readUpgradeFromIcon(const IconProperties* icon)
{
	if (icon == nullptr)
		return 0;

	// Native icon data built by FUN_004ce8b0 writes upgrade as 16-bit at +0x1E.
	// Some client paths still expose an 8-bit view at +0x23 in wrappers.
	// Prefer +0x1E when sane, fallback to +0x23.
	const auto* raw = reinterpret_cast<const uint8_t*>(icon);
	const int up16 = static_cast<int>(*reinterpret_cast<const int16_t*>(raw + 0x1E));
	if (up16 >= 0 && up16 <= kMaxConfiguredUpgrade)
		return up16;
	const int up8 = static_cast<int>(static_cast<int8_t>(*(raw + 0x23)));
	if (up8 >= 0 && up8 <= kMaxConfiguredUpgrade)
		return up8;
	return 0;
}

void ArkWidget::updateMaterialQuantities()
{
	for (int i = 0; i < 3; i++)
	{
		if (materialLabels[i] == nullptr)
			continue;

		int quantity = materialData[i].baseQuantity;
		const wchar_t* unit = (materialData[i].vnum == 1046) ? L"Gold" : L"Piece";
		wchar_t buf[64];
		swprintf(buf, 64, L"x%d %ls", quantity, unit);
		materialLabels[i]->setText((new WString(buf))->get());
	}
}

void ArkWidget::updateDisplay()
{
	if (upgradeWidget == nullptr)
		return;

	static const wchar_t* kRateLabels[3] = { L"Success", L"Level Fixed", L"Fail" };
	const int rates[3] = { currentReq.successRate, currentReq.fixedRate, currentReq.failRate };
	for (int i = 0; i < 3; ++i)
	{
		if (rateLabels[i] == nullptr)
			continue;
		const std::wstring text = formatRateLine(kRateLabels[i], rates[i]);
		rateLabels[i]->setText((new WString(text.c_str()))->get());
	}

	updateMaterialQuantities();

	Logger::Log("ArkWidget::updateDisplay: gold=%d cella=%d gem=%d success=%d fixed=%d fail=%d level=%d",
		currentReq.gold, currentReq.cella, currentReq.gem,
		currentReq.successRate, currentReq.fixedRate, currentReq.failRate,
		currentEquipmentUpgrade);
}

bool ArkWidget::createUpgradeWidget()
{
	if (upgradeWidget != nullptr)
		return true;
	if (rootParent == nullptr)
		return false;

	// --- Modal input blocker ---
	modalInputBlocker = new TEWCustomPanelWidget(
		rootParent,
		Border(0, 0, rootParent->getWidth(), rootParent->getHeight()),
		ImageData(),
		ImagePadding()
	);
	if (modalInputBlocker != nullptr)
	{
		modalInputBlocker->setVisible(false);
		modalInputBlocker->setMovable(false);
		modalInputBlocker->setLockPositionToScreen(true);
		modalInputBlocker->setLockMargin(0);
		modalInputBlocker->setHandlingClick(true);
		modalInputBlocker->setPanelFillColor(Bgra(0, 0, 0, 0));
		modalInputBlocker->setPanelBorderColor(Bgra(0, 0, 0, 0));
		rootParent->addWidget(modalInputBlocker);
	}

	upgradeWidget = new TEWCustomPanelWidget(
		rootParent,
		Border(0, 0, 331, 327),
		ImageData(1593835577, 512, 512, new PictureDisplayer({
			PictureView(59, 59, 40, 15),
			PictureView(1,  1,  58, 58),
			PictureView(59, 1,  40, 58),
			PictureView(99, 1,  14, 58),
			PictureView(99, 59, 14, 15),
			PictureView(99, 74, 14, 48),
			PictureView(59, 74, 40, 48),
			PictureView(1,  74, 58, 48),
			PictureView(1,  59, 58, 15),
		})),
		ImagePadding(58, 331 - 58 - 14, 14, 58, 327 - 58 - 48, 48)
	);
	if (upgradeWidget == nullptr)
		return false;

	upgradeWidget->setMovable(true);
	upgradeWidget->setLockPositionToScreen(true);
	upgradeWidget->setLockMargin(1);
	upgradeWidget->setHandlingClick(true);
	rootParent->addWidget(upgradeWidget);

	static WString kInitTitle(L"");
	captionBar = new TEWCaptionBar(
		upgradeWidget,
		Border(2, 2, 327, 33),
		Bgra(0, 0, 0, 0),
		TextStyle(2),
		TextPosition(8, 7, 300, 21, &kInitTitle, true)
	);
	upgradeWidget->addWidget(captionBar);
	captionBar->setWidgetBgra(Bgra(0, 0, 0, 0));
	captionBar->setVisible(true);

	auto* closeBtn = new TEWGraphicButtonWidget(
		upgradeWidget,
		Border(306, 7, 20, 21),
		Bgra(255, 255, 255, 255),
		ImageData(1593835577, 512, 512, new PictureDisplayer({
			PictureView(279, 1, 20, 21),
			PictureView(301, 1, 20, 21),
			PictureView(323, 1, 20, 21),
		})),
		ImagePadding(0, 0, 0, 0, 0, 0),
		Callback(onArkWidgetCloseClicked, 0),
		2, 3
	);
	upgradeWidget->addWidget(closeBtn);
	closeBtn->setVisible(true);

	auto* centerLabel = new TEWLabel(
		upgradeWidget,
		Border(130, 121, 140, 14),
		TextStyle(1),
		TextPosition(0, 0, 138, 13, new WString(L"Weapons and Equipment"), true)
	);
	upgradeWidget->addWidget(centerLabel);
	centerLabel->setVisible(true);

	auto* plusLabel = new TEWLabel(
		upgradeWidget,
		Border(154, 140, 21, 21),
		TextStyle(3),
		TextPosition(0, 0, 20, 20, new WString(L"+"), true)
	);
	upgradeWidget->addWidget(plusLabel);
	plusLabel->setVisible(true);

	const int16_t kRateY[3] = { 75, 90, 105 };
	static const int16_t kMatX[3] = { 54, 144, 237 };
	for (int i = 0; i < 3; ++i)
	{
		rateLabels[i] = new TEWLabel(
			upgradeWidget,
			Border(190, kRateY[i], 130, 14),
			TextStyle(1),
			TextPosition(0, 0, 128, 13, new WString(L"-"), true)
		);
		upgradeWidget->addWidget(rateLabels[i]);
		rateLabels[i]->setVisible(true);
	}

	auto* equipSlot = delphiCreateNativeDragIconWidget();
	if (equipSlot == nullptr)
	{
		Logger::Error("ArkWidget: native TNTDragIconWidget ctor failed, using C++ fallback");
		equipSlot = new TNTDragIconWidget(upgradeWidget, Border(144, 74, 42, 42));
	}
	else
	{
		Logger::Log(
			"ArkWidget: native equip-slot created at %p (null parent, will C++-parent manually)",
			equipSlot);
	}

	// Native ctor was called with nullptr parent to avoid Delphi TList.Add crash.
	// Now manually set position/size and add to our C++ widget tree.
	equipSlot->setWidgetPosition(144, 74);
	equipSlot->setWidgetSize(42, 42);
	equipSlot->setIconProperties(nullptr); // open empty
	upgradeWidget->addWidget(equipSlot);
	equipSlot->setVisible(true);
	cachedMainSlots[0] = equipSlot;

	constexpr int16_t kMatY = 181;
	for (int i = 0; i < 3; ++i)
	{
		auto* cover = new TNTCoverIcon(
			upgradeWidget,
			Border(kMatX[i], kMatY, 42, 42),
			Bgra(0xFF, 0xFF, 0xFF, 0x8F)
		);
		cover->setUseFilter(false);
		cover->setHandlingClick(true);
		cover->setIconProperties(nullptr); // clear garbage image from C++ ctor
		upgradeWidget->addWidget(cover);
		cover->setVisible(true);
		cachedMainSlots[i + 1] = cover;
	}
	cachedMainSlotCount = 4;
	slotVisualStyleCopied = false;
	configureEquipmentDropSlot();

	constexpr int16_t kQtyY = 225;
	for (int i = 0; i < 3; ++i)
	{
		materialLabels[i] = new TEWLabel(
			upgradeWidget,
			Border(kMatX[i], kQtyY, 65, 12),
			TextStyle(1),
			TextPosition(0, 0, 63, 11, new WString(L""), true)
		);
		upgradeWidget->addWidget(materialLabels[i]);
		materialLabels[i]->setVisible(true);
	}

	auto* reinforceBtn = new TEWGraphicButtonWidget(
		upgradeWidget,
		Border(105, 289, 124, 33),
		Bgra(255, 255, 255, 255),
		ImageData(1593835585, 512, 512, new PictureDisplayer({
			PictureView(289, 481, 3, 2),
			PictureView(280, 464, 9, 17),
			PictureView(289, 464, 3, 17),
			PictureView(292, 464, 10, 17),
			PictureView(292, 481, 10, 2),
			PictureView(292, 483, 10, 13),
			PictureView(289, 483, 3, 13),
			PictureView(280, 483, 9, 13),
			PictureView(280, 481, 9, 2),
			PictureView(370, 496, 3, 2),
			PictureView(361, 479, 9, 17),
			PictureView(370, 479, 3, 17),
			PictureView(373, 479, 10, 17),
			PictureView(373, 496, 10, 2),
			PictureView(373, 498, 10, 13),
			PictureView(370, 498, 3, 13),
			PictureView(361, 498, 9, 13),
			PictureView(361, 496, 9, 2),
			PictureView(465, 448, 3, 2),
			PictureView(456, 431, 9, 17),
			PictureView(465, 431, 3, 17),
			PictureView(468, 431, 10, 17),
			PictureView(468, 448, 10, 2),
			PictureView(468, 450, 10, 13),
			PictureView(465, 450, 3, 13),
			PictureView(456, 450, 9, 13),
			PictureView(456, 448, 9, 2),
		})),
		ImagePadding(9, 105, 10, 17, -2, 13),
		Callback(onArkWidgetReinforceClicked, 0),
		5,
		3
	);
	reinforceLabel = new TEWLabel(
		reinforceBtn,
		Border(0, 6, 124, 16),
		TextStyle(
			2,
			TextShadowOrientation::ShadowBottomRight,
			Bgra(255, 255, 255, 255),
			Bgra(0, 0, 0, 255),
			TextAlignment::CenteredCentered),
		TextPosition(1, 1, 122, 14, new WString(L"Upgrade"), true)
	);
	reinforceBtn->addWidget(reinforceLabel);
	reinforceLabel->setWidgetBgra(Bgra(255, 255, 255, 255));
	reinforceLabel->setVisible(true);
	upgradeWidget->addWidget(reinforceBtn);
	reinforceBtn->setVisible(true);

	setDirectChildrenVisible(upgradeWidget, false);
	if (reinforceLabel != nullptr)
		reinforceLabel->setVisible(false); // grandchild — not reached by setDirectChildrenVisible
	upgradeWidget->setVisible(false);
	refreshTitle();

	Logger::Log("ArkWidget: custom form created at %p", upgradeWidget);
	return true;
}

void ArkWidget::showInventory()
{
	if (rootParent == nullptr)
		return;

	auto results = rootParent->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
	if (results.empty())
	{
		Logger::Error("ArkWidget: inventory widget not found");
		return;
	}

	inventoryWidget = results[0];
	inventoryWasAlreadyVisible = inventoryWidget->isVisible();

	inventoryOriginalIndex = rootParent->getChildIndex(inventoryWidget);
	rootParent->removeWidget(inventoryWidget);
	rootParent->addWidget(inventoryWidget);

	inventoryWidget->setVisible(true);
	Logger::Log("ArkWidget: inventory shown (wasAlreadyVisible=%d origIndex=%d)",
		inventoryWasAlreadyVisible ? 1 : 0, inventoryOriginalIndex);
}

void ArkWidget::hideInventory()
{
	if (inventoryWidget == nullptr)
		return;

	if (!inventoryWasAlreadyVisible)
		inventoryWidget->setVisible(false);

	if (inventoryOriginalIndex >= 0 && rootParent != nullptr)
	{
		rootParent->removeWidget(inventoryWidget);
		rootParent->addWidget(inventoryWidget, static_cast<uint32_t>(inventoryOriginalIndex));
	}

	inventoryWidget = nullptr;
	inventoryWasAlreadyVisible = false;
	inventoryOriginalIndex = -1;
}

void ArkWidget::configureEquipmentDropSlot()
{
	if (cachedMainSlots[0] == nullptr)
		return;

	const uint32_t dragVtable = static_cast<uint32_t>(ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	if (cachedMainSlots[0]->getVTable() != dragVtable)
	{
		Logger::Error("ArkWidget: equip-slot has unexpected vtable=%08X (expected drag=%08X)",
			cachedMainSlots[0]->getVTable(), dragVtable);
		return;
	}

	auto* equipSlot = reinterpret_cast<TNTDragIconWidget*>(cachedMainSlots[0]);
	const uintptr_t dropFnBefore = equipSlot->getDropCallbackFunc();
	uintptr_t dropCtxBefore = equipSlot->getDropCallbackCtx();
	const uintptr_t clickFnBefore = equipSlot->getClickReleaseCallbackFunc();
	uintptr_t clickCtxBefore = equipSlot->getClickReleaseCallbackCtx();
	const uintptr_t dblFnBefore = equipSlot->getDoubleClickCallbackFunc();
	uintptr_t dblCtxBefore = equipSlot->getDoubleClickCallbackCtx();

	// Dump key offsets right after native construction (before we change anything)
	{
		auto* raw = reinterpret_cast<uint8_t*>(equipSlot);
		Logger::Log(
			"ArkWidget: equip-slot native state: handler70=%08X ctx74=%08X drop80=%08X dropCtx84=%08X slotB4=%04X D0=%02X D1=%02X D2=%02X D3=%02X",
			*reinterpret_cast<uint32_t*>(raw + 0x70),
			*reinterpret_cast<uint32_t*>(raw + 0x74),
			*reinterpret_cast<uint32_t*>(raw + 0x80),
			*reinterpret_cast<uint32_t*>(raw + 0x84),
			*reinterpret_cast<uint16_t*>(raw + 0xB4),
			raw[0xD0], raw[0xD1], raw[0xD2], raw[0xD3]);
	}

	equipSlot->setHandlingClick(true);
	equipSlot->setGridBehavior(0);
	equipSlot->setAcceptDrop(true);
	equipSlot->setDragEnabled(false);
	// Use slot type 0xD — the type used by the native TNTItemUpgradeWidget's equipment slot.
	equipSlot->setSlotType(0xD);
	equipSlot->setSlotSubType(0);
	equipSlot->setSlotIndex(0);
	*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(equipSlot) + 0xD3) = 1;

	// Install diagnostic callbacks so we can detect whether events reach this slot.
	const uintptr_t ownerCtx = reinterpret_cast<uintptr_t>(upgradeWidget);
	equipSlot->setDropCallback(
		reinterpret_cast<uintptr_t>(&onDropThunk), ownerCtx);
	equipSlot->setClickReleaseCallback(
		reinterpret_cast<uintptr_t>(&onClickThunk), ownerCtx);

	Logger::Log(
		"ArkWidget: equip-slot configured drop=%d drag=%d type=%d sub=%d idx=%d grid=%u parent=%p cbDrop=%08X/%08X cbClick=%08X/%08X cbDbl=%08X/%08X",
		equipSlot->isAcceptDrop() ? 1 : 0,
		equipSlot->isDragEnabled() ? 1 : 0,
		static_cast<int>(equipSlot->getSlotType()),
		static_cast<int>(equipSlot->getSlotSubType()),
		static_cast<int>(equipSlot->getSlotIndex()),
		static_cast<unsigned>(equipSlot->getGridBehavior()),
		equipSlot->getParent(),
		static_cast<uint32_t>(equipSlot->getDropCallbackFunc()),
		static_cast<uint32_t>(equipSlot->getDropCallbackCtx()),
		static_cast<uint32_t>(equipSlot->getClickReleaseCallbackFunc()),
		static_cast<uint32_t>(equipSlot->getClickReleaseCallbackCtx()),
		static_cast<uint32_t>(equipSlot->getDoubleClickCallbackFunc()),
		static_cast<uint32_t>(equipSlot->getDoubleClickCallbackCtx()));
}

void ArkWidget::applyNativeSlotVisualStyleFromInventory()
{
	if (slotVisualStyleCopied)
		return;
	if (inventoryWidget == nullptr)
		return;
	if (cachedMainSlots[0] == nullptr)
		return;

	const uint32_t dragVtable = static_cast<uint32_t>(ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	const uint32_t coverVtable = static_cast<uint32_t>(ClassSearcher::GetClassInfoFromName("TNTCoverIcon").GetVTable());
	const uint32_t iconVtable = static_cast<uint32_t>(ClassSearcher::GetClassInfoFromName("TNTIconWidget").GetVTable());

	std::vector<TLBSWidget*> dragMatches;
	std::vector<TLBSWidget*> coverMatches;
	std::vector<TLBSWidget*> iconMatches;
	collectWidgetsByVtableRecursive(inventoryWidget, dragVtable, dragMatches);
	collectWidgetsByVtableRecursive(inventoryWidget, coverVtable, coverMatches);
	collectWidgetsByVtableRecursive(inventoryWidget, iconVtable, iconMatches);

	TLBSWidget* dragTemplateWidget = nullptr;
	if (!dragMatches.empty())
		dragTemplateWidget = dragMatches.front();
	else if (!coverMatches.empty())
		dragTemplateWidget = coverMatches.front();
	else if (!iconMatches.empty())
		dragTemplateWidget = iconMatches.front();

	if (dragTemplateWidget == nullptr)
	{
		Logger::Error(
			"ArkWidget: slot style copy failed (drag=%u cover=%u icon=%u)",
			static_cast<unsigned>(dragMatches.size()),
			static_cast<unsigned>(coverMatches.size()),
			static_cast<unsigned>(iconMatches.size()));
		return;
	}

	TLBSWidget* coverTemplateWidget = !coverMatches.empty() ? coverMatches.front() : dragTemplateWidget;
	auto* dragTemplate = reinterpret_cast<TNTIconWidget*>(dragTemplateWidget);
	TNTIconWidget* coverTemplate = reinterpret_cast<TNTIconWidget*>(coverTemplateWidget);
	copyIconVisualStyle(cachedMainSlots[0], dragTemplate);

	for (int i = 1; i <= 3; ++i)
	{
		if (cachedMainSlots[i] == nullptr)
			continue;
		copyIconVisualStyle(cachedMainSlots[i], coverTemplate);

		auto* dstCover = reinterpret_cast<TNTCoverIcon*>(cachedMainSlots[i]);
		if (coverTemplateWidget != nullptr)
		{
			auto* srcCover = reinterpret_cast<TNTCoverIcon*>(coverTemplateWidget);
			dstCover->setFilter(srcCover->getFilter());
			dstCover->setUseFilter(srcCover->getUseFilter());
		}
	}

	slotVisualStyleCopied = true;
	Logger::Log(
		"ArkWidget: applied native slot visual style (drag=%u cover=%u icon=%u dragTemplate=%p coverTemplate=%p)",
		static_cast<unsigned>(dragMatches.size()),
		static_cast<unsigned>(coverMatches.size()),
		static_cast<unsigned>(iconMatches.size()),
		dragTemplateWidget,
		coverTemplateWidget);
}

void ArkWidget::centerWidgets()
{
	if (rootParent == nullptr || upgradeWidget == nullptr)
		return;

	const int screenW = rootParent->getWidth();
	const int screenH = rootParent->getHeight();
	const int widgetW = upgradeWidget->getWidth();
	const int widgetH = upgradeWidget->getHeight();
	constexpr int gap = 10;

	if (inventoryWidget != nullptr)
	{
		const int invW = inventoryWidget->getWidth();
		const int invH = inventoryWidget->getHeight();
		const int totalW = widgetW + gap + invW;

		const int widgetX = (screenW - totalW) / 2;
		const int invX = widgetX + widgetW + gap;
		const int widgetY = (screenH - widgetH) / 2;
		const int invY = (screenH - invH) / 2;

		upgradeWidget->setWidgetPosition(static_cast<int16_t>(widgetX), static_cast<int16_t>(widgetY));
		inventoryWidget->setWidgetPosition(static_cast<int16_t>(invX), static_cast<int16_t>(invY));
	}
	else
	{
		const int widgetX = (screenW - widgetW) / 2;
		const int widgetY = (screenH - widgetH) / 2;
		upgradeWidget->setWidgetPosition(static_cast<int16_t>(widgetX), static_cast<int16_t>(widgetY));
	}
}

void ArkWidget::refreshTitle()
{
	if (upgradeWidget == nullptr || captionBar == nullptr)
		return;

	wchar_t* title = getTitleForType(currentType);
	if (title != nullptr)
		captionBar->setText(title);
}

void ArkWidget::showGameModalOverlay()
{
	GameModalOverlay::Show(500, 0x30, 0x20, 0x00, 0x3F);
}

void ArkWidget::hideGameModalOverlay()
{
	GameModalOverlay::Hide();
}

bool ArkWidget::isValidType(ArkWidgetType type)
{
	return type == ArkWidgetType::UpgradeEq;
}

wchar_t* ArkWidget::getTitleForType(ArkWidgetType type)
{
	static WString kSpecialTitle(L"Special scroll upgrade");
	static WString kDefaultTitle(L"Ark Widget");

	switch (type)
	{
	case ArkWidgetType::UpgradeEq:
	{
		return kSpecialTitle.get();
	}
	default:
	{
		return kDefaultTitle.get();
	}
	}
}

UpgradeRequirements ArkWidget::getStaticRequirements(ArkWidgetType type)
{
	(void)type;
	return UpgradeRequirements{ 500, 20, 1, 1000, 0, 0 };
}

void ArkWidget::observeEquipmentSlotIconChange(const char* reason)
{
	if (cachedMainSlotCount < 1 || cachedMainSlots[0] == nullptr)
		return;

	auto* slot = cachedMainSlots[0];
	void* currentIcon = slot->getIconProperties();
	const char* reasonLabel = (reason != nullptr) ? reason : "unknown";

	if (!hasObservedEquipmentSlotIcon)
	{
		hasObservedEquipmentSlotIcon = true;
		previousEquipmentSlotIcon = currentIcon;
		Logger::Log("ArkWidget: equipment slot baseline (%s) slot=%p icon=%p",
			reasonLabel, slot, currentIcon);
		return;
	}

	if (currentIcon == previousEquipmentSlotIcon)
	{
		if (currentIcon != nullptr)
		{
			const int detectedUpgrade = readUpgradeFromIcon(reinterpret_cast<IconProperties*>(currentIcon));
			if (detectedUpgrade != currentEquipmentUpgrade)
			{
				currentEquipmentUpgrade = detectedUpgrade;
				applyUpgradeProfile(currentEquipmentUpgrade);
				applyMaterialIcons();
				updateMaterialQuantities();
				Logger::Log("ArkWidget: equipment upgrade changed in-place -> +%d", currentEquipmentUpgrade);
			}
		}
		return;
	}

	Logger::Log("ArkWidget: equipment slot icon changed (%s) old=%p new=%p",
		reasonLabel, previousEquipmentSlotIcon, currentIcon);
	previousEquipmentSlotIcon = currentIcon;

	if (currentIcon != nullptr)
	{
		const int detectedUpgrade = readUpgradeFromIcon(reinterpret_cast<IconProperties*>(currentIcon));
		currentEquipmentUpgrade = detectedUpgrade;
		invalidateMaterialIconCache();
		applyUpgradeProfile(currentEquipmentUpgrade);
		Logger::Log("ArkWidget: equipment upgrade=%d (from dropped icon)", currentEquipmentUpgrade);
		applyMaterialIcons();
		updateMaterialQuantities();
		Logger::Log("ArkWidget: applied custom material icons after item drop");
	}
	else
	{
		currentEquipmentUpgrade = 0;
		applyUpgradeProfile(currentEquipmentUpgrade);

		// Item removed - clear material slots and labels
		for (int i = 0; i < 3; i++)
		{
			int slotIdx = i + 1;
			if (slotIdx < cachedMainSlotCount && cachedMainSlots[slotIdx] != nullptr)
				cachedMainSlots[slotIdx]->setIconProperties(nullptr);
			if (materialLabels[i] != nullptr)
				materialLabels[i]->setText((new WString(L""))->get());
		}
		invalidateMaterialIconCache();

		Logger::Log("ArkWidget: cleared material icons after item removal");
	}
}
