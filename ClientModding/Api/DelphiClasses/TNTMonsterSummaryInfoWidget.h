#pragma once
#include "TEWCustomFormWidget.h"
#include "TEWCustomPanelWidget.h"
#include "TNTIconWidget.h"
#include "TEWControlWidgetEX.h"
#include "TEWLabel.h"
#include "TEWButtonWidget.h"
#include "TEWGraphicButtonWidget.h"
#include "TNTMaskingGaugeWidget.h"
#pragma pack(push, 1)

// TODO To make the compiler happy, need to be added
class TNTChatEditWidget {};

class TNTMonsterSummaryInfoWidget : public TEWCustomFormWidget
{
public:
	static constexpr std::string_view NAME = "TNTMonsterSummaryInfoWidget";

	TNTMaskingGaugeWidget* getHpGauge() { return gaugeHp; }
	TNTMaskingGaugeWidget* getMpGauge() { return gaugeMp; }

	char pad_00C4[4]; //0x00C4
	TEWControlWidgetEX* oldHeadCircle; //0x00C8
	TEWCustomPanelWidget* widgetPanel; //0x00CC
	TEWLabel* levelLabel; //0x00D0
	char pad_00D4[12]; //0x00D4
	TEWLabel* nameLabel; //0x00E0
	char pad_00E4[32]; //0x00E4
	TNTMaskingGaugeWidget* gaugeHp; //0x0104
	TNTMaskingGaugeWidget* gaugeMp; //0x0108
	TNTIconWidget* entityTypeIcon; //0x010C
	TNTIconWidget* elementIcon; //0x0110
	TNTIconWidget* isCapturableIcon; //0x0114
	char pad_0118[4]; //0x0118
	uint32_t uknownList_1; //0x011C TNTItemList
	TEWCustomPanelWidget* capturablePanel; //0x0120 Not used by default
	TEWGraphicButtonWidget* displayMenuButton; //0x0124
	TEWButtonWidget* partyButton; //0x0128
	TEWButtonWidget* whisperButton; //0x012C
	TEWButtonWidget* tradeButton; //0x0130
	TEWButtonWidget* friendButton; //0x0134
	TEWButtonWidget* companyButton; //0x0138
	TEWButtonWidget* stayButton; //0x013C
	TEWButtonWidget* sendBackButton; //0x0140
	TEWButtonWidget* blacklistButton; //0x0144
	TEWButtonWidget* commendButton; //0x0148
	int32_t entityType; //0x014C Not sure at all (1 = player, 2 = monster, 3 = npc, 4 = ?, 5 = allie/partner/pet)
	TNTIconWidget* oldHeadIcon; //0x0150
	int32_t targetID; //0x0154 It sometimes changes with certain types of entities
	TEWGraphicButtonWidget* closeButton; //0x0158
	uint8_t isMenuVisible; //0x015C
	char pad_015D[3]; //0x015D
	int16_t reputationRankID; //0x0160 Max should be 32
	char pad_0162[2]; //0x0162
	wchar_t* targetName; //0x0164
	char pad_0168[4]; //0x0168
	TEWControlWidgetEX* factionSideControlWidget; //0x016C
	uint16_t uknown_var_1; //0x0170
	uint16_t uknown_var_2; //0x0172 Used when you click on the whisper button to open the chat
	TNTChatEditWidget* chatEditWidget; //0x0174
	TNTIconWidget* buffIcons[8]; //0x0178
	char pad_0198[0x58]; //0x0198
};
static_assert(sizeof(TNTMonsterSummaryInfoWidget) == 0x1F0, "TNTMonsterSummaryInfoWidget does not have a size of 0x1F0");

#pragma pack(pop)
