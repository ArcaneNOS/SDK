#include "WingManager.h"
#include "DefaultWing.h"
#include "../../../../../../MemoryHelper/Patch.h"
#include "../../../../../../Resolver/AddressBook.h"
#include "../../../../../DelphiClasses/TNTSpecialWingFx.h"
#include <unordered_map>

namespace
{
	uintptr_t jmpback;
	wingsMap wings = defaultWings;
	std::unordered_map<wingId, wingId> wingOverridesByDefaultId;

	[[nodiscard]] wingId readWingStyle(const TNTSpecialWingFx* wing) noexcept
	{
		return *reinterpret_cast<const wingId*>(reinterpret_cast<const char*>(wing) + 0x10);
	}

	void registerWingOverride(wingId baseId, wingId desiredId) noexcept
	{
		if (baseId == desiredId)
			return;

		auto [it, inserted] = wingOverridesByDefaultId.insert({ baseId, desiredId });
		if (!inserted && it->second != desiredId)
			it->second = desiredId;
	}

	void rebuildWingOverrides() noexcept
	{
		wingOverridesByDefaultId.clear();

		for (auto const& [style, defaultLevels] : defaultWings)
		{
			auto desiredStyleIt = wings.find(style);
			for (auto const& [level, baseId] : defaultLevels)
			{
				wingId desiredId = baseId;
				if (desiredStyleIt != wings.end())
				{
					auto desiredLevelIt = desiredStyleIt->second.find(level);
					if (desiredLevelIt != desiredStyleIt->second.end())
						desiredId = desiredLevelIt->second;
				}

				registerWingOverride(baseId, desiredId);
			}
		}

		for (auto const& [style, desiredLevels] : wings)
		{
			(void)style;

			auto skeletonIt = desiredLevels.find(ARENA_WINNER_SKELETON_LEVEL);
			if (skeletonIt != desiredLevels.end())
				registerWingOverride(ARENA_WINNER_SKELETON_ID, skeletonIt->second);

			auto wingsIt = desiredLevels.find(ARENA_WINNER_WINGS_LEVEL);
			if (wingsIt != desiredLevels.end())
				registerWingOverride(ARENA_WINNER_WINGS_ID, wingsIt->second);
		}
	}

	void __stdcall wingsDisplay(TNTSpecialWingFx* wing)
	{
		if (wing == nullptr)
			return;

		// The updated client already resolved the current wing display id into +0x10
		// before we gain control, so remap the computed id instead of the old style/level ABI.
		auto it = wingOverridesByDefaultId.find(readWingStyle(wing));
		if (it == wingOverridesByDefaultId.end())
			return;

		wing->setWingStyle(it->second);
		if (it->second == -1)
			wing->setWeirdCounter(-1);
	}

	void __declspec(naked) hk_wingsDisplay() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push ebx;

			call wingsDisplay;

			popfd;
			popad;

			jmp jmpback;
		}
	}
}

WingManager::WingManager(const WingManagerConfig& Config) noexcept
	: Manager(Config, "WingManager")
{
	for (auto const& [k1, v1] : config.AdditionalWings)
	{
		if (wings.find(k1) == wings.end())
			wings.insert({ k1, v1 });
		else
		{
			for (auto const& [k2, v2] : v1)
			{
				if (wings[k1].find(k2) == wings[k1].end())
					wings[k1].insert({ k2, v2 });
				else
					wings[k1][k2] = v2;
			}
		}
	}

	rebuildWingOverrides();
}

bool WingManager::initialize() noexcept
{
	auto patternAddrWings = (void*)AddressBook::Get().GetRaw(AddressId::Hook_WingDisplay);
	if (patternAddrWings == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("patternAddrWings = %x", patternAddrWings);

	if (!Hook((BYTE*)patternAddrWings, (BYTE*)hk_wingsDisplay, 9))
	{
		Logger::Error("Failed hooking");
		return false;
	}

	jmpback = AddressBook::Get().GetRaw(AddressId::Hook_WingJmpback);
	if (jmpback == NULL)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("jmpback = %x", jmpback);

	Logger::Success("Successfully initialized");
	return true;
}

bool WingManager::unload() noexcept
{
    return false; // todo
}

void WingManager::tick() noexcept
{}
