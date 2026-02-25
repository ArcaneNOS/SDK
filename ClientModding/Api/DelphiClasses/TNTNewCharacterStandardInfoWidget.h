#pragma once
#include "TEWCustomFormWidget.h"
#include "TEWGraphicButtonWidget.h"
#include "TEWButtonWidget.h"
#include "TEWControlWidget.h"
#include "TEWControlWidgetEX.h"
#include "TEWLabel.h"
#include "TEWLabels.h"
#include "TNTItemList.h"
#include "../Properties/Logical/PartnerEquipmentIcons.h"
#include "../Properties/Logical/PartnerInformation.h"
#include "../Properties/Logical/PartnerResistanceIcons.h"
#include "../Properties/Logical/PartnerSkills.h"
#include "../Properties/Logical/PartnerSkillsAutomaticButtons.h"
#include "../Properties/Logical/PartnerSpSkillIcons.h"
#include "../Properties/Logical/PartnerSpSkillLevel.h"
#include "../Properties/Logical/PetInformation.h"
#pragma pack(push, 1)

// TODO: Find uknown values
static constexpr int PARTNER_ARRAY_SIZE = 12;
static constexpr int PET_ARRAY_SIZE = 10;

// TODO Just to make the compiler happy, need reverse
class TNTCommonInfoBoard {};
class TNTActInfoWidget {};
class TNTNewFamilyInfoWidget {};
class TNTStoryInfoWidget {};
class TNTQuestInfoWidget {};
class TNTGroupInfoWidget {};
class TNTTitleInfoWidget {};

class TNTNewCharacterStandardInfoWidget : public TEWCustomFormWidget
{
public: // TODO make private
	static constexpr std::string_view NAME = "TNTNewCharacterStandardInfoWidget";

	char pad_00C4[4]; //0x00C4
	TEWGraphicButtonWidget* questionMarkButton; //0x00C8 
	TEWGraphicButtonWidget* closeButton; //0x00CC 
	TEWControlWidgetEX* nameControlWidgetEx; //0x00D0 
	TEWControlWidgetEX* levelControlWidgetEx; //0x00D4 
	TEWControlWidgetEX* reputationControlWidgetEx; //0x00D8 
	TEWControlWidgetEX* hpControlWidgetEx; //0x00DC 
	TEWControlWidgetEX* mpControlWidgetEx; //0x00E0 
	TEWLabels* coloredLabels; //0x00E4 
	TEWLabels* playerInfoLabels; //0x00E8 
	TEWControlWidgetEX* weaponControlWidgetEx; //0x00EC 
	TEWControlWidgetEX* armorControlWidgetEx; //0x00F0 
	TEWControlWidgetEX* hatControlWidgetEx; //0x00F4 
	TEWControlWidgetEX* glovesControlWidgetEx; //0x00F8 
	TEWControlWidgetEX* shoesControlWidgetEx; //0x00FC 
	TEWControlWidgetEX* secondWeaponControlWidgetEx; //0x0100 
	TEWControlWidgetEX* necklaceControlWidgetEx; //0x0104 
	TEWControlWidgetEX* ringControlWidgetEx; //0x0108 
	TEWControlWidgetEX* braceletControlWidgetEx; //0x010C 
	TEWControlWidgetEX* maskControlWidgetEx; //0x0110 
	TEWControlWidgetEX* fairyControlWidgetEx; //0x0114 
	TEWControlWidgetEX* amuletControlWidgetEx; //0x0118 
	TEWControlWidgetEX* spControlWidgetEx; //0x011C 
	TEWControlWidgetEX* costumeControlWidgetEx; //0x0120 
	TEWControlWidgetEX* costumeHatControlWidgetEx; //0x0124 
	TEWControlWidgetEX* weaponCostumeControlWidgetEx; //0x0128 
	TEWControlWidgetEX* wingsCostumeControlWidgetEx; //0x012C 
	TNTIconWidget* weaponIconWidget; //0x0130 
	TNTIconWidget* armorIconWidget; //0x0134 
	TNTIconWidget* hatIconWidget; //0x0138 
	TNTIconWidget* glovesIconWidget; //0x013C 
	TNTIconWidget* shoesIconWidget; //0x0140 
	TNTIconWidget* secondWeaponIconWidget; //0x0144 
	TNTIconWidget* necklaceIconWidget; //0x0148 
	TNTIconWidget* ringIconWidget; //0x014C 
	TNTIconWidget* braceletIconWidget; //0x0150 
	TNTIconWidget* maskIconWidget; //0x0154 
	TNTIconWidget* fairyIconWidget; //0x0158 
	TNTIconWidget* amuletIconWidget; //0x015C 
	TNTIconWidget* spIconWidget; //0x0160 
	TNTIconWidget* customeIconWidget; //0x0164 
	TNTIconWidget* costumeHatIconWidget; //0x0168 
	TNTIconWidget* weaponCostumeIconWidget; //0x016C 
	TNTIconWidget* wingsCostumeIconWidget; //0x0170 
	TEWCustomPanelWidget* statisticsCustomPanel; //0x0174 
	TNTItemList* uknownList; //0x0178 
	TNTIconWidget* petIconWidgets[PET_ARRAY_SIZE]; //0x017C 
	TEWGraphicButtonWidget* characterHeadButton; //0x01A4 
	TEWGraphicButtonWidget* partnerHeadButton[PARTNER_ARRAY_SIZE]; //0x01A8 
	TEWGraphicButtonWidget* petHeadButton[PET_ARRAY_SIZE]; //0x01D8 
	TNTItemList* uknownList_2; //0x0200 
	TNTIconWidget* characterHeadIconWidget; //0x0204 
	TNTIconWidget* partnerHeadIconWidget[PARTNER_ARRAY_SIZE]; //0x0208 
	TNTItemList* uknownList_3; //0x0238 
	TNTIconWidget* weaponStatIconWidget_1; //0x023C 
	TNTIconWidget* weaponStatIconWidget_2; //0x0240 
	TNTIconWidget* characterStatSpacer_1; //0x0244 
	TNTIconWidget* secondWeaponStatIconWidget_1; //0x0248 
	TNTIconWidget* secondWeaponStatIconWidget_2; //0x024C 
	TNTIconWidget* characterStatSpacer_2; //0x0250 
	TNTIconWidget* defenseStatIconWidget; //0x0254 
	TNTIconWidget* meleeDefenseStatIconWidget; //0x0258 
	TNTIconWidget* rangeDefenseStatIconWidget; //0x025C 
	TNTIconWidget* magicDefenseStatIconWidget; //0x0260 
	TNTIconWidget* fairyElementStatIconWidget; //0x0264 
	TNTIconWidget* fireResistanceIconWidget; //0x0268 
	TNTIconWidget* waterResistanceIconWidget; //0x026C 
	TNTIconWidget* lghtResistanceIconWidget; //0x0270 
	TNTIconWidget* shadowResistanceIconWidget; //0x0274 
	TEWControlWidgetEX* ereniaMedalControlWidgetEx; //0x0278
	TEWControlWidgetEX* adventurerMedalControlWidgetEx; //0x027C 
	TEWControlWidgetEX* expertOrderMedalControlWidgetEx; //0x0280 
	TEWControlWidgetEX* friendshipMedalControlWidgetEx; //0x0284 
	TEWControlWidgetEX* weirdQuestionMarkControlWidgetEx; //0x0288 
	TEWControlWidgetEX* uknownControlWidgetEx_1; //0x028C 
	TEWControlWidgetEX* uknownControlWidgetEx_2; //0x0290 
	TEWControlWidgetEX* uknownControlWidgetEx_3; //0x0294 
	TNTIconWidget* uknownIconWidget_3; //0x0298 
	TNTIconWidget* uknownIconWidget_4; //0x029C 
	TNTIconWidget* uknownIconWidget_5; //0x02A0 
	TNTIconWidget* uknownIconWidget_6; //0x02A4 
	TNTIconWidget* uknownIconWidget_7; //0x02A8 
	TNTIconWidget* uknownIconWidget_8; //0x02AC 
	TNTIconWidget* uknownIconWidget_9; //0x02B0 
	TNTIconWidget* uknownIconWidget_10; //0x02B4 
	TNTIconWidget* reputationIconWidget; //0x02B8 
	int32_t classType; //0x02BC 0 = adventurer, 1 = swordie, 2 = archer, 3 = mage
	int32_t gender; //0x02C0 0 = male, 1 = female
	char* className; //0x02C4
	int32_t currentSelectedTabIndex; //0x02C8
	int32_t currentSelectedPartnerIndex; //0x02CC
	int32_t currentSelectedPetIndex; //0x02D0
	TEWGraphicButtonWidget* characterTabButton; //0x02D4 
	TEWGraphicButtonWidget* questTabButton; //0x02D8 
	TEWGraphicButtonWidget* familyTabButton; //0x02DC 
	TEWGraphicButtonWidget* actTabButton; //0x02E0 
	TEWGraphicButtonWidget* storyTabButton; //0x02E4 
	TEWGraphicButtonWidget* titleTabButton; //0x02E8 
	TEWGraphicButtonWidget* celestialTowerTabButton; //0x02EC 
	TEWControlWidgetEX* characterControlWidgetEx_Unused; //0x02F0 
	TEWControlWidgetEX* questControlWidgetEx_Unused; //0x02F4 
	TEWControlWidgetEX* familyControlWidgetEx_Unused; //0x02F8 
	TEWControlWidgetEX* actControlWidgetEx_Unused; //0x02FC 
	TEWControlWidgetEX* storyControlWidgetEx_Unused; //0x0300 
	TEWControlWidgetEX* uknownControlWidgetEx_4; //0x0304 
	TEWControlWidgetEX* uknownControlWidgetEx_5; //0x0308 
	TEWLabel* characterTabLabel; //0x030C 
	TEWLabel* questTabLabel; //0x0310
	TEWLabel* familyTabLabel; //0x0314
	TEWLabel* actTabLabel; //0x0318
	TEWLabel* storyTabLabel; //0x031C
	TEWLabel* titleTabLabel; //0x0320
	TEWLabel* celestialTowerTabLabel; //0x0324
	TEWLabels* partnerInfoLabels; //0x0328 
	TEWCustomPanelWidget* aPartnerCustomPanelWidgetsX[PARTNER_ARRAY_SIZE]; //0x032C The blue X on the partner icon
	PartnerSpSkillIcons aPartnerSpSkillIconWidget[PARTNER_ARRAY_SIZE]; //0x035C Equipment, resistance and skills
	TEWCustomPanelWidget* aPartnerCustomPanelWidgets[PET_ARRAY_SIZE]; //0x03EC From here there are additional custom panels for each slot
	TNTIconWidget* aPartnerSpIconWidget[PARTNER_ARRAY_SIZE]; //0x0414 
	TNTItemList* uknownList_4; //0x0444 
	TNTItemList* uknownList_5; //0x0448
	TNTItemList* uknownList_6; //0x044C
	TEWControlWidgetEX* partnerSpControlWidgetEx; //0x0450
	TEWControlWidgetEX* partnerSpBorderEffectControlWidgetEx; //0x0454
	char pad_0458[12]; //0x0458
	TEWButtonWidget* partnerPersonalityButton; //0x0464 
	TEWButtonWidget* partnerSilenceButton; //0x0468 
	TEWButtonWidget* partnerNormalStateButton; //0x046C 
	TEWButtonWidget* partnerSpeakButton; //0x0470 
	TEWGraphicButtonWidget* partnerPersonalityArrowButton; //0x0474 
	char pad_0478[4]; //0x0478
	PartnerSpSkillLevel aPartnerSpSkillLevel[PARTNER_ARRAY_SIZE]; //0x047C
	PartnerSkills aPartnerSkills[PARTNER_ARRAY_SIZE]; //0x050C 
	PartnerSkillsAutomaticButtons aPartnerSkillsAutomaticButtons[PARTNER_ARRAY_SIZE]; //0x056C
	PartnerEquipmentIcons aPartnerEquipmentIcons[PARTNER_ARRAY_SIZE]; //0x05FC
	PartnerResistanceIcons aPartnerResistanceIcons[PARTNER_ARRAY_SIZE]; //0x065C
	TNTIconWidget* partnerAttackStatIconWidget_1; //0x06BC 
	TNTIconWidget* partnerAttackStatIconWidget_2; //0x06C0 
	TNTIconWidget* partnerUknownIconWidget_1; //0x06C4 
	TNTIconWidget* partnerDefenseStatIconWidget; //0x06C8 
	TNTIconWidget* partnerMeleeDefenseStatIconWidget; //0x06CC 
	TNTIconWidget* partnerRangeDefenseStatIconWidget; //0x06D0 
	TNTIconWidget* partnerMagicDefenseStatIconWidget; //0x06D4 
	TNTIconWidget* partnerElementStatIconWidget; //0x06D8 
	TNTIconWidget* partnerFireResistanceIconWidget; //0x06DC 
	TNTIconWidget* partnerWaterResistanceIconWidget; //0x06E0 
	TNTIconWidget* partnerLightResistanceIconWidget; //0x06E4 
	TNTIconWidget* partnerShadowResistanceIconWidget; //0x06E8 
	TNTItemList* uknownList_7; //0x06EC 
	TNTItemList* uknownList_8; //0x06F0
	TEWLabels* petInfoLabels; //0x06F4 
	TNTCommonInfoBoard* TNTCommonInfoBoardPtr; //0x06F8 
	TNTIconWidget* petAttackStatIconWidget_1; //0x06FC 
	TNTIconWidget* petAttackStatIconWidget_2; //0x0700 
	TNTIconWidget* petSpacerStatIconWidget; //0x0704 
	TNTIconWidget* petDefenseStatIconWidget; //0x0708 
	TNTIconWidget* petMeleeDefenseStatIconWidget; //0x070C 
	TNTIconWidget* petRangeDefenseStatIconWidget; //0x0710 
	TNTIconWidget* petMagicDefenseStatIconWidget; //0x0714 
	TNTIconWidget* petElementIconWidget; //0x0718 
	TNTIconWidget* petFireResistanceIconWidget; //0x071C 
	TNTIconWidget* petWaterResistanceIconWidget; //0x0720 
	TNTIconWidget* petLightResistanceIconWidget; //0x0724 
	TNTIconWidget* petShadowResistanceIconWidget; //0x0728 
	TNTActInfoWidget* TNTActInfoWidgetPtr; //0x072C 
	TNTNewFamilyInfoWidget* TNTNewFamilyInfoWidgetPtr; //0x0730 
	PetInformation aPetInformation[PET_ARRAY_SIZE]; //0x0734
	PetInformation aPetInformation_2[PET_ARRAY_SIZE]; //0x0DC4
	char pad_1454[36180]; //0x1454
	int32_t currentPetList; //0x4744
	int32_t maxPetList; //0x4748
	TEWGraphicButtonWidget* petListLeftButton; //0x474C 
	TEWGraphicButtonWidget* petListRightButton; //0x4750 
	TEWLabel* petListLabel; //0x4754 
	char pad_4758[4]; //0x4758
	TEWGraphicButtonWidget* invokeButtonList[PET_ARRAY_SIZE + PARTNER_ARRAY_SIZE]; //0x475C 
	TEWCustomPanelWidget* leftPanel; //0x47B4 
	TEWCustomPanelWidget* centerPanel; //0x47B8
	TEWCustomPanelWidget* rightPanel; //0x47BC
	char pad_47C0[4]; //0x47C0
	TEWControlWidgetEX* characterSpLightEffect; //0x47C4 
	TEWControlWidgetEX* characterSpLightEffect_2; //0x47C8 
	uint32_t effectStatus; //0x47CC
	char pad_47D0[12]; //0x47D0
	TNTStoryInfoWidget* TNTStoryInfoWidgetPtr; //0x47DC 
	TNTQuestInfoWidget* TNTQuestInfoWidgetPtr; //0x47E0 
	TNTGroupInfoWidget* TNTGroupInfoWidgetPtr; //0x47E4 
	TNTTitleInfoWidget* TNTTitleInfoWidgetPtr; //0x47E8 
	int32_t entityIndex; //0x47EC
	PartnerInformation aPartnerInformation[PARTNER_ARRAY_SIZE]; //0x47F0
};
static_assert(sizeof(TNTNewCharacterStandardInfoWidget) == 0xAC08, "TNTNewCharacterStandardInfoWidget does not have a size of 0xAC08");

#pragma pack(pop)
