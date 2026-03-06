#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "DraggableSlot.h"

class TLBSWidget;
class TEWCustomFormWidget;
class TEWCustomPanelWidget;
class TEWGraphicButtonWidget;
class TEWLabel;
class TEWControlWidgetEX;
class TNTIconWidget;
class TNTDragIconWidget;
class ScrollBar;
class PacketManager;

class MissionWidget : public DraggableSlot
{
public:
	[[nodiscard]] bool Initialize(TLBSWidget* parent, PacketManager* packetManager);
	void EnqueueCustomPacket(const std::string& packet);
	void Tick();
	void Hide();
	void HandleLoserModeClicked();
	void HandleStartClicked();
	void HandleRecordClicked();
	[[nodiscard]] bool IsVisible() const noexcept;
	[[nodiscard]] bool ShouldCloseOnEscape() const noexcept;
	[[nodiscard]] TEWCustomFormWidget* GetWidget() const noexcept { return widget_; }
	[[nodiscard]] TNTIconWidget* GetSideIcon() const noexcept { return sideIcon_; }
	[[nodiscard]] TEWControlWidgetEX* GetSideArtControl() const noexcept { return missionTypeIcon_; }
	[[nodiscard]] TEWControlWidgetEX* GetMissionTypeIcon() const noexcept { return missionTypeIcon_; }
	[[nodiscard]] TEWLabel* GetTitleLabel() const noexcept { return headerLabel_; }
	[[nodiscard]] TEWLabel* GetDescriptionLabel() const noexcept { return descriptionLabel_; }

private:
	struct RewardEntry
	{
		int vnum{ 0 };
		int count{ 0 };
	};

	struct PendingMissionUpdate
	{
		int missionGroup{ 0 };
		int missionKind{ 0 };
		int missionState{ 0 };
		int minimumLevel{ 0 };
		int maximumLevel{ 0 };
		int requiredItemVnum{ 0 };
		int requiredItemCount{ 0 };
		std::array<RewardEntry, 5> topRewards{};
		std::array<RewardEntry, 2> specialRewards{};
		std::array<RewardEntry, 3> bonusRewards{};
		std::string titleUtf8;
		std::string bodyUtf8;
		std::string footerUtf8;
	};

	[[nodiscard]] bool ensureWidget();
	[[nodiscard]] bool createWidgetTree();
	void applyUpdate(const PendingMissionUpdate& update);
	void syncDynamicText();
	void refreshDescriptionViewport();
	void resetDynamicState();
	void tickRewardSlotRightClick() noexcept;
	void applyRewardSlotVisualStyleFromLiveTree() noexcept;
	[[nodiscard]] bool bootstrapRewardSlotNativeInfoRouting() noexcept;
	[[nodiscard]] bool syncRewardSlotRoutingFromInventoryMatch(TNTDragIconWidget* slot, IconProperties* icon, int flatIndex) noexcept;
	void updateEscapeActivation() noexcept;
	void centerInParent();
	void bringToFront() const;
	void sendConfiguredPacket(std::string_view packet) const;
	[[nodiscard]] bool isFrontmostSavedWindow() const noexcept;
	[[nodiscard]] bool isOnlyVisibleSavedWindow() const noexcept;
	[[nodiscard]] bool isCursorInsideMissionWindow() const noexcept;
	[[nodiscard]] bool hasHigherVisibleSiblingAtCursor() const noexcept;
	[[nodiscard]] static bool TryParseCustomPacket(const std::string& packet, PendingMissionUpdate& outUpdate);
	[[nodiscard]] const char* dragSlotLogTag() const noexcept override;
	[[nodiscard]] TNTDragIconWidget* getTopDragSlotWidget() const noexcept override;
	void onTopDragSlotDrop(TNTDragIconWidget* slot, TNTIconWidget* senderWidget, IconProperties* sourceIcon) override;
	void onTopDragSlotClickRelease(TNTDragIconWidget* slot, void* sender) noexcept override;

private:
	PacketManager* packetManager_{ nullptr };
	TLBSWidget* requestedParent_{ nullptr };
	TLBSWidget* widgetParent_{ nullptr };
	TEWCustomFormWidget* widget_{ nullptr };
	TEWCustomPanelWidget* bodyPanel_{ nullptr };
	TEWGraphicButtonWidget* closeButton_{ nullptr };
	TEWCustomPanelWidget* rewardPanelTop_{ nullptr };
	TEWCustomPanelWidget* rewardPanelMiddle_{ nullptr };
	TEWCustomPanelWidget* actionPanelBottom_{ nullptr };
	TEWGraphicButtonWidget* primaryActionButton_{ nullptr };
	TEWGraphicButtonWidget* secondaryActionButtons_[2]{};
	TEWLabel* summaryLabel_{ nullptr };
	TEWLabel* headerLabel_{ nullptr };
	TEWLabel* descriptionLabel_{ nullptr };
	TEWLabel* progressRangeLabel_{ nullptr };
	TEWLabel* progressAmountLabel_{ nullptr };
	TEWLabel* missionTypeLabel_{ nullptr };
	TEWControlWidgetEX* missionTypeIcon_{ nullptr };
	ScrollBar* descriptionScrollBar_{ nullptr };
	TNTIconWidget* progressStatusIcon_{ nullptr };
	TNTDragIconWidget* rewardIconsTop_[5]{};
	TNTDragIconWidget* rewardIconsMiddleLeft_[2]{};
	TNTDragIconWidget* rewardIconsMiddleRight_[3]{};
	TEWLabel* rewardCountLabelsTop_[5]{};
	TEWLabel* rewardCountLabelsMiddleLeft_[2]{};
	TEWLabel* rewardCountLabelsMiddleRight_[3]{};
	TNTIconWidget* sideIcon_{ nullptr };
	std::wstring titleText_;
	std::wstring summaryText_;
	std::wstring descriptionText_;
	std::wstring descriptionFullText_;
	std::string descriptionAnsiText_;
	std::wstring missionTypeText_{ L"Mission" };
	std::wstring progressRangeText_;
	std::wstring progressAmountText_;
	int16_t descriptionFirstVisibleLine_{ 0 };
	std::vector<std::wstring> descriptionWrappedLines_;
	std::vector<uint8_t> titleTextStorage_;
	std::vector<uint8_t> summaryTextStorage_;
	std::vector<uint8_t> descriptionTextStorage_;
	std::vector<uint8_t> missionTypeTextStorage_;
	std::vector<uint8_t> progressRangeTextStorage_;
	std::vector<uint8_t> progressAmountTextStorage_;
	std::array<std::vector<uint8_t>, 5> rewardCountTextStorageTop_{};
	std::array<std::vector<uint8_t>, 2> rewardCountTextStorageMiddleLeft_{};
	std::array<std::vector<uint8_t>, 3> rewardCountTextStorageMiddleRight_{};
	std::mutex pendingMutex_;
	std::vector<PendingMissionUpdate> pendingUpdates_;
	bool escapeArmed_{ false };
	bool wasLeftMouseDown_{ false };
	bool rewardRightClickWasDown_{ false };
	uint32_t rewardRightClickLastHandledTick_{ 0 };
	bool rewardSlotVisualStyleCopied_{ false };
	bool rewardNativeInfoRoutingBootstrapped_{ false };
	int16_t rewardNativeInfoSlotType_{ 0 };
	int16_t rewardNativeInfoSlotSubType_{ 0 };
	uint8_t rewardNativeInfoGridBehavior_{ 0 };
};
