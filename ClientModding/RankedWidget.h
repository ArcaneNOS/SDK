#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

class TLBSWidget;
class TEWCaptionBar;
class TEWCustomFormWidget;
class TEWCustomPanelWidget;
class TEWGraphicButtonWidget;
class TEWLabel;
class TNTIconWidget;
class ScrollBar;
class IconProperties;

class RankedWidget
{
public:
	[[nodiscard]] bool Initialize(TLBSWidget* parent);
	void EnqueueCustomPacket(const std::string& packet);
	void Tick();
	void Hide();
	[[nodiscard]] bool IsVisible() const noexcept;

private:
	static constexpr int kVisibleRowCount = 8;
	static constexpr int kTextColumnCount = 5;

	struct RankedEntry
	{
		int iconId{ 0 };
		std::string playerName;
		std::string level;
		int playerClassId{ 0 };
		std::string rating;
		std::string wins;
		std::string losses;
	};

	struct PendingUpdate
	{
		int remainingSeconds{ -1 };
		std::vector<RankedEntry> entries;
	};

	struct RowWidgets
	{
		TEWCustomPanelWidget* panel{ nullptr };
		TEWLabel* rankLabel{ nullptr };
		TNTIconWidget* icon{ nullptr };
		TEWLabel* nameLabel{ nullptr };
		TEWLabel* levelLabel{ nullptr };
		TNTIconWidget* classIcon{ nullptr };
		TEWLabel* ratingLabel{ nullptr };
		TEWLabel* recordLabel{ nullptr };
		IconProperties* iconProperties{ nullptr };
		IconProperties* classIconProperties{ nullptr };
		std::array<std::vector<uint8_t>, kTextColumnCount> textStorage{};
	};

	[[nodiscard]] bool ensureWidget();
	[[nodiscard]] bool createWidgetTree();
	void applyUpdate(const PendingUpdate& update);
	void applyVisibleRows();
	void updateSummary();
	void setRowVisible(RowWidgets& row, bool visible);
	void clearRow(RowWidgets& row);
	void setRowIcon(RowWidgets& row, int iconId);
	void setRowClassIcon(RowWidgets& row, int classId);
	void bootstrapRowIconVisualStyle() noexcept;
	void onScrollChanged(int16_t index) noexcept;
	void centerInParent();
	void bringToFront() const;
	[[nodiscard]] int getCurrentRemainingSeconds() const noexcept;

	[[nodiscard]] static bool TryParseCustomPacket(const std::string& packet, PendingUpdate& outUpdate);
	[[nodiscard]] static bool tryParseRow(std::string_view rowText, RankedEntry& outEntry);

	TLBSWidget* requestedParent_{ nullptr };
	TLBSWidget* widgetParent_{ nullptr };
	TEWCustomFormWidget* widget_{ nullptr };
	TEWCaptionBar* captionBar_{ nullptr };
	TEWGraphicButtonWidget* closeButton_{ nullptr };
	TEWCustomPanelWidget* headerPanel_{ nullptr };
	TEWCustomPanelWidget* tablePanel_{ nullptr };
	TEWLabel* summaryLabel_{ nullptr };
	TEWLabel* emptyStateLabel_{ nullptr };
	ScrollBar* scrollBar_{ nullptr };
	std::array<RowWidgets, kVisibleRowCount> rows_{};
	std::vector<RankedEntry> entries_{};
	std::vector<uint8_t> summaryTextStorage_;
	std::vector<uint8_t> emptyTextStorage_;
	std::mutex pendingMutex_;
	std::vector<PendingUpdate> pendingUpdates_;
	uint64_t remainingTimeDeadlineMs_{ 0 };
	int16_t scrollIndex_{ 0 };
	int lastRenderedRemainingSeconds_{ -1 };
	bool iconVisualStyleCopied_{ false };
	bool hasRemainingTime_{ false };
};
