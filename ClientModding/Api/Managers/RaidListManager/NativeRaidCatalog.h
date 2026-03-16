#pragma once

#include <optional>
#include <string>
#include <vector>

#include "RaidListConfig.h"

struct NativeRaidDefinition
{
	int RaidType{ 0 };
	const char* InternalName{ "" };
	const wchar_t* DisplayName{ L"" };
	std::optional<int> MinimumLevel;
	std::optional<int> MaximumLevel;
	std::optional<int> MinimumHeroLevel;
	std::optional<int> MaximumHeroLevel;
	std::optional<int> MinimumParticipants;
	std::optional<int> MaximumParticipants;

	[[nodiscard]] RaidListPage ToPage(RaidListHeader Header = RaidListHeader::Standard) const
	{
		RaidListPage page;
		page.Header = Header;
		page.FilterStart = MinimumLevel.value_or(MinimumHeroLevel.value_or(0));
		page.FilterEnd = MaximumLevel.value_or(MaximumHeroLevel.value_or(0));
		page.RaidType = RaidType;
		page.PrimaryLabel = std::wstring(DisplayName);
		return page;
	}
};

[[nodiscard]] inline const std::vector<NativeRaidDefinition>& GetClientNativeRaidDefinitions() noexcept
{
	static const std::vector<NativeRaidDefinition> definitions =
	{
		{ 0, "Worldie", L"Worldie raid", 30, 99, 0, 70, 1, 15 },
		{ 1, "Ginseng", L"Ginseng", 40, 59, 0, 80, 5, 15 },
		{ 2, "Castra", L"Dark Castra", 50, 69, 0, 80, 5, 15 },
		{ 3, "GiantBlackSpider", L"Giant Black Spider", 60, 79, 0, 80, 5, 15 },
		{ 4, "Slade", L"Massive Slade", 70, 89, 0, 80, 5, 15 },
		{ 5, "ChickenKing", L"Chicken King", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 6, "Namaju", L"Namaju", 50, 99, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 7, "Grasslin", L"Grasslin", 20, 99, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 8, "Snowman", L"Snowman", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 9, "RobberGang", L"Desert Robber Band", 80, 99, 0, 80, 5, 15 },
		{ 10, "JackOLantern", L"Jack O'Lantern", 20, 99, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 11, "ChickenQueen", L"Chicken Queen", 20, 99, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 12, "Pirate", L"Pete O'Peng", 20, 99, std::nullopt, std::nullopt, 10, std::nullopt },
		{ 13, "Kertos", L"Kertos the Demon Dog", 80, 99, 0, 80, 5, 15 },
		{ 14, "Valakus", L"Valakus King of Fire", 80, 99, 0, 80, 5, 15 },
		{ 15, "Grenigas", L"Fire God Grenigas", 80, 99, 0, 80, 5, 15 },
		{ 16, "LordDraco", L"Lord Draco", 80, 99, 0, 80, 5, 15 },
		{ 17, "Glacerus", L"Glacerus the Ice Cold", 80, 99, 0, 80, 5, 15 },
		{ 18, "Foxy", L"Foxy", 20, 99, std::nullopt, std::nullopt, 10, std::nullopt },
		{ 19, "Maru", L"Maru", 20, 99, std::nullopt, std::nullopt, 10, std::nullopt },
		{ 20, "Laurena", L"Witch Laurena", 70, 99, std::nullopt, std::nullopt, 20, 40 },
		{ 21, "HongbiCheongbi", L"Hongbi and Cheongbi", 20, 99, std::nullopt, std::nullopt, 10, std::nullopt },
		{ 22, "LolaLopears", L"Lola Lopears", 20, 99, std::nullopt, std::nullopt, 5, 8 },
		{ 23, "Zenas", L"Zenas", 90, 99, 0, 80, 5, 20 },
		{ 24, "Erenia", L"Erenia", 90, 99, 0, 80, 5, 15 },
		{ 25, "Fernon", L"Fernon", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 26, "Fafnir", L"Fafnir", 70, 99, std::nullopt, std::nullopt, 10, std::nullopt },
		{ 27, "Yertirand", L"Twisted Yertirand", 70, 99, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 28, "MadProffesor", L"Mad Professor Macavity", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 29, "MadMarchHare", L"Mad March Hare", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 30, "Kirollas", L"Kirollas", 90, 99, 0, 80, 1, 8 },
		{ 31, "Carno", L"Carno", 90, 99, 0, 80, 1, 8 },
		{ 32, "Belial", L"Belial", 90, 99, 0, 80, 5, 15 },
		{ 33, "OverlordPaimon", L"Paimon", 90, 99, 0, 80, 5, 15 },
		{ 34, "RevenantPaimon", L"Revenant Paimon", 90, 99, 0, 80, 5, 15 },
		{ 35, "Valehir", L"Valehir", std::nullopt, std::nullopt, 20, 60, std::nullopt, std::nullopt },
		{ 36, "Alzanor", L"Alzanor", std::nullopt, std::nullopt, 20, 80, std::nullopt, std::nullopt },
		{ 38, "WeakAsgobas", L"Asgobas", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 39, "Pollutus", L"Moss Giant Pollutus", 90, 99, 0, 80, 1, 8 },
		{ 40, "Arma", L"Giant Arma", 90, 99, 0, 80, 1, 12 },
		// The client's native RaidType switch includes 41 even though the local server enum skips it.
		{ 41, "UltimateGiantArma", L"Ultimate Giant Arma", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 42, "Melon", L"Lord Melonoth", 20, 99, std::nullopt, std::nullopt, std::nullopt, 15 },
		{ 43, "Nezarun", L"Nezarun", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
		{ 44, "CrusherNezarun", L"Crusher Nezarun", std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt },
	};

	return definitions;
}

[[nodiscard]] inline const NativeRaidDefinition* FindClientNativeRaidDefinition(int RaidType) noexcept
{
	for (const auto& definition : GetClientNativeRaidDefinitions())
	{
		if (definition.RaidType == RaidType)
			return &definition;
	}

	return nullptr;
}

[[nodiscard]] inline const wchar_t* GetClientNativeRaidOriginalDisplayName(int RaidType) noexcept
{
	switch (RaidType)
	{
	case 0: return L"Mother Cuby";
	case 1: return L"Ginseng";
	case 2: return L"Dark Castra";
	case 3: return L"Giant Black Spider";
	case 4: return L"Massive Slade";
	case 5: return L"Chicken King";
	case 6: return L"Namaju";
	case 7: return L"Grasslin";
	case 8: return L"Snowman";
	case 9: return L"Desert Robber Band";
	case 10: return L"Jack O'Lantern";
	case 11: return L"Chicken Queen";
	case 12: return L"Pete O'Peng";
	case 13: return L"Kertos the Demon Dog";
	case 14: return L"Valakus King of Fire";
	case 15: return L"Fire God Grenigas";
	case 16: return L"Lord Draco";
	case 17: return L"Glacerus the Ice Cold";
	case 18: return L"Foxy";
	case 19: return L"Maru";
	case 20: return L"Witch Laurena";
	case 21: return L"Hongbi and Cheongbi";
	case 22: return L"Lola Lopears";
	case 23: return L"Zenas";
	case 24: return L"Erenia";
	case 25: return L"Fernon";
	case 26: return L"Fafnir";
	case 27: return L"Twisted Yertirand";
	case 28: return L"Mad Professor Macavity";
	case 29: return L"Mad March Hare";
	case 30: return L"Kirollas";
	case 31: return L"Carno";
	case 32: return L"Belial";
	case 33: return L"Paimon";
	case 34: return L"Revenant Paimon";
	case 35: return L"Valehir";
	case 36: return L"Alzanor";
	case 38: return L"Asgobas";
	case 39: return L"Moss Giant Pollutus";
	case 40: return L"Giant Arma";
	case 41: return L"Ultimate Giant Arma";
	case 42: return L"Lord Melonoth";
	case 43: return L"Nezarun";
	case 44: return L"Crusher Nezarun";
	default:
		return nullptr;
	}
}

[[nodiscard]] inline std::optional<RaidListPage> CreateClientNativeRaidPage(
	int RaidType,
	RaidListHeader Header = RaidListHeader::Standard)
{
	const auto* definition = FindClientNativeRaidDefinition(RaidType);
	if (definition == nullptr)
		return std::nullopt;

	return definition->ToPage(Header);
}

[[nodiscard]] inline RaidListCatalog CreateClientNativeRaidCatalog(
	RaidListHeader Header = RaidListHeader::Standard)
{
	RaidListCatalog catalog;
	for (const auto& definition : GetClientNativeRaidDefinitions())
		catalog.Pages.push_back(definition.ToPage(Header));

	return catalog;
}
