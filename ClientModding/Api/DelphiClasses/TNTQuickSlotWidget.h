#pragma once
#include "TEWCustomFormWidget.h"
#include "TEWCustomPanelWidget.h"
#include "TNTItemList.h"
#include "TEWGraphicButtonWidget.h"
#include "TEWControlWidgetEX.h"
#include "TEWLabels.h"
#include "TNTTimeAniIcon.h"
#pragma pack(push, 1)

// TODO: Find uknown values

class TNTQuickSlotWidget : public TEWCustomFormWidget
{
	// TODO make private
public:
	char pad_00C4[4]; //0x00C4
	TEWCustomPanelWidget* moveWidgetButton; //0x00C8 this is the blue button to move the widget in-game
	TNTTimeAniIcon* aSlotsAniIcons[30]; //0x00CC Array of pointers to TNTTimeAniIcon
	TNTItemList* uknownList_1; //0x0144 Contains data bout the item/skill in the slot
	TNTItemList* uknownList_2; //0x0148
	TNTItemList* uknownList_3; //0x014C
	TEWLabels* keyLabels; //0x0150 the labels for each button: 1,2,3....
	TEWControlWidgetEX* aKeyGlowEffect[30]; //0x0154 Array of pointers to TEWControlWidgetEX, by default all of them are disabled, they hold the intermittent yellow border glow
	uint32_t glowEffectIntensity; //0x01CC Constantly changing, goes from 0-95
	char pad_01D0[4]; //0x01D0
	TEWGraphicButtonWidget* firstTabButton; //0x01D4 
	TEWGraphicButtonWidget* secondTabButton; //0x01D8
	TEWGraphicButtonWidget* lockWidgetButton; //0x01DC
	TEWGraphicButtonWidget* changeLabelsButton; //0x01E0
	char pad_01E4[0x34]; //0x01E4
};
static_assert(sizeof(TNTQuickSlotWidget) == 0x218, "TNTQuickSlotWidget does not have a size of 0x218");

#pragma pack(pop)
