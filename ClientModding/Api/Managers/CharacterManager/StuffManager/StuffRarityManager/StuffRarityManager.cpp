#include "StuffRarityManager.h"
#include "DefaultRarityTextStyle.h"
#include "DefaultRarityTextVnum.h"
#include "../../../../../Resolver/AddressBook.h"
#include "../../../../../MemoryHelper/Patch.h"
#include "../../../../Properties/Logical/String.h"
#include "../../../GameFileManager/NScliManager/NScliManager.h"

namespace
{
	rarityToTextStyle rarityTextStyles;

	void __stdcall rarityTextStyleDisplay(TextStyle* textStyle, RarityType rarity)
	{
		if (rarityTextStyles.count(rarity) == 0)
			return;

		*textStyle = rarityTextStyles[rarity];
	}

	void __declspec(naked) hk_rarityTextStyleDisplay() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push eax;
			push ebx;

			call rarityTextStyleDisplay;

			popfd;
			popad;

			pop ebx;
			ret;
		}
	}

	uintptr_t jmpbackRarityResetTextStyleDisplay;

	void __declspec(naked) hk_rarityResetTextStyleDisplay() noexcept
	{
		__asm
		{
			mov byte ptr[eax], 0x02 // font type to 2
			mov byte ptr[eax+0x1], 0x00; // shadow to "None"
			mov dword ptr[eax + 0x2], 0xFFFFFFFF; // text color to opaque white
			mov dword ptr[eax + 0x6], 0x00000000; // shadow to transparent
			mov byte ptr[eax + 0xA], 0x03; // text to be centered vertically and horizontally

			jmp jmpbackRarityResetTextStyleDisplay;
		}
	}

	rarityToTextVnum rarityTextVnums;
	uintptr_t jmpbackRarityTextHover;
	char* lazyReturn{ nullptr }; // Ugly, but lazy to manually handle registers

	void __stdcall rarityTextDisplayHover(RarityType rarity)
	{
		if (rarityTextVnums.count(rarity) == 0)
		{
			lazyReturn = nullptr;
			return;
		}

		// TODO: system to free str ?
		String* str = new String(NScliManager::GetConstString(rarityTextVnums[rarity]));
		lazyReturn = str->get();
	}

	void __declspec(naked) hk_rarityTextDisplayHover() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push ebx;

			call rarityTextDisplayHover;

			popfd;
			popad;

			push lazyReturn;

			jmp jmpbackRarityTextHover;
		}
	}

	uintptr_t jmpbackRarityTextSheetArmor;
	char* lazyReturnSheetArmor{ nullptr }; // Ugly, but lazy to manually handle registers

	void __stdcall rarityTextDisplaySheetArmor(RarityType rarity)
	{
		if (rarityTextVnums.count(rarity) == 0)
		{
			lazyReturnSheetArmor = nullptr;
			return;
		}

		// TODO: system to free str ?
		String* str = new String(NScliManager::GetConstString(rarityTextVnums[rarity]));
		lazyReturnSheetArmor = str->get();
	}

	void __declspec(naked) hk_rarityTextDisplaySheetArmor() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push eax;

			call rarityTextDisplaySheetArmor;

			popfd;
			popad;

			push lazyReturnSheetArmor;

			jmp jmpbackRarityTextSheetArmor;
		}
	}

	uintptr_t jmpbackRarityTextSheetMainWeapon;
	char* lazyReturnSheetMainWeapon{ nullptr }; // Ugly, but lazy to manually handle registers

	void __stdcall rarityTextDisplaySheetMainWeapon(RarityType rarity)
	{
		if (rarityTextVnums.count(rarity) == 0)
		{
			lazyReturnSheetMainWeapon = nullptr;
			return;
		}

		// TODO: system to free str ?
		String* str = new String(NScliManager::GetConstString(rarityTextVnums[rarity]));
		lazyReturnSheetMainWeapon = str->get();
	}

	void __declspec(naked) hk_rarityTextDisplaySheetMainWeapon() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push eax;

			call rarityTextDisplaySheetMainWeapon;

			popfd;
			popad;

			push lazyReturnSheetMainWeapon;

			jmp jmpbackRarityTextSheetMainWeapon;
		}
	}

	uintptr_t jmpbackRarityTextSheetSecondaryWeapon;
	char* lazyReturnSheetSecondaryWeapon{ nullptr }; // Ugly, but lazy to manually handle registers

	void __stdcall rarityTextDisplaySheetSecondaryWeapon(RarityType rarity)
	{
		if (rarityTextVnums.count(rarity) == 0)
		{
			lazyReturnSheetSecondaryWeapon = nullptr;
			return;
		}

		// TODO: system to free str ?
		String* str = new String(NScliManager::GetConstString(rarityTextVnums[rarity]));
		lazyReturnSheetSecondaryWeapon = str->get();
	}

	void __declspec(naked) hk_rarityTextDisplaySheetSecondaryWeapon() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push eax;

			call rarityTextDisplaySheetSecondaryWeapon;

			popfd;
			popad;

			push lazyReturnSheetSecondaryWeapon;

			jmp jmpbackRarityTextSheetSecondaryWeapon;
		}
	}
}

StuffRarityManager::StuffRarityManager(const StuffRarityManagerConfig& Config) noexcept
    : Manager(Config, "StuffRarityManager")
{
	rarityTextStyles = config.AdditionalRarityTextStyle;
	rarityTextStyles.merge(defaultRarityTextStyle);
	
	rarityTextVnums = Config.AdditionalRarityTextVnum;
	rarityTextVnums.merge(defaultRarityTextVnum);
}

bool StuffRarityManager::initialize() noexcept
{
	if (!initializeRarityTextStyleDisplay())
		return false;

	if (!initializeRarityTextDisplayHover())
		return false;

	if (!initializeRarityTextDisplaySheet())
		return false;

	Logger::Success("Successfully initialized");
    return true;
}

bool StuffRarityManager::unload() noexcept
{
    return false; // todo
}

void StuffRarityManager::tick() noexcept
{}

bool StuffRarityManager::initializeRarityTextStyleDisplay() noexcept
{
	{
		auto pattern = (void*)AddressBook::Get().GetRaw(AddressId::Hook_RarityTextStyle);
		if (pattern == nullptr)
		{
			Logger::Error("Failed scanning pattern");
			return false;
		}
		Logger::Log("patternRarityTextStyle = %x", pattern);

		if (!Hook((BYTE*)pattern, (BYTE*)hk_rarityTextStyleDisplay, 6))
		{
			Logger::Error("Failed hooking");
			return false;
		}
	}
	{
		auto pattern = (void*)AddressBook::Get().GetRaw(AddressId::Hook_RarityResetTextStyle);
		if (pattern == nullptr)
		{
			Logger::Error("Failed scanning pattern");
			return false;
		}
		Logger::Log("patternRarityResetTextStyle = %x", pattern);

		if (!Hook((BYTE*)pattern, (BYTE*)hk_rarityResetTextStyleDisplay, 6))
		{
			Logger::Error("Failed hooking");
			return false;
		}

		jmpbackRarityResetTextStyleDisplay = (uintptr_t)pattern + 7;
		Logger::Log("jmpbackRarityResetTextStyleDisplay = %x", jmpbackRarityResetTextStyleDisplay);
	}

	return true;
}

bool StuffRarityManager::initializeRarityTextDisplayHover() noexcept
{
	auto pattern = (void*)AddressBook::Get().GetRaw(AddressId::Hook_RarityTextDisplayHover);
	if (pattern == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("patternTextDisplayHover = %x", pattern);

	if (!Hook((BYTE*)pattern, (BYTE*)hk_rarityTextDisplayHover, 6))
	{
		Logger::Error("Failed hooking");
		return false;
	}

	jmpbackRarityTextHover = (uintptr_t)pattern + 10;
	Logger::Log("jmpbackRarityTextHover = %x", jmpbackRarityTextHover);

	// Also need to NOP the "if (rarity < -2 || rarity > 8)" condition and its body
	auto patternIf = (void*)AddressBook::Get().GetRaw(AddressId::Hook_RarityTextDisplayHoverIf);
	if (patternIf == nullptr)
	{
		Logger::Error("Failed scanning patternIf");
		return false;
	}
	Logger::Log("patternIf = %x", patternIf);

	if (!Nop((BYTE*)patternIf, (uintptr_t)pattern - (uintptr_t)patternIf))
	{
		Logger::Error("Failed nopping");
		return false;
	}

	return true;
}

bool StuffRarityManager::initializeRarityTextDisplaySheet() noexcept
{
	{
		auto patternArmor = (void*)AddressBook::Get().GetRaw(AddressId::Hook_RarityTextSheetArmor);
		if (patternArmor == nullptr)
		{
			Logger::Error("Failed scanning patternArmor");
			return false;
		}
		Logger::Log("patternArmor = %x", patternArmor);

		if (!Hook((BYTE*)patternArmor, (BYTE*)hk_rarityTextDisplaySheetArmor, 6))
		{
			Logger::Error("Failed hooking");
			return false;
		}

		jmpbackRarityTextSheetArmor = (uintptr_t)patternArmor + 10;
		Logger::Log("jmpbackRarityTextSheetArmor = %x", jmpbackRarityTextSheetArmor);
	}
	{
		auto patternMainWeapon = (void*)AddressBook::Get().GetRaw(AddressId::Hook_RarityTextSheetMainWeapon);
		if (patternMainWeapon == nullptr)
		{
			Logger::Error("Failed scanning patternMainWeapon");
			return false;
		}
		Logger::Log("patternMainWeapon = %x", patternMainWeapon);

		if (!Hook((BYTE*)patternMainWeapon, (BYTE*)hk_rarityTextDisplaySheetMainWeapon, 6))
		{
			Logger::Error("Failed hooking");
			return false;
		}

		jmpbackRarityTextSheetMainWeapon = (uintptr_t)patternMainWeapon + 10;
		Logger::Log("jmpbackRarityTextSheetMainWeapon = %x", jmpbackRarityTextSheetMainWeapon);
	}
	{
		auto patternSecondaryWeapon = (void*)AddressBook::Get().GetRaw(AddressId::Hook_RarityTextSheetSecondaryWeapon);
		if (patternSecondaryWeapon == nullptr)
		{
			Logger::Error("Failed scanning patternSecondaryWeapon");
			return false;
		}
		Logger::Log("patternSecondaryWeapon = %x", patternSecondaryWeapon);

		if (!Hook((BYTE*)patternSecondaryWeapon, (BYTE*)hk_rarityTextDisplaySheetSecondaryWeapon, 6))
		{
			Logger::Error("Failed hooking");
			return false;
		}

		jmpbackRarityTextSheetSecondaryWeapon = (uintptr_t)patternSecondaryWeapon + 10;
		Logger::Log("jmpbackRarityTextSheetSecondaryWeapon = %x", jmpbackRarityTextSheetSecondaryWeapon);
	}

	return true;
}
