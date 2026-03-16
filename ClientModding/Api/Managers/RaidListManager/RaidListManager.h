#pragma once

#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../Manager.h"
#include "../PacketManager/PacketManager.h"
#include "NativeRaidCatalog.h"
#include "RaidListConfig.h"

class RaidListManager;
[[nodiscard]] std::optional<std::string> ResolveRaidPublishTitleOverrideForHook(
	const RaidListManager& Manager,
	const uint8_t* Destination,
	std::string_view Title);

class RaidListManager : public Manager<RaidListManagerConfig>
{
public:
	[[nodiscard]] explicit RaidListManager(const RaidListManagerConfig& Config, PacketManager& PacketManager) noexcept;

	void SetCustomCatalog(const RaidListCatalog& Catalog, RaidListMergeMode MergeMode = RaidListMergeMode::Replace);
	void SetCustomPublishCatalog(const RaidPublishCatalog& Catalog, RaidListMergeMode MergeMode = RaidListMergeMode::Replace);
	[[nodiscard]] RaidListCatalog GetNativeCatalog(RaidListHeader Header = RaidListHeader::Standard) const;
	[[nodiscard]] RaidListCatalog GetClientCatalog() const;
	[[nodiscard]] RaidListCatalog GetCustomCatalog() const;
	[[nodiscard]] RaidPublishCatalog GetClientPublishCatalog() const;
	[[nodiscard]] RaidPublishCatalog GetCustomPublishCatalog() const;
	[[nodiscard]] bool CloneNativePageToCustom(RaidListHeader Header, int RaidType, RaidListMergeMode MergeMode = RaidListMergeMode::Replace);
	[[nodiscard]] bool CloneClientPageToCustom(RaidListHeader Header, int RaidType, RaidListMergeMode MergeMode = RaidListMergeMode::Replace);
	[[nodiscard]] bool CloneClientPublishPageToCustom(int Type, RaidListMergeMode MergeMode = RaidListMergeMode::Replace);

	void AddCustomRaid(RaidListHeader Header, int RaidType, const RaidListEntry& Entry, RaidListMergeMode MergeMode = RaidListMergeMode::Append);
	[[nodiscard]] bool UpdateCustomRaid(RaidListHeader Header, int RaidType, int RaidId, const RaidListEntry& Entry);
	[[nodiscard]] bool RemoveCustomRaid(RaidListHeader Header, int RaidType, int RaidId);
	void SetCustomPage(const CustomRaidListPage& CustomPage);
	void AddCustomPublishedRaid(int Type, const RaidPublishEntry& Entry, RaidListMergeMode MergeMode = RaidListMergeMode::Append);
	[[nodiscard]] bool UpdateCustomPublishedRaid(int Type, int RaidType, const std::string& LeaderName, const RaidPublishEntry& Entry);
	[[nodiscard]] bool RemoveCustomPublishedRaid(int Type, int RaidType, const std::string& LeaderName);
	void SetCustomPublishPage(const CustomRaidPublishPage& CustomPage);
	void ClearCustomPage(RaidListHeader Header, int RaidType);
	void ClearCustomPublishPage(int Type);
	void ShowPage(const RaidListPage& Page);
	void ShowPublishPage(const RaidPublishPage& Page);
	[[nodiscard]] bool ShowCustomPage(RaidListHeader Header, int RaidType);
	[[nodiscard]] bool ShowCustomPublishPage(int Type);

	[[nodiscard]] std::optional<RaidListPage> GetLastPage(RaidListHeader Header, int RaidType) const;
	[[nodiscard]] std::optional<RaidPublishPage> GetLastPublishPage(int Type) const;
	[[nodiscard]] std::string ExportClientCatalogAsCpp(const std::string& VariableName = "raidCatalog") const;
	[[nodiscard]] std::string ExportCustomCatalogAsCpp(const std::string& VariableName = "raidCatalog") const;
	[[nodiscard]] std::string ExportClientPublishCatalogAsCpp(const std::string& VariableName = "raidPublishCatalog") const;
	[[nodiscard]] std::string ExportCustomPublishCatalogAsCpp(const std::string& VariableName = "raidPublishCatalog") const;

	[[nodiscard]] static std::string ToPacketHeader(RaidListHeader Header);
	[[nodiscard]] static std::string ToPublishPacketHeader();

private:
	using PageKey = std::pair<RaidListHeader, int>;

	[[nodiscard]] bool initialize() noexcept override;
	[[nodiscard]] bool unload() noexcept override;
	void tick() noexcept override;

	void onRaidListPacket(RaidListHeader Header, std::string& Packet);
	void onRaidPublishPacket(std::string& Packet);

	[[nodiscard]] static int GetMaxEntries(RaidListHeader Header) noexcept;
	[[nodiscard]] static std::optional<RaidListPage> GetNativePage(RaidListHeader Header, int RaidType);
	[[nodiscard]] static std::optional<RaidListPage> ParsePacket(RaidListHeader Header, const std::string& Packet);
	[[nodiscard]] static std::optional<RaidPublishPage> ParsePublishPacket(const std::string& Packet);
	[[nodiscard]] static RaidListPage NormalizePage(const RaidListPage& Page);
	[[nodiscard]] static RaidPublishPage NormalizePublishPage(const RaidPublishPage& Page);
	[[nodiscard]] static std::string SerializePacket(const RaidListPage& Page);
	[[nodiscard]] static std::string SerializePublishPacket(const RaidPublishPage& Page);

	void captureClientPageMetadata(const PageKey& Key);
	void applyDisplayedPageMetadata(const PageKey& Key);
	void applyDisplayedPublishTitles(int Type);
	[[nodiscard]] std::optional<std::wstring> resolveRaidPrimaryLabel(int RaidType) const;
	[[nodiscard]] std::optional<int> resolveRaidTypeFromPublishedTitle(std::wstring_view Title) const;
	[[nodiscard]] std::optional<std::string> resolvePublishedTitleOverride(
		const uint8_t* Destination,
		std::string_view Title) const;
	void queueInjectedPacket(const PageKey& Key, const std::string& Packet);
	void queueInjectedPublishPacket(const std::string& Packet);
	void queueUiCapture(const PageKey& Key);
	void queueUiApply(const PageKey& Key);
	void queuePublishUiApply(int Type);
	[[nodiscard]] bool shouldIgnoreInjectedPacket(const std::string& Packet);
	friend std::optional<std::string> ResolveRaidPublishTitleOverrideForHook(
		const RaidListManager& Manager,
		const uint8_t* Destination,
		std::string_view Title);

	enum class PendingUiActionType
	{
		CaptureClientMetadata,
		ApplyDisplayedMetadata,
	};

	struct PendingUiAction
	{
		PendingUiActionType Type;
		PageKey Key;
	};

	struct PendingInjectedPacket
	{
		PageKey Key;
		std::string Packet;
	};

	struct PageLabelStorage
	{
		std::vector<uint8_t> PrimaryText;
		std::vector<uint8_t> SecondaryText;
	};

	PacketManager& packetManager;
	mutable std::mutex mutex;
	std::map<PageKey, RaidListPage> clientPages;
	std::map<PageKey, RaidListPage> lastPages;
	std::map<PageKey, CustomRaidListPage> customPages;
	std::map<int, RaidPublishPage> clientPublishPages;
	std::map<int, RaidPublishPage> lastPublishPages;
	std::map<int, CustomRaidPublishPage> customPublishPages;
	std::map<PageKey, PageLabelStorage> pageLabelStorage;
	std::map<int, std::vector<std::vector<uint8_t>>> publishRowLabelStorage;
	std::deque<PendingUiAction> pendingUiActions;
	std::deque<PendingInjectedPacket> pendingInjectedPackets;
	std::deque<std::string> pendingInjectedPublishPackets;
	std::deque<int> pendingPublishUiApplies;
	std::deque<std::string> ignoredInjectedPackets;
	int activePublishPageType{ -1 };
	bool isInitialized{ false };
};
