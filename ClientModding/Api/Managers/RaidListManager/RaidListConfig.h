#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

enum class RaidListHeader
{
	Standard,
	StandardHd,
	Family,
	FamilyHd,
	Sky,
	Variant,
	SkyVariant,
};

enum class RaidListMergeMode
{
	Append,
	Replace,
};

struct RaidListEntry
{
	int MinLevel{ 0 };
	int MaxLevel{ 0 };
	// These three values feed the native icon/resource resolver used by the stock raid list.
	int VisualPrimary{ 0 };
	int VisualSecondary{ 0 };
	std::string Name;
	int VisualTertiary{ 0 };
	// Native follow-up packets (raidfhp/raidfmp) key off this identifier.
	int RaidId{ 0 };
	// This is the numeric slot the client prints in the raid list.
	int MemberCount{ 0 };
};

struct RaidListPage
{
	RaidListHeader Header{ RaidListHeader::Standard };
	int FilterStart{ 0 };
	int FilterEnd{ 0 };
	int RaidType{ 0 };
	std::vector<RaidListEntry> Entries;
	std::optional<std::string> RowName;
	std::optional<std::wstring> PrimaryLabel;
	std::optional<std::wstring> SecondaryLabel;

	[[nodiscard]] const RaidListEntry* FindEntry(int RaidId) const noexcept
	{
		for (const auto& entry : Entries)
		{
			if (entry.RaidId == RaidId)
				return &entry;
		}

		return nullptr;
	}

	[[nodiscard]] RaidListEntry* FindEntry(int RaidId) noexcept
	{
		for (auto& entry : Entries)
		{
			if (entry.RaidId == RaidId)
				return &entry;
		}

		return nullptr;
	}

	[[nodiscard]] RaidListEntry& GetOrCreateEntry(int RaidId) noexcept
	{
		if (auto* entry = FindEntry(RaidId))
			return *entry;

		Entries.push_back({});
		Entries.back().RaidId = RaidId;
		return Entries.back();
	}

	[[nodiscard]] bool RemoveEntry(int RaidId) noexcept
	{
		const auto it = std::remove_if(Entries.begin(), Entries.end(),
			[RaidId](const RaidListEntry& entry) { return entry.RaidId == RaidId; });

		if (it == Entries.end())
			return false;

		Entries.erase(it, Entries.end());
		return true;
	}
};

struct RaidListCatalog
{
	std::vector<RaidListPage> Pages;

	[[nodiscard]] const RaidListPage* FindPage(RaidListHeader Header, int RaidType) const noexcept
	{
		for (const auto& page : Pages)
		{
			if (page.Header == Header && page.RaidType == RaidType)
				return &page;
		}

		return nullptr;
	}

	[[nodiscard]] RaidListPage* FindPage(RaidListHeader Header, int RaidType) noexcept
	{
		for (auto& page : Pages)
		{
			if (page.Header == Header && page.RaidType == RaidType)
				return &page;
		}

		return nullptr;
	}

	[[nodiscard]] RaidListPage& GetOrCreatePage(RaidListHeader Header, int RaidType) noexcept
	{
		if (auto* page = FindPage(Header, RaidType))
			return *page;

		Pages.push_back({ Header, 0, 0, RaidType, {} });
		return Pages.back();
	}
};

struct RaidPublishEntry
{
	int RaidType{ 0 };
	int MinLevel{ 0 };
	int MaxLevel{ 0 };
	std::string LeaderName;
	int LeaderLevel{ 0 };
	int LeaderMorph{ -1 };
	int LeaderClass{ 0 };
	int LeaderGender{ 0 };
	int MemberCount{ 0 };
	int LeaderHeroLevel{ 0 };
};

struct RaidPublishPage
{
	int Type{ 0 };
	std::vector<RaidPublishEntry> Entries;

	[[nodiscard]] const RaidPublishEntry* FindEntry(int RaidType, const std::string& LeaderName) const noexcept
	{
		for (const auto& entry : Entries)
		{
			if (entry.RaidType == RaidType && entry.LeaderName == LeaderName)
				return &entry;
		}

		return nullptr;
	}

	[[nodiscard]] RaidPublishEntry* FindEntry(int RaidType, const std::string& LeaderName) noexcept
	{
		for (auto& entry : Entries)
		{
			if (entry.RaidType == RaidType && entry.LeaderName == LeaderName)
				return &entry;
		}

		return nullptr;
	}

	[[nodiscard]] RaidPublishEntry& GetOrCreateEntry(int RaidType, const std::string& LeaderName) noexcept
	{
		if (auto* entry = FindEntry(RaidType, LeaderName))
			return *entry;

		Entries.push_back({});
		Entries.back().RaidType = RaidType;
		Entries.back().LeaderName = LeaderName;
		return Entries.back();
	}

	[[nodiscard]] bool RemoveEntry(int RaidType, const std::string& LeaderName) noexcept
	{
		const auto it = std::remove_if(Entries.begin(), Entries.end(),
			[RaidType, &LeaderName](const RaidPublishEntry& entry)
			{
				return entry.RaidType == RaidType && entry.LeaderName == LeaderName;
			});

		if (it == Entries.end())
			return false;

		Entries.erase(it, Entries.end());
		return true;
	}
};

struct RaidPublishCatalog
{
	std::vector<RaidPublishPage> Pages;

	[[nodiscard]] const RaidPublishPage* FindPage(int Type) const noexcept
	{
		for (const auto& page : Pages)
		{
			if (page.Type == Type)
				return &page;
		}

		return nullptr;
	}

	[[nodiscard]] RaidPublishPage* FindPage(int Type) noexcept
	{
		for (auto& page : Pages)
		{
			if (page.Type == Type)
				return &page;
		}

		return nullptr;
	}

	[[nodiscard]] RaidPublishPage& GetOrCreatePage(int Type) noexcept
	{
		if (auto* page = FindPage(Type))
			return *page;

		Pages.push_back({});
		Pages.back().Type = Type;
		return Pages.back();
	}
};

struct CustomRaidListPage
{
	RaidListPage Page;
	RaidListMergeMode MergeMode{ RaidListMergeMode::Append };
};

struct CustomRaidPublishPage
{
	RaidPublishPage Page;
	RaidListMergeMode MergeMode{ RaidListMergeMode::Append };
};

struct RaidListManagerConfig
{
	bool Enabled{ true };
	RaidListCatalog CustomCatalog;
	RaidListMergeMode CustomCatalogMergeMode{ RaidListMergeMode::Replace };
	std::vector<CustomRaidListPage> CustomPages;
	RaidPublishCatalog CustomPublishCatalog;
	RaidListMergeMode CustomPublishCatalogMergeMode{ RaidListMergeMode::Replace };
	std::vector<CustomRaidPublishPage> CustomPublishPages;
};
