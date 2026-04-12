#pragma once
#include "Api/DelphiClasses/TNTMotionListItem.h"
#include "Api/Properties/Logical/String.h"
#include "MotionEmoteCatalog.h"
#include <array>
#include <cstdint>

class PacketManager;
class TEWCustomPanelWidget;
class TNTIconWidget;
class TNTNewCharacterSkillInfoWidget;
class IconProperties;

class MotionEmoteManager
{
public:
	[[nodiscard]] bool Initialize(PacketManager* packetManager) noexcept;
	void Tick() noexcept;
	[[nodiscard]] bool HandleMotionDispatch(const void* itemWrapper) noexcept;

private:
	template<std::size_t Size>
	struct StorageBlock
	{
		alignas(4) std::uint8_t bytes[Size]{};
	};

	using MotionItemStorage = StorageBlock<sizeof(TNTMotionListItem)>;
	using MotionStateStorage = StorageBlock<sizeof(TNTMotionRuntimeState)>;
	using MotionSkillStorage = StorageBlock<sizeof(TNTMotionSkillData)>;

	struct CustomMotionRuntime
	{
		MotionItemStorage itemStorage{};
		MotionStateStorage stateStorage{};
		MotionSkillStorage skillStorage{};
		String name{};
		String detail{};
		IconProperties* slotIconProperties{ nullptr };
	};

	[[nodiscard]] bool installMotionDispatchHook() noexcept;
	void tryInjectEntries(TNTNewCharacterSkillInfoWidget* widget) noexcept;
	[[nodiscard]] bool containsCustomEntries(class TNTItemList* motionList) const noexcept;
	[[nodiscard]] const TNTMotionListItem* findTemplateItem(class TNTItemList* motionList) const noexcept;
	void cloneCustomEntry(std::size_t entryIndex, const TNTMotionListItem* templateItem) noexcept;
	void clonePlaceholderEntry(std::size_t placeholderIndex, const TNTMotionListItem* templateItem) noexcept;
	void ensureVisibleSlotOverlays(TNTNewCharacterSkillInfoWidget* widget) noexcept;
	void syncVisibleSlotOverlays(TNTNewCharacterSkillInfoWidget* widget) noexcept;
	void refreshIfVisible(TNTNewCharacterSkillInfoWidget* widget) const noexcept;
	[[nodiscard]] bool sendMotionEmote(std::int32_t motionId) const noexcept;

private:
	PacketManager* packetManager_{ nullptr };
	uintptr_t boundMotionList_{ 0 };
	TNTNewCharacterSkillInfoWidget* overlayOwner_{ nullptr };
	bool hookInstalled_{ false };
	bool storageInitialized_{ false };
	std::array<CustomMotionRuntime, kMotionEmoteDefinitions.size()> customEntries_{};
	std::array<MotionItemStorage, kMotionEmotePlaceholderCount> placeholderItemStorage_{};
	std::array<MotionStateStorage, kMotionEmotePlaceholderCount> placeholderStateStorage_{};
	std::array<MotionSkillStorage, kMotionEmotePlaceholderCount> placeholderSkillStorage_{};
	std::array<TEWCustomPanelWidget*, 24> slotCoverOverlays_{};
	std::array<TNTIconWidget*, 24> slotIconOverlays_{};
	String placeholderName_{};
	String placeholderDetail_{};
};
