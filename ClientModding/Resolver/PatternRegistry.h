#pragma once
#include "PatternEntry.h"
#include "ResolutionDefs.h"
#include <cstdint>

// ============================================================================
// SINGLE SOURCE OF TRUTH: All address resolution strategies for the NosTale client.
// When the client updates, ONLY this file needs to be modified.
//
// Strategies:
//   - Byte patterns (kEntries)           : traditional pattern scan
//   - VMT singletons (kSingletonEntries) : .data scan via known VMT
//   - IAT xrefs (kIATXrefEntries)        : IAT import tracing
//   - VMT method+offset (kVmtMethodEntries) : VMT index + offset
//   - Immediate patches (kImmediatePatchEntries) : scan + validate immediate value
// ============================================================================

class PatternRegistry
{
	struct Registry {
		const PatternRegistryEntry* entries;
		uint32_t count;
	};

	static Registry& registry()
	{
		static const PatternRegistryEntry kEntries[] = {

			// ================================================================
			// Widgets (6) - UI widget instance pointers
			// ================================================================

			{ AddressId::Widget_TNTGameOptionWidget, "TNTGameOptionWidget", false,
				{ "\xa1\x00\x00\x00\x00\x8b\x00\x8b\x10\xff\x52\x00\x33\xd2",
				  "x????xxxxxx?xx", 1, AddressId::_COUNT }, 3 },

			{ AddressId::Widget_TNTMonsterSummaryInfoWidget, "TNTMonsterSummaryInfoWidget", false,
				{ "\x8b\x15\x00\x00\x00\x00\x8b\x12\x89\x82\x00\x00\x00\x00\x8b\xc3",
				  "xx????xxxx????xx", 2, AddressId::_COUNT }, 3 },

			{ AddressId::Widget_TNTNewCharacterSkillInfoWidget, "TNTNewCharacterSkillInfoWidget", false,
				{ "\xa1\x00\x00\x00\x00\x8b\x00\x8b\x80\x00\x00\x00\x00\xe8\x00\x00\x00\x00\x89\x45\x00\x8b\x45\x00\x83\x38\x00\x0f\x84",
				  "x????xxxx????x????xx?xx?xx?xx", 1, AddressId::_COUNT }, 3 },

			{ AddressId::Widget_TNTNewCharacterStandardInfoWidget, "TNTNewCharacterStandardInfoWidget", false,
				{ "\xA1\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x66\xBA\x24\x00\xA1\x00\x00\x00\x00\xE8\x00\x00\x00\x00",
				  "x????x????xxxxx????x????", 1, AddressId::_COUNT }, 2 },

			{ AddressId::Widget_TNTQuickSlotWidget, "TNTQuickSlotWidget", false,
				{ "\xa1\x00\x00\x00\x00\x8b\x00\x8b\x13\xe8\x00\x00\x00\x00\xa1",
				  "x????xxxxx????x", 1, AddressId::_COUNT }, 3 },

			{ AddressId::Widget_TMissionInfoWidget, "TMissionInfoWidget", false,
				{ "\xA1\x00\x00\x00\x00\x8B\x00\xE8\x00\x00\x00\x00\xC3",
				  "x????xxx????x", 1, AddressId::_COUNT }, 2 },

			// ================================================================
			// Packet hooks (3) - send/receive interception
			// ================================================================

			{ AddressId::Hook_PacketSend, "PacketSend", true,
				{ "\x53\x56\x8B\xF2\x8B\xD8\xEB\x04",
				  "xxxxxxxx", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_PacketRecv, "PacketRecv", true,
				{ "\x55\x8B\xEC\x83\xC4\xF0\x53\x56\x57\x33\xC9\x89\x4D\xF4\x89\x4D\xF0\x89\x55\xFC\x8B\xD8\x8B\x45\xFC",
				  "xxxxx?xxxxxxx?xx?xx?xxxx?", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_PacketThis, "PacketThis", true,
				{ "\xA1\x00\x00\x00\x00\x8B\x00\xE8\x00\x00\x00\x00\xA1\x00\x00\x00\x00\x8B\x00\x33\xD2\x89\x10",
				  "x????xxx????x????xxxxxx", 1, AddressId::_COUNT }, 0 },

			// ================================================================
			// Weapon hooks (2)
			// ================================================================

			{ AddressId::Hook_WeaponUpgradeRarityDisplay, "WeaponUpgradeRarityDisplay", true,
				{ "\x53\x85\xc0\x0f\x84\xee\x04\x00\x00\x80\xb8\x06\x02\x00\x00\x00\x0f\x87\xe1\x04\x00\x00\x80\xfa\x09\x73\x00",
				  "xxxxx????x??????xx????xx?x?", 22, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_WeaponJmpback, "WeaponJmpback", true,
				{ "\x5B\xC3",
				  "xx", 0, AddressId::Hook_WeaponUpgradeRarityDisplay }, 0 },

			// ================================================================
			// Armor hooks (2)
			// ================================================================

			{ AddressId::Hook_ArmorNopStart, "ArmorNopStart", true,
				{ "\x84\xc0\x0f\x84\x00\x00\x00\x00\xf6\x00\x00\x00\x00\x00\x02\x0f\x85\x00\x00\x00\x00\x4e\x83\xee\x06\x72\x00\x83\xee\x02\x0f\x82\x00\x00\x00\x00\xe9\x00\x00\x00\x00",
				  "xxxx????x??????xx????xxxxx?xxxxx????x????", 21, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_ArmorNopEnd, "ArmorNopEnd", true,
				{ "\xe8\x00\x00\x00\x00\x89\x04\x24\x54\x6a\x00\x33\xc9\x8b\xd3\xb8\x00\x00\x00\x00",
				  "x????xxxxxxxxxxx????", 0, AddressId::_COUNT }, 0 },

			// ================================================================
			// Wing hooks (3)
			// ================================================================

			{ AddressId::Hook_WingPreResolve, "WingPreResolve", true,
				{ "\x8B\xD0\x83\xFA\x2F\x0F\x87\x00\x00\x00\x00\xFF\x24\x95\x00\x00\x00\x00",
				  "xxxxxxx????xxx????", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_WingDisplay, "WingDisplay", true,
				{ "\x6A\xFF\x33\xC9\x33\xD2\x8B\xC3\xE8\xDA\x6B\xF5\xFF\xE8\x09\x15\xF2\xFF\x89\x45\xF8\x8D\x45\xF8\x50\x6A\x00\x8B\x43\x10\x33\xC9\x8B\x55\x08\xE8\xDB\x9C\xFF\xFF\x89\x43\x0C\xC6\x43\x14\x00\x8B\xC3\x80\x7D\xFF\x00\x74\x0F\xE8\xBF\x34\xEC\xFF\x64\x8F\x05\x00",
				  "xxxxxxxxx???xx???xxxxxxxxxxxxxxxx?????x????????????????????????x", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_WingJmpback, "WingJmpback", true,
				{ "\x8B\xC3\x80\x7D\xFF\x00\x74\x0F",
				  "xxxxx?x?", 0, AddressId::Hook_WingDisplay }, 0 },

			// ================================================================
			// Aura hooks (2)
			// ================================================================

			{ AddressId::Hook_AuraDisplay, "AuraDisplay", true,
				{ "\x83\xC1\xF0\x83\xF9\x04\x77\x48\xFF\x24\x8D\xDB\x13\x54\x00\xEF\x13\x54\x00\xF8\x13\x54\x00\x01\x14\x54\x00\x0A\x14\x54\x00\x13\x14\x54\x00\xC7\x46\x10\xE1\x1E\x00\x00\xEB\x2D\xC7\x46\x10\xE2\x1E\x00\x00",
				  "xxxxxxxxxxx???x???x???x???x???x???xx?xxxxxxxx?xxxxx", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_AuraJmpback, "AuraJmpback", true,
				{ "\x8B\xC3\x80\x7D\xFF\x00\x74\x0F",
				  "xxxxx?x?", 0, AddressId::Hook_AuraDisplay }, 0 },

			// ================================================================
			// Rarity text hooks (7) - text style and display interception
			// ================================================================

			{ AddressId::Hook_RarityTextStyle, "RarityTextStyle", true,
				{ "\x0f\xbf\xc0\x83\xc0\x02\x83\xf8\x0a",
				  "xxxxxxxxx", 3, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_RarityResetTextStyle, "RarityResetTextStyle", true,
				{ "\x33\xc9\x33\xd2\x8b\xc3\xe8\x00\x00\x00\x00\x8b\x00\x00\x00\x00\x00\xc7\x40\x02\xff\xff\xff\xff\x8b\x00\x00",
				  "xxxxxxx????x?????xxxxxxxx??", 17, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_RarityTextDisplayHover, "RarityTextDisplayHover", true,
				{ "\x0f\xbf\xc3\x8b\x15\x00\x00\x00\x00\xff\x74\x82\x08\xff\x75\xfc\x56",
				  "xxxxx????xxxxxxxx", 3, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_RarityTextDisplayHoverIf, "RarityTextDisplayHoverIf", true,
				{ "\x64\xff\x30\x64\x89\x20\x66\x83\xfb\xfe\x7c\x00\x66\x83\xfb\x08\x7e\x00",
				  "xxxxxxxxxxx?xxxxx?", 6, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_RarityTextSheetArmor, "RarityTextSheetArmor", true,
				{ "\xba\x11\x00\x00\x00\x8b\xc6\x8b\x38\xff\x57\x0c\x8b\x00\x00\x00\x00\x00\x33\xd2\xe8\x00\x00\x00\x00\x8b\x15\x00\x00\x00\x00\xff\x74\x82\x08\x68\x00\x00\x00\x00\x8d\x00\x00\x00\x00\x00\xba\x12\x00\x00\x00\x8b\xc6",
				  "xxxxxxxxxxxxx?????xxx????xx????xxxxx????x?????xxxxxxx", 25, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_RarityTextSheetMainWeapon, "RarityTextSheetMainWeapon", true,
				{ "\xba\x0b\x00\x00\x00\x8b\xc6\x8b\x38\xff\x00\x00\x8b\x00\x00\x00\x00\x00\x33\xd2\xe8\x00\x00\x00\x00\x8b\x15\x00\x00\x00\x00\xff\x74\x82\x08\x68\x00\x00\x00\x00\x8d\x00\x00\x00\x00\x00\xba\x0c\x00\x00\x00\x8b\xc6",
				  "xxxxxxxxxx??x?????xxx????xx????xx??x????x?????xxxxxxx", 25, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_RarityTextSheetSecondaryWeapon, "RarityTextSheetSecondaryWeapon", true,
				{ "\xba\x0e\x00\x00\x00\x8b\xc6\x8b\x38\xff\x00\x00\x8b\x00\x00\x00\x00\x00\x33\xd2\xe8\x00\x00\x00\x00\x8b\x15\x00\x00\x00\x00\xff\x74\x82\x08\x68\x00\x00\x00\x00\x8d\x00\x00\x00\x00\x00\xba\x0f\x00\x00\x00\x8b\xc6",
				  "xxxxxxxxxx??x?????xxx????xx????xx??x????x?????xxxxxxx", 25, AddressId::_COUNT }, 0 },

			// ================================================================
			// Character role/nameplate hooks (1)
			// ================================================================

			{ AddressId::Hook_PlayerNameColorDrawSetup, "PlayerNameColorDrawSetup", false,
				{ "\x50\x8B\x4D\xF0\x8A\x55\xEF\x8B\x45\xF4\xE8\x00\x00\x00\x00\x8B\xF8\x83\xBB\x78\x01\x00\x00\xFF\x0F\x8E",
				  "xxxxxxxxxxx????xxxxxxxxxxx", 1, AddressId::_COUNT }, 0 },

			// ================================================================
			// Other hooks (6)
			// ================================================================

			{ AddressId::Hook_NScliDataNOS, "NScliDataNOS", true,
				{ "\x75\x00\x53\x56\x57\x8b\xd8\x8d\x00\x00\x33\xc0\x55",
				  "x?xxxxxx??xxx", 2, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_KeyBind, "KeyBind", false,
				{ "\xe8\x00\x00\x00\x00\x5f\x5e\x5b\x5d\xc2\x00\x00\x55\x8b\xec\x80\xb8",
				  "x????xxxxx??xxxxx", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_MotionDispatchCallsite, "MotionDispatchCallsite", false,
				{ "\x8D\x96\xB0\x00\x00\x00\xA1\x88\xE1\x78\x00\x8B\x00\xE8\x00\x00\x00\x00\x6A\x00\x6A\x00\xA1\x64\xDD\x78\x00",
				  "xxxxxxxxxxxxxx????xxxxxxxxx", 13, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_MotionSkillEvent, "MotionSkillEvent", false,
				{ "\x55\x8B\xEC\x51\xB9\x09\x00\x00\x00\x6A\x00\x6A\x00\x49\x75\xF9\x51\x87\x4D\xFC\x53\x56\x8B\xDA",
				  "xxxxxxxxxxxxxxxxxxxxxxxx", 0, AddressId::_COUNT }, 0 },

			// ArkWdg overlay callsites (used to decode show/hide API targets at runtime)
			{ AddressId::Hook_ArkWdgOverlayShowCallsite, "ArkWdgOverlayShowCallsite", false,
				{ "\x6A\x00\x6A\x00\x6A\x3F\xB1\x30\xB2\x20\x33\xC0\xE8\x00\x00\x00\x00\x8B\xD0\xB8\x00\x00\x00\x00\xB9\xF4\x01\x00\x00\xE8\x00\x00\x00\x00",
				  "xxxxxxxxxxxxx????xxx????xxxxxx????", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_ArkWdgOverlayHideCallsite, "ArkWdgOverlayHideCallsite", false,
				{ "\xB8\x00\x00\x00\x00\x33\xD2\xE8\x00\x00\x00\x00\xA1\x00\x00\x00\x00\x66\xFF\x00",
				  "x????xxx????x????xxx", 0, AddressId::Hook_ArkWdgOverlayShowCallsite }, 0 },

			// ================================================================
			// Data pointers (4) - runtime data accessed after deref
			// ================================================================

			{ AddressId::Data_ColorFog, "ColorFog", true,
				{ "\x80\x3D\x00\x00\x00\x00\x00\x74\x00\xA1\x00\x00\x00\x00\x8B\x00\x50\x6A",
				  "xx????xx?x????xxxx", 10, AddressId::_COUNT }, 2 },

			{ AddressId::Data_ColorObject, "ColorObject", true,
				{ "\xA5\xA5\xA5\xA5\x5F\x5E\xA1\x00\x00\x00\x00\x56\x57\x8B\xF7\x8D\x78\x04\xA5\xA5\xA5\xA5\x5F\x5E",
				  "xxxxxxx????xxxxxxxxxxxxx", 7, AddressId::_COUNT }, 2 },

			{ AddressId::Data_ServChan, "ServChan", true,
				{ "\xa1\x00\x00\x00\x00\x66\x8b\x00\x8b\x15\x00\x00\x00\x00\x66\x89\x02",
				  "x????xx?xx????xxx", 10, AddressId::_COUNT }, 2 },

			{ AddressId::Data_FpsSleepTimer, "FpsSleepTimer", false,
				{ "\xA3\x00\x00\x00\x00\xEB\x0D",
				  "x????xx", 1, AddressId::_COUNT }, 1 },

			// ================================================================
			// Resolution (4) - screen resolution manipulation
			// ================================================================

			{ AddressId::Res_WindowBase, "ResWindowBase", false,
				{ "\x8B\x1D\x00\x00\x00\x00\x8A\x1B\xA1\x00\x00\x00\x00",
				  "xx????xxx????", 2, AddressId::_COUNT }, 2 },

			{ AddressId::Res_FuncAddy, "ResFuncAddy", false,
				{ "\x53\x8b\xda\xe8\x00\x00\x00\x00\x8b\xd3\xe8\x00\x00\x00\x00\x8b\x0d",
				  "xxxx????xxx????xx", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Res_CheckAddress, "ResCheckAddress", false,
				{ "\x83\xe8\x00\x73\x00\x89\x35",
				  "xx?x?xx", 2, AddressId::_COUNT }, 0 },

			{ AddressId::Res_HookAddy, "ResHookAddy", false,
				{ "\x8b\x14\xc5\x00\x00\x00\x00\x8b\x0d\x00\x00\x00\x00\x89\x11\x8b\x04\xc5",
				  "xxx????xx????xxxxx", 0, AddressId::_COUNT }, 0 },

			// ================================================================
			// Winsock wrapper hooks (2) - low-level send/recv wrappers
			// ================================================================

			{ AddressId::Hook_WinsockSend, "WinsockSend", true,
				{ "\x53\x56\x8B\xD8\x33\xC0\x8B\x53\x10\x84\xD2",
				  "xxxxxxxxxxx", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Hook_WinsockRecv, "WinsockRecv", true,
				{ "\x53\x8B\xD8\x33\xC0\x8B\x53\x10\x84\xD2",
				  "xxxxxxxxxx", 0, AddressId::_COUNT }, 0 },

			// ================================================================
			// Function pointers (5) - scrollbar and mission widget callbacks
			// ================================================================

			{ AddressId::Func_ScrollBarNext, "ScrollBarNext", false,
				{ "\x89\x9E\xB4\x00\x00\x00\xC7\x86\xB0\x00\x00\x00\x00\x00\x00\x00\x8B\xCB\xB2\x01",
				  "xxxxxxxxxxxx????xxxx", 12, AddressId::_COUNT }, 1 },

			{ AddressId::Func_ScrollBarPrevious, "ScrollBarPrevious", false,
				{ "\x89\x9E\xBC\x00\x00\x00\xC7\x86\xB8\x00\x00\x00\x00\x00\x00\x00\x8B\x8B\xF8\x00\x00\x00\xB2\x01",
				  "xxxxxxxxxxxx????xxxxxxxx", 12, AddressId::_COUNT }, 1 },

			{ AddressId::Func_MissionWidgetHandlePacket, "MissionWidgetHandlePacket", true,
				{ "\x55\x8B\xEC\xB9\x12\x00\x00\x00\x6A\x00\x6A\x00\x49\x75\xF9\x51\x53\x56\x57\x89\x55\xFC\x8B\xD8\xB9\x03\x00\x00\x00\x8D\x45\xD4\x8B\x15\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x33\xC0\x55\x68\x00\x00\x00\x00\x64\xFF\x30\x64\x89\x20\x8B\x45\xFC\x8B\x10\xFF\x52\x14\x83\xF8\x13\x0F\x8C",
				  "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx????x????xxxx????xxxxxxxxxxxxxxxxxxx", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Func_MissionTextWidgetSetText, "MissionTextWidgetSetText", true,
				{ "\x55\x8B\xEC\x6A\x00\x6A\x00\x53\x56\x8B\xF2\x8B\xD8\x33\xC0\x55\x68\xA4\x1C\x4A\x00\x64\xFF\x30\x64\x89\x20\x8D\x83\x80\x00\x00\x00\x8B\xD6\xE8",
				  "xxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxx????", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Func_MissionWidgetSetDescription, "MissionWidgetSetDescription", true,
				{ "\x55\x8B\xEC\x83\xC4\xF8\x53\x56\x33\xC9\x89\x4D\xF8\x89\x55\xFC\x8B\xD8\x8B\x45\xFC\xE8\x00\x00\x00\x00\x33\xC0\x55\x68\x00\x00\x00\x00\x64\xFF\x30\x64\x89\x20\x6A\x01\x6A\x00\x6A\x00\x8D\x45\xF8\x8B\x55\xFC\xE8\x00\x00\x00\x00\x8B\x4D\xF8\x8B\xB3\x74\x01\x00\x00\x8D\x56\x75\x8B\xC6\xE8\x00\x00\x00\x00\x8B\xC3\xE8\x00\x00\x00\x00\x33\xC0\x5A\x59\x59\x64\x89\x10\x68\x00\x00\x00\x00",
				  "xxxxxxxxxxxxxxxxxxxxxx????xxxx????xxxxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxx????xxx????xxxxxxxxx????", 0, AddressId::_COUNT }, 0 },

			{ AddressId::Func_MissionWidgetRefreshDescription, "MissionWidgetRefreshDescription", true,
				{ "\x53\x8B\xD8\x8B\x83\x74\x01\x00\x00\x8B\x10\xFF\x52\x5C\x8B\x83\x70\x01\x00\x00\x8B\x40\x70\x33\xD2\xE8\x42\x88\xEA\xFF\x5B\xC3",
				  "xxxxxxxxxxxxxxxxxxxxxxxxxx????xx", 0, AddressId::_COUNT }, 0 },
		};

		static Registry r = { kEntries, sizeof(kEntries) / sizeof(kEntries[0]) };
		return r;
	}

	// ================================================================
	// VMT singleton entries - resolved via .data section scan
	// ================================================================

	static const VmtSingletonEntry* singletonRegistry(uint32_t& outCount)
	{
		static const VmtSingletonEntry kSingletonEntries[] = {
			{ AddressId::Singleton_TSceneManager,       "TSceneManager",       "TSceneManager",       2 },
			{ AddressId::Singleton_TPlayerObjManager,   "TPlayerObjManager",   "TPlayerObjManager",   2 },
			{ AddressId::Singleton_TLBSWidgetHandler,   "TLBSWidgetHandler",   "TLBSWidgetHandler",   1 },
			{ AddressId::Singleton_TNTConsignmentWidget, "TNTConsignmentWidget", "TNTConsignmentWidget", 1 },
			{ AddressId::Singleton_TNTCItemDataList,    "TNTCItemDataList",    "TNTCItemDataList",    1 },
		};

		outCount = sizeof(kSingletonEntries) / sizeof(kSingletonEntries[0]);
		return kSingletonEntries;
	}

	// ================================================================
	// IAT xref entries - resolved via import table tracing
	// (Placeholder: populated when IAT approach is confirmed for packets)
	// ================================================================

	static const IATXrefEntry* iatXrefRegistry(uint32_t& outCount)
	{
		static const IATXrefEntry kIATXrefEntries[] = {
			// Uncomment if direct WinSock calls are confirmed:
			// { AddressId::Hook_PacketSend, "PacketSend_IAT", "ws2_32.dll", "send", 0, true },
			// { AddressId::Hook_PacketRecv, "PacketRecv_IAT", "ws2_32.dll", "recv", 0, true },

			// Sentinel to ensure non-empty array
			{ AddressId::_COUNT, nullptr, nullptr, nullptr, 0, false },
		};

		// Exclude sentinel from count
		outCount = (sizeof(kIATXrefEntries) / sizeof(kIATXrefEntries[0])) - 1;
		return kIATXrefEntries;
	}

	// ================================================================
	// VMT method + offset entries - resolved via VMT index
	// (Indices TBD via Ghidra one-shot analysis)
	// ================================================================

	static const VmtMethodOffsetEntry* vmtMethodRegistry(uint32_t& outCount)
	{
		static const VmtMethodOffsetEntry kVmtMethodEntries[] = {
			// TODO: Fill in after Ghidra one-shot analysis determines vmtIndex + offset
			// Example format:
			// { AddressId::Hook_WeaponUpgradeRarityDisplay, "WeaponUpgradeRarityDisplay_VMT", "ClassName", vmtIndex, offset },
			// { AddressId::Hook_WeaponJmpback,              "WeaponJmpback_VMT",              "ClassName", vmtIndex, offset },
			// { AddressId::Hook_ArmorNopStart,              "ArmorNopStart_VMT",              "ClassName", vmtIndex, offset },
			// { AddressId::Hook_ArmorNopEnd,                "ArmorNopEnd_VMT",                "ClassName", vmtIndex, offset },
			// { AddressId::Hook_WingDisplay,                "WingDisplay_VMT",                "ClassName", vmtIndex, offset },
			// { AddressId::Hook_WingJmpback,                "WingJmpback_VMT",                "ClassName", vmtIndex, offset },
			// { AddressId::Hook_AuraDisplay,                "AuraDisplay_VMT",                "ClassName", vmtIndex, offset },
			// { AddressId::Hook_AuraJmpback,                "AuraJmpback_VMT",                "ClassName", vmtIndex, offset },
			// { AddressId::Hook_RarityTextStyle,            "RarityTextStyle_VMT",            "ClassName", vmtIndex, offset },
			// { AddressId::Hook_RarityResetTextStyle,       "RarityResetTextStyle_VMT",       "ClassName", vmtIndex, offset },
			// { AddressId::Hook_RarityTextDisplayHover,     "RarityTextDisplayHover_VMT",     "ClassName", vmtIndex, offset },
			// { AddressId::Hook_RarityTextDisplayHoverIf,   "RarityTextDisplayHoverIf_VMT",   "ClassName", vmtIndex, offset },
			// { AddressId::Hook_RarityTextSheetArmor,       "RarityTextSheetArmor_VMT",       "ClassName", vmtIndex, offset },
			// { AddressId::Hook_RarityTextSheetMainWeapon,  "RarityTextSheetMainWeapon_VMT",  "ClassName", vmtIndex, offset },
			// { AddressId::Hook_RarityTextSheetSecondaryWeapon, "RarityTextSheetSecondaryWeapon_VMT", "ClassName", vmtIndex, offset },

			// Sentinel to ensure non-empty array
			{ AddressId::_COUNT, nullptr, nullptr, 0, 0 },
		};

		outCount = (sizeof(kVmtMethodEntries) / sizeof(kVmtMethodEntries[0])) - 1;
		return kVmtMethodEntries;
	}

	// ================================================================
	// Immediate patch entries - scan + validate/patch an immediate value
	// Used by constructor layout patches (CharInfo widget resizing)
	// ================================================================

	static const ImmediatePatchEntry* immediatePatchRegistry(uint32_t& outCount)
	{
		static const ImmediatePatchEntry kImmediatePatchEntries[] = {
			{ AddressId::Patch_CharInfoBaseOffset, "CharInfoBaseOffset",
				"\xC7\x45\xE8\x00\x00\x00\x00\x68\xBB\x01\x00\x00\x8D\x85\xD8\xFD\xFF\xFF\x50\x8B\x4D\xE8\x81\xC1\x34\x02\x00\x00",
				"xxx????xxxxxxxxxxxxxxxxxxxxx", 3, 0x1D },

			{ AddressId::Patch_CharInfoCenterWidth, "CharInfoCenterWidth",
				"\x68\x2D\x01\x00\x00\x8D\x85\xD8\xFD\xFF\xFF\x50\xB9\x00\x00\x00\x00\xBA\x2B\x00\x00\x00\xB8\xED\x00\x00\x00\xE8\x00\x00\x00\x00",
				"xxxxxxxxxxxxx????xxxxxxxxxxx????", 13, 0x8F },

			{ AddressId::Patch_CharInfoRightPanelX, "CharInfoRightPanelX",
				"\x68\x2D\x01\x00\x00\x8D\x85\xD8\xFD\xFF\xFF\x50\xB9\xA8\x00\x00\x00\xBA\x2B\x00\x00\x00\xB8\x00\x00\x00\x00\xE8\x00\x00\x00\x00",
				"xxxxxxxxxxxxxxxxxxxxxxx????x????", 23, 0x17D },
		};

		outCount = sizeof(kImmediatePatchEntries) / sizeof(kImmediatePatchEntries[0]);
		return kImmediatePatchEntries;
	}

public:
	// --- Byte pattern access ---
	static const PatternRegistryEntry* GetEntries()
	{
		return registry().entries;
	}

	static uint32_t GetEntryCount()
	{
		return registry().count;
	}

	static const PatternRegistryEntry* Find(AddressId id)
	{
		const auto& r = registry();
		for (uint32_t i = 0; i < r.count; i++)
		{
			if (r.entries[i].id == id)
				return &r.entries[i];
		}
		return nullptr;
	}

	// --- VMT singleton access ---
	static const VmtSingletonEntry* GetSingletonEntries()
	{
		uint32_t count;
		return singletonRegistry(count);
	}

	static uint32_t GetSingletonEntryCount()
	{
		uint32_t count;
		singletonRegistry(count);
		return count;
	}

	// --- IAT xref access ---
	static const IATXrefEntry* GetIATXrefEntries()
	{
		uint32_t count;
		return iatXrefRegistry(count);
	}

	static uint32_t GetIATXrefEntryCount()
	{
		uint32_t count;
		iatXrefRegistry(count);
		return count;
	}

	// --- VMT method + offset access ---
	static const VmtMethodOffsetEntry* GetVmtMethodEntries()
	{
		uint32_t count;
		return vmtMethodRegistry(count);
	}

	static uint32_t GetVmtMethodEntryCount()
	{
		uint32_t count;
		vmtMethodRegistry(count);
		return count;
	}

	// --- Immediate patch access ---
	static const ImmediatePatchEntry* GetImmediatePatchEntries()
	{
		uint32_t count;
		return immediatePatchRegistry(count);
	}

	static uint32_t GetImmediatePatchEntryCount()
	{
		uint32_t count;
		immediatePatchRegistry(count);
		return count;
	}

	static const ImmediatePatchEntry* FindImmediatePatch(AddressId id)
	{
		uint32_t count;
		const auto* entries = immediatePatchRegistry(count);
		for (uint32_t i = 0; i < count; i++)
		{
			if (entries[i].id == id)
				return &entries[i];
		}
		return nullptr;
	}
};
