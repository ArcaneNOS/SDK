#pragma once
#include "Api/DelphiClasses/TLBSWidget.h"
#include "Api/DelphiClasses/TEWCustomFormWidget.h"
#include "Api/DelphiClasses/TEWCustomPanelWidget.h"
#include "Api/DelphiClasses/TEWCaptionBar.h"
#include "Api/DelphiClasses/TEWGraphicButtonWidget.h"
#include "Api/DelphiClasses/TEWButtonWidget.h"
#include "Api/DelphiClasses/TNTIconWidget.h"
#include "Api/Managers/PacketManager/PacketManager.h"

enum class ArkWdgType : int
{
	UpgradeEq = 0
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

class ArkWdgWidget
{
public:
	[[nodiscard]] bool Initialize(TLBSWidget* Parent, PacketManager* packetMng);
	void Show(ArkWdgType type);
	void Hide();
	bool IsVisible() const;

	void SetRequirements(const UpgradeRequirements& req);
	void Reinforce();

private:
	void buildLayout(TLBSWidget* Parent);
	void buildMainWindow(TLBSWidget* Parent);
	void buildContent();
	void showGameModalOverlay();
	void hideGameModalOverlay();
	void showInventory();
	void hideInventory();
	void centerWidgets();

	static bool isValidType(ArkWdgType type);
	static UpgradeRequirements getStaticRequirements(ArkWdgType type);

	PacketManager* packetMng{ nullptr };
	TLBSWidget* rootParent{ nullptr };

	TEWCustomFormWidget* form{ nullptr };
	TEWCaptionBar* captionBar{ nullptr };
	TEWGraphicButtonWidget* closeBtn{ nullptr };
	TEWCustomPanelWidget* modalInputBlocker{ nullptr };
	TEWCustomPanelWidget* contentPanel{ nullptr };
	TNTIconWidget* equipmentDropSlot{ nullptr };

	TEWButtonWidget* reinforceBtn{ nullptr };

	TLBSWidget* inventoryWidget{ nullptr };

	ArkWdgType currentType{ ArkWdgType::UpgradeEq };
	UpgradeRequirements currentReq{};
	bool initialized{ false };
	bool inventoryWasAlreadyVisible{ false };
	int inventoryOriginalIndex{ -1 };
};
