#pragma once
#include "TEWCustomPanelWidget.h"
#include "TEWLabel.h"
#include "TNTMaskingGaugeWidget.h"
#include "TNTItemList.h"
#include "TEWGraphicButtonWidget.h"
#include "TNTIconWidget.h"
#pragma pack(push, 1)

class TNTPartySummaryInfoWidget : public TEWCustomPanelWidget
{
public:
	static constexpr std::string_view NAME = "TNTPartySummaryInfoWidget";

	char getEntityType() { return entityType; }
	int32_t getEntityId() { return entityId; }

private:
	// TODO: offset are not fix, need to handle it another way
	char unknown19[4]; // 0xAC
	TEWLabel* labelLevel; // 0xB0
	TEWLabel* labelPseudonym; // 0xB4
	TNTMaskingGaugeWidget* gaugeHp; // 0xB8
	TNTMaskingGaugeWidget* gaugeMp; // 0xBC
	TNTItemList* itemListUnknown; // 0xC0
	char unknown20[4]; // 0xC4
	void* TPetSelectIcon; // 0xC8 (pet image)
	TEWControlWidgetEX* greenCircle; // 0xCC
	TEWControlWidgetEX* topLeftImage; // 0xD0
	TEWControlWidgetEX* bottomLeftImageRemoved; // 0xD4
	char unknown21[4]; // 0xD8 triggered on click
	TEWControlWidgetEX* bottomLeftImage; // 0xDC
	TEWGraphicButtonWidget* topRightButton; // 0xE0
	char unknown22[4]; // 0xE4
	char ignoreForNow; // 0xE8 1 = player 2 = pet 3 = partner
	char entityType; // 0xE9 note: not really entityType, so not of type EntityType (mate = 3 instead of 2)
	char unknown23[2]; // 0xEA
	int32_t entityId; // 0xEC
	char unknown24[4]; // 0xF0
	TNTIconWidget* buff1; // 0xF4
	TNTIconWidget* buff2; // 0xF8
	TNTIconWidget* buff3; // 0xFC
	TNTIconWidget* buff4; // 0x100
	TNTIconWidget* buff5; // 0x104
	TNTIconWidget* buff6; // 0x108
	TNTIconWidget* buff7; // 0x10C
	TNTIconWidget* buff8; // 0x110
	char unknown25[4]; // 0x114
	void* TNTGraphicButtonAtSpecialCard; // 0x118 SP button
};
static_assert(sizeof(TNTPartySummaryInfoWidget) == 0x11C, "TNTPartySummaryInfoWidget does not have a size of 0x11C");

#pragma pack(pop)
