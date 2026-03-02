#pragma once
#include "Api/DelphiClasses/TLBSWidget.h"
#include "Api/DelphiClasses/TEWCustomFormWidget.h"
#include "Api/DelphiClasses/TEWCustomPanelWidget.h"
#include "Api/DelphiClasses/TEWCaptionBar.h"
#include "Api/DelphiClasses/TEWLabel.h"
#include "Api/DelphiClasses/TNTIconWidget.h"
#include "Api/DelphiClasses/TNTDragIconWidget.h"
#include "Api/Properties/Graphical/IconProperties.h"
#include "Api/Managers/PacketManager/PacketManager.h"
#include "DraggableSlot.h"
#include <cstdint>
#include <string>
#include <unordered_map>

enum class ArkWidgetType : int
{
	UpgradeEq = 0,
	Dismantle = 1
};

struct UpgradeRequirements
{
	int gold = 0;
	int cella = 0;
	int gem = 0;
	int successRate = 0;   // out of 1000
	int fixedRate = 0;     // out of 1000
	int failRate = 0;      // out of 1000
};

class ArkWidget : public DraggableSlot
{
public:
	[[nodiscard]] bool Initialize(TLBSWidget* Parent, PacketManager* packetMng);
	void Show(ArkWidgetType type);
	void Hide();
	bool IsVisible() const;
	[[nodiscard]] static bool TryParseWindowType(int packetValue, ArkWidgetType& outType) noexcept;
	[[nodiscard]] static int GetWindowTypeValue(ArkWidgetType type) noexcept;

	void SetRequirements(const UpgradeRequirements& req);
	void Reinforce();
	void Tick();

	// --- Slot manipulation ---
	// Slot 0 = equipment slot (TNTDragIconWidget), slots 1..N = material icons
	void SetMainSlotItem(int slotIndex, int16_t vnum, int8_t upgrade = 0, int8_t rarity = 0);
	void ClearMainSlot(int slotIndex);
	TNTIconWidget* GetMainSlot(int slotIndex) const;

	// --- Material requirement slots below the main grid (count depends on widget type) ---
	void SetMaterialSlot(int index, int16_t vnum, int baseQuantity);
	void SetUpgradeLevel(int level);

private:
	static constexpr int kMaxMaterialSlotCount = 5;

	struct MaterialSlotData {
		int16_t vnum{ 0 };
		int baseQuantity{ 0 };
	};

	struct UpgradeProfile {
		MaterialSlotData materials[kMaxMaterialSlotCount]{};
		UpgradeRequirements req{};
		bool valid{ false };
	};

	bool createUpgradeWidget();
	void applyMaterialIcons();
	void invalidateMaterialIconCache();
	void updateMaterialQuantities();
	void updateDisplay();
	void showGameModalOverlay();
	void hideGameModalOverlay();
	void showInventory();
	void hideInventory();
	void centerWidgets();
	void refreshTitle();
	void refreshActionButtonLabel();
	void applyCurrentTypeLayout();
	void observeEquipmentSlotIconChange(const char* reason);
	void applyNativeSlotVisualStyleFromInventory();
	void configureEquipmentDropSlot();
	void clearMainSlotIcons();
	void clearMaterialSlotIcons();
	void clearMaterialLabels();
	bool applyMaterialIconAtIndex(int index, const char* phase, bool setOnSlot, bool verboseLog);
	bool bootstrapMaterialSlotNativeInfoRouting() noexcept;
	bool syncMaterialSlotRoutingFromInventoryMatch(TNTDragIconWidget* slot, IconProperties* icon) noexcept;
	void tickMaterialSlotRightClick() noexcept;
	const char* dragSlotLogTag() const noexcept override;
	TNTDragIconWidget* getTopDragSlotWidget() const noexcept override;
	void onTopDragSlotDrop(TNTDragIconWidget* slot, TNTIconWidget* senderWidget, IconProperties* sourceIcon) override;
	void onTopDragSlotClickRelease(TNTDragIconWidget* slot, void* sender) noexcept override;
	bool loadUpgradeProfiles();
	void applyUpgradeProfile(int upgrade);
	static UpgradeProfile makeBuiltinProfile(ArkWidgetType type);

	static bool isValidType(ArkWidgetType type);
	static int getMaterialSlotCountForType(ArkWidgetType type) noexcept;
	static wchar_t* getTitleForType(ArkWidgetType type);
	static UpgradeRequirements getStaticRequirements(ArkWidgetType type);
	static int readRarityFromIcon(const IconProperties* icon);
	static int readVnumFromIcon(const IconProperties* icon);
	static int readUpgradeFromIcon(const IconProperties* icon);

	PacketManager* packetMng{ nullptr };
	TLBSWidget* rootParent{ nullptr };

	TEWCustomPanelWidget* upgradeWidget{ nullptr };
	TEWCustomPanelWidget* modalInputBlocker{ nullptr };
	TEWCaptionBar* captionBar{ nullptr };

	TLBSWidget* inventoryWidget{ nullptr };

	ArkWidgetType currentType{ ArkWidgetType::UpgradeEq };
	UpgradeRequirements currentReq{};
	void* previousEquipmentSlotIcon{ nullptr };
	bool hasObservedEquipmentSlotIcon{ false };
	bool initialized{ false };
	bool inventoryWasAlreadyVisible{ false };
	int inventoryOriginalIndex{ -1 };

	// Slot 0 = TNTDragIconWidget (equipment drop slot)
	// Slots 1..N = material display icons
	TNTIconWidget* cachedMainSlots[10]{};
	int cachedMainSlotCount{ 0 };

	// Label inside the reinforce button (grandchild — not reached by setDirectChildrenVisible)
	TEWLabel* reinforceLabel{ nullptr };
	TEWLabel* transformSymbolLabel{ nullptr };

	// Rate display labels (success / level fixed / fail)
	TEWLabel* rateLabels[3]{};

	// Material requirement display (icon labels below the material slots)
	TEWLabel* materialLabels[kMaxMaterialSlotCount]{};
	MaterialSlotData materialData[kMaxMaterialSlotCount]{};
	IconProperties* cachedMaterialIcons[kMaxMaterialSlotCount]{};
	std::unordered_map<int, UpgradeProfile> upgradeProfiles{};
	std::unordered_map<int, UpgradeProfile> rarityProfiles{};
	std::unordered_map<int, UpgradeProfile> vnumProfiles{};
	UpgradeProfile defaultProfile{};
	bool hasDefaultProfile{ false };
	int currentEquipmentUpgrade{ 0 };
	int16_t draggedInventoryType{ -1 };
	bool materialsApplied{ false };
	bool slotVisualStyleCopied{ false };
	bool materialRightClickWasDown{ false };
	uint32_t materialRightClickLastHandledTick{ 0 };
	bool materialNativeInfoRoutingBootstrapped{ false };
	int16_t materialNativeInfoSlotType{ 0 };
	int16_t materialNativeInfoSlotSubType{ 0 };
	uint8_t materialNativeInfoGridBehavior{ 0 };
};
