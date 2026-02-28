#include "WeaponManager.h"
#include "DefaultWeaponGlow.h"
#include "../../../../DelphiClasses/TMapPlayerObj.h"
#include "../../../../../MemoryHelper/Patch.h"
#include "../../../../../Resolver/AddressBook.h"
#include <cstdint>

namespace
{
	uintptr_t jmpbackUpgradeRarityDisplay;
	glowsMap weaponGlows = defaultWeaponGlows;

	void __stdcall upgradeRarityDisplay(TMapPlayerObj* player, RarityType weaponRarity, Upgrade weaponUpgrade)
	{
		// Mirror the original client bounds checks for cached rarity/upgrade bytes.
		const auto rarityValue = static_cast<std::uint8_t>(weaponRarity);
		const auto upgradeValue = static_cast<std::uint8_t>(weaponUpgrade);
		if (rarityValue < 9 && upgradeValue < 0xE)
		{
			player->setWeaponRarity(weaponRarity);
			player->setWeaponUpgrade(weaponUpgrade);
		}

		WeaponGlow glow = defaultNoGlow;

		const auto rarityIt = weaponGlows.find(weaponRarity);
		if (rarityIt != weaponGlows.end())
		{
			const auto upgradeIt = rarityIt->second.find(weaponUpgrade);
			if (upgradeIt != rarityIt->second.end())
				glow = upgradeIt->second;
		}

		player->setWeaponGlow(glow);
	}

	void __declspec(naked) hk_upgradeRarityDisplay() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			// FUN_0053c488 ABI at hook point 0x0053C49E: EAX=player, DL=rarity, CL=upgrade.
			push ecx;
			push edx;
			push eax;

			call upgradeRarityDisplay;

			popfd;
			popad;

			jmp jmpbackUpgradeRarityDisplay;
		}
	}
}

WeaponManager::WeaponManager(const WeaponManagerConfig& Config) noexcept
	: Manager(Config, "WeaponManager")
{
	for (auto const& [k1, v1] : config.AdditionalGlow)
	{
		if (weaponGlows.find(k1) == weaponGlows.end())
			weaponGlows.insert({ k1, v1 });
		else
		{
			for (auto const& [k2, v2] : v1)
			{
				if (weaponGlows[k1].find(k2) == weaponGlows[k1].end())
					weaponGlows[k1].insert({ k2, v2 });
				else
					weaponGlows[k1][k2] = v2;
			}
		}
	}
}

bool WeaponManager::initialize() noexcept
{
	auto patternAddrUpgradeRarityDisplay = (void*)AddressBook::Get().GetRaw(AddressId::Hook_WeaponUpgradeRarityDisplay);
	if (patternAddrUpgradeRarityDisplay == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("patternAddrUpgradeRarityDisplay = %x", patternAddrUpgradeRarityDisplay);

	if (!Hook((BYTE*)patternAddrUpgradeRarityDisplay, (BYTE*)hk_upgradeRarityDisplay, 8))
	{
		Logger::Error("Failed hooking");
		return false;
	}

	jmpbackUpgradeRarityDisplay = AddressBook::Get().GetRaw(AddressId::Hook_WeaponJmpback);
	if (jmpbackUpgradeRarityDisplay == NULL)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("jmpbackUpgradeRarityDisplay = %x", jmpbackUpgradeRarityDisplay);

	Logger::Success("Successfully initialized");
	return true;
}

bool WeaponManager::unload() noexcept
{
    return false; // todo
}

void WeaponManager::tick() noexcept
{}
