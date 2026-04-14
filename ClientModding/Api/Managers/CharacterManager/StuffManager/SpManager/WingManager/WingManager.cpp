#include "WingManager.h"
#include "DefaultWing.h"
#include "../../../../../../MemoryHelper/Patch.h"
#include "../../../../../../Resolver/AddressBook.h"
#include "../../../../../DelphiClasses/TNTSpecialWingFx.h"
#include <cstring>
#include <unordered_map>
#include <unordered_set>

namespace
{
	constexpr unsigned int WING_PRERESOLVE_HOOK_SIZE = 18;
	constexpr unsigned int WING_PRERESOLVE_STYLE_MAX_OFFSET = 4;
	constexpr unsigned int WING_PRERESOLVE_JA_OPCODE_OFFSET = 5;
	constexpr unsigned int WING_PRERESOLVE_JA_REL32_OFFSET = 7;
	constexpr unsigned int WING_PRERESOLVE_JMP_TABLE_OPCODE_OFFSET = 11;
	constexpr unsigned int WING_PRERESOLVE_JMP_TABLE_DISP32_OFFSET = 14;
	constexpr unsigned int WING_TAIL_PROLOGUE_SIZE = 13;
	constexpr unsigned int WING_TAIL_INIT_CALL_OPCODE_OFFSET = 8;
	constexpr unsigned int WING_TAIL_INIT_CALL_REL32_OFFSET = WING_TAIL_INIT_CALL_OPCODE_OFFSET + 1;
	constexpr size_t WING_DEBUG_LOG_BUDGET = 32;

	uint32_t wingPreResolveStyleMax;
	uintptr_t wingPreResolveOutOfRange;
	uintptr_t wingPreResolveJumpTable;
	wingId wingPreResolveResult = -1;
	uintptr_t wingTailSuccess;
	uintptr_t wingTailInitCall;
	uintptr_t wingTailContinue;
	BYTE wingTailOriginalBytes[WING_TAIL_PROLOGUE_SIZE]{};
	wingsMap wings = defaultWings;
	std::unordered_map<wingId, wingId> wingOverridesByDefaultId;
	std::unordered_set<uint64_t> loggedWingPreResolveKeys;
	std::unordered_map<wingId, wingId> loggedWingRemaps;

	[[nodiscard]] bool isStockTailHookStyle(wingStyleId style) noexcept
	{
		return style >= NO_SKIN && style <= RETRO_CYAN_WING;
	}

	[[nodiscard]] bool isSupportedWingEffectId(wingId id) noexcept
	{
		return id >= 0 && id < 9000;
	}

	[[nodiscard]] wingId readWingStyle(const TNTSpecialWingFx* wing) noexcept
	{
		return *reinterpret_cast<const wingId*>(reinterpret_cast<const char*>(wing) + 0x10);
	}

	[[nodiscard]] int32_t readWeirdCounter(const TNTSpecialWingFx* wing) noexcept
	{
		return *reinterpret_cast<const int32_t*>(reinterpret_cast<const char*>(wing) + 0x0C);
	}

	[[nodiscard]] uint64_t makeWingPreResolveKey(wingStyleId style, wingLevel level) noexcept
	{
		return (static_cast<uint64_t>(static_cast<uint32_t>(style)) << 32) |
			static_cast<uint32_t>(level);
	}

	void logWingPreResolve(wingStyleId style, wingLevel level, wingId desiredId) noexcept
	{
		if (loggedWingPreResolveKeys.size() >= WING_DEBUG_LOG_BUDGET)
			return;

		const auto key = makeWingPreResolveKey(style, level);
		const auto [it, inserted] = loggedWingPreResolveKeys.insert(key);
		if (!inserted)
			return;

		if (desiredId == -1)
		{
			Logger::Log("WingManager pre-resolve observed: style=%d level=%d (no direct override)",
				style,
				level);
			return;
		}

		Logger::Log("WingManager pre-resolve override: style=%d level=%d -> displayId=%d",
			style,
			level,
			desiredId);
	}

	void logWingRemap(wingId rawWingId, wingId remappedWingId, int32_t weirdCounter) noexcept
	{
		if (loggedWingRemaps.size() >= WING_DEBUG_LOG_BUDGET)
			return;

		auto [it, inserted] = loggedWingRemaps.insert({ rawWingId, remappedWingId });
		if (!inserted && it->second == remappedWingId)
			return;

		if (!inserted)
			it->second = remappedWingId;

		Logger::Log("WingManager remap hit: rawWingId=%d -> remappedWingId=%d weirdCounter=%d",
			rawWingId,
			remappedWingId,
			weirdCounter);
	}

	[[nodiscard]] bool tryFindWingIdForLevel(const levelToId& levels, wingLevel level, wingId& outWingId) noexcept
	{
		const auto it = levels.find(level);
		if (it == levels.end())
			return false;

		outWingId = it->second;
		return true;
	}

	[[nodiscard]] wingId resolveWingPreOverride(wingStyleId style, wingLevel level) noexcept
	{
		wingId desiredId = -1;

		const auto desiredStyleIt = wings.find(style);
		if (desiredStyleIt != wings.end() && tryFindWingIdForLevel(desiredStyleIt->second, level, desiredId))
		{
			const auto defaultStyleIt = defaultWings.find(style);
			if (defaultStyleIt != defaultWings.end())
			{
				wingId defaultId = -1;
				if (tryFindWingIdForLevel(defaultStyleIt->second, level, defaultId) && defaultId == desiredId)
					desiredId = -1;
			}
		}
		else
		{
			desiredId = -1;
		}

		logWingPreResolve(style, level, desiredId);
		return desiredId;
	}

	wingId __cdecl preResolveWingDisplay(TNTSpecialWingFx* wing, wingStyleId style, wingLevel level) noexcept
	{
		(void)wing;
		return resolveWingPreOverride(style, level);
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

		const auto rawWingId = readWingStyle(wing);
		const auto weirdCounter = readWeirdCounter(wing);

		auto it = wingOverridesByDefaultId.find(rawWingId);
		if (it == wingOverridesByDefaultId.end())
			return;

		logWingRemap(rawWingId, it->second, weirdCounter);

		wing->setWingStyle(it->second);
		if (it->second == -1)
			wing->setWeirdCounter(-1);
	}

	void __declspec(naked) hk_wingPreResolve() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push ecx;
			push eax;
			push ebx;

			call preResolveWingDisplay;
			add esp, 12;

			mov dword ptr [wingPreResolveResult], eax;

			popfd;
			popad;

			mov edx, dword ptr [wingPreResolveResult];
			cmp edx, -1;
			je dispatch_original;

			mov dword ptr [ebx + 0x10], edx;
			jmp dword ptr [wingTailSuccess];

		dispatch_original:
			mov edx, eax;
			cmp edx, dword ptr [wingPreResolveStyleMax];
			ja dispatch_out_of_range;

			mov eax, dword ptr [wingPreResolveJumpTable];
			jmp dword ptr [eax + edx * 4];

		dispatch_out_of_range:
			jmp dword ptr [wingPreResolveOutOfRange];
		}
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

			push -1;
			xor ecx, ecx;
			xor edx, edx;
			mov eax, ebx;
			call dword ptr [wingTailInitCall];

			jmp dword ptr [wingTailContinue];
		}
	}

	[[nodiscard]] bool isValidWingPreResolvePrologue(const BYTE* address) noexcept
	{
		return address != nullptr &&
			address[WING_PRERESOLVE_JA_OPCODE_OFFSET] == 0x0F &&
			address[WING_PRERESOLVE_JA_OPCODE_OFFSET + 1] == 0x87 &&
			address[WING_PRERESOLVE_JMP_TABLE_OPCODE_OFFSET] == 0xFF &&
			address[WING_PRERESOLVE_JMP_TABLE_OPCODE_OFFSET + 1] == 0x24 &&
			address[WING_PRERESOLVE_JMP_TABLE_OPCODE_OFFSET + 2] == 0x95;
	}

	[[nodiscard]] BYTE* resolveWingPreResolveAddress() noexcept
	{
		auto* address = reinterpret_cast<BYTE*>(AddressBook::Get().GetRaw(AddressId::Hook_WingPreResolve));
		if (isValidWingPreResolvePrologue(address))
			return address;

		if (address != nullptr)
		{
			Logger::Log(
				"WingPreResolve address %p failed validation; asking AddressBook to refresh the pattern",
				address);
		}

		if (!AddressBook::Get().RefreshPattern(AddressId::Hook_WingPreResolve))
			return nullptr;

		auto* refreshed = reinterpret_cast<BYTE*>(AddressBook::Get().GetRaw(AddressId::Hook_WingPreResolve));
		if (isValidWingPreResolvePrologue(refreshed))
		{
			Logger::Log("WingPreResolve refresh recovered address %p", refreshed);
			return refreshed;
		}

		if (refreshed != nullptr)
			Logger::Log("WingPreResolve refresh found %p but validation still failed", refreshed);

		return nullptr;
	}
}

WingManager::WingManager(const WingManagerConfig& Config) noexcept
	: Manager(Config, "WingManager")
{
	for (auto const& [k1, v1] : config.AdditionalWings)
	{
		if (!isStockTailHookStyle(k1))
		{
			Logger::Log(
				"Configured wing style %d uses a non-stock slot. WingManager will try to resolve it on the pre-dispatch style hook; "
				"if the client/server never passes style %d to that resolver, it will still fall back to a stock family.",
				k1,
				k1);
		}

		for (auto const& [k2, v2] : v1)
		{
			if (!isSupportedWingEffectId(v2))
			{
				Logger::Error(
					"Wing style %d level %d maps to unsupported effect id %d. The attach path at 0x5824D0 rejects ids >= 9000, "
					"so the client will accept the style but render no wings.",
					k1,
					k2,
					v2);
			}
		}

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
	auto patternAddrWingPreResolve = resolveWingPreResolveAddress();
	const bool enableWingPreResolveHook = patternAddrWingPreResolve != nullptr;
	Logger::Log("patternAddrWingPreResolve = %x", patternAddrWingPreResolve);

	if (enableWingPreResolveHook)
	{
		const auto wingPreResolveStart = reinterpret_cast<uintptr_t>(patternAddrWingPreResolve);
		const auto outOfRangeRel32 = *reinterpret_cast<const int32_t*>(patternAddrWingPreResolve + WING_PRERESOLVE_JA_REL32_OFFSET);
		wingPreResolveStyleMax = patternAddrWingPreResolve[WING_PRERESOLVE_STYLE_MAX_OFFSET];
		wingPreResolveOutOfRange = wingPreResolveStart + 11 + outOfRangeRel32;
		wingPreResolveJumpTable = *reinterpret_cast<const uint32_t*>(patternAddrWingPreResolve + WING_PRERESOLVE_JMP_TABLE_DISP32_OFFSET);
		Logger::Log("wingPreResolveStyleMax = %u", wingPreResolveStyleMax);
		Logger::Log("wingPreResolveOutOfRange = %x", wingPreResolveOutOfRange);
		Logger::Log("wingPreResolveJumpTable = %x", wingPreResolveJumpTable);
	}
	else
	{
		Logger::Log(
			"WingPreResolve hook is unavailable for this client build. Continuing in WingDisplay-only mode; "
			"non-stock wing style pre-dispatch remaps will be disabled.");
	}

	auto patternAddrWings = reinterpret_cast<BYTE*>(AddressBook::Get().GetRaw(AddressId::Hook_WingDisplay));
	if (patternAddrWings == nullptr)
	{
		Logger::Error("Failed scanning WingDisplay pattern");
		return false;
	}
	Logger::Log("patternAddrWings = %x", patternAddrWings);
	wingTailSuccess = reinterpret_cast<uintptr_t>(patternAddrWings);

	std::memcpy(wingTailOriginalBytes, patternAddrWings, WING_TAIL_PROLOGUE_SIZE);

	if (wingTailOriginalBytes[WING_TAIL_INIT_CALL_OPCODE_OFFSET] != 0xE8)
	{
		Logger::Error("Unexpected WingDisplay prologue: expected CALL opcode at +%u, got 0x%02X",
			WING_TAIL_INIT_CALL_OPCODE_OFFSET,
			static_cast<unsigned int>(wingTailOriginalBytes[WING_TAIL_INIT_CALL_OPCODE_OFFSET]));
		return false;
	}

	const auto tailStart = reinterpret_cast<uintptr_t>(patternAddrWings);
	const auto tailInitRel32 = *reinterpret_cast<const int32_t*>(wingTailOriginalBytes + WING_TAIL_INIT_CALL_REL32_OFFSET);
	wingTailInitCall = tailStart + WING_TAIL_PROLOGUE_SIZE + tailInitRel32;
	wingTailContinue = tailStart + WING_TAIL_PROLOGUE_SIZE;
	Logger::Log("wingTailInitCall = %x", wingTailInitCall);
	Logger::Log("wingTailContinue = %x", wingTailContinue);

	if (enableWingPreResolveHook &&
		!Hook(patternAddrWingPreResolve, (BYTE*)hk_wingPreResolve, WING_PRERESOLVE_HOOK_SIZE))
	{
		Logger::Error("Failed hooking WingPreResolve");
		return false;
	}

	if (!Hook(patternAddrWings, (BYTE*)hk_wingsDisplay, WING_TAIL_PROLOGUE_SIZE))
	{
		Logger::Error("Failed hooking WingDisplay");
		return false;
	}

	Logger::Success("Successfully initialized");
	return true;
}

bool WingManager::unload() noexcept
{
    return false; // todo
}

void WingManager::tick() noexcept
{}
